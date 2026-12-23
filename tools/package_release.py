#!/usr/bin/env python3
"""Package native Release builds. Requires Python only on the build machine."""
# Adapted from MIDI Vintage D-20 a4a6e66 under AGPLv3.
import argparse
import base64
import hashlib
import json
from pathlib import Path
import plistlib
import posixpath
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

REPO = Path(__file__).resolve().parents[1]
PRODUCT = "U-110 Emulator"
FORBIDDEN = {".bin", ".rom", ".syx", ".syz", ".mid", ".midi", ".img", ".pdf",
             ".wav", ".aiff", ".ram", ".sav", ".state", ".settings", ".logicx",
             ".zip", ".7z", ".tar", ".gz", ".defaultstate", ".pem", ".key", ".log"}


def rom_digests():
    files = [REPO / "src/rom_catalog.h", REPO / "src/pcm_cards.cpp"]
    hashes = set(re.findall(r'"([0-9a-f]{64})"', "".join(f.read_text(encoding="utf-8") for f in files)))
    if len(hashes) < 8:
        raise ValueError("Incomplete firmware, wave or card exclusion list")
    return hashes


def run(*args, **kwargs):
    try:
        return subprocess.check_output([str(x) for x in args], text=True, stderr=subprocess.STDOUT, **kwargs).strip()
    except subprocess.CalledProcessError as error:
        if error.output:
            print(error.output, file=sys.stderr)
        raise


def check_release_version(version, tags):
    """An installer revision still consumes its binary version."""
    for tag in tags:
        if re.fullmatch(r"v?" + re.escape(version) + r"(?:-r[0-9]+)?", tag):
            raise ValueError(f"{tag} already uses {version}. Increment the CMake project version.")


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def check_file(path, relative, rom_hashes):
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"Not a regular release file: {relative}")
    parts = [p.lower() for p in Path(relative).parts]
    if (path.suffix.lower() in FORBIDDEN or any(p in {".git", "roms", "media", "local"} for p in parts)
            or path.name.lower().startswith(".env")
            or path.name.lower() in {"rom-locations.xml", "lcd-contrast.txt", "start-with-default", ".writer.lock", ".ds_store"}):
        raise ValueError(f"ROM, user data or archive is forbidden: {relative}")
    sha = digest(path)
    if sha in rom_hashes:
        raise ValueError(f"Known ROM content is forbidden (even renamed): {relative}")
    return sha


def audit_tree(root, rom_hashes):
    hashes = {}
    for path in sorted(root.rglob("*")):
        if path.is_symlink():
            raise ValueError(f"Symlink in release: {path}")
        if path.is_file():
            relative = path.relative_to(root).as_posix()
            hashes[relative] = check_file(path, relative, rom_hashes)
    return hashes


def copy_file(src, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dest)


def copy_sources(dest, rom_hashes):
    # Only tracked source. Never include the nested CI dependency checkout.
    names = subprocess.check_output(
        ["git", "ls-files", "--cached", "-z"], cwd=REPO)
    for name in sorted(set(names.decode("utf-8").split("\0")) - {""}):
        path = REPO / name
        if path.suffix.lower() in {".pkg", ".dmg", ".exe", ".dll", ".so", ".dylib", ".o", ".a", ".lib", ".pdb"}:
            raise ValueError(f"Build output in source snapshot: {name}; use an ignored build/output directory")
        check_file(path, name, rom_hashes)
        copy_file(path, dest / name)


def write_package_guides(docs):
    """Keep the Start menu and ZIP entry points linked to the bundled source tree."""
    source = docs / "Source"
    for original, installed in (
        ("docs/installation.md", "Installation.md"),
        ("docs/README.md", "Guides.md"),
        ("docs/packaging.md", "packaging.md"),
        ("docs/licensing.md", "Licenses/licensing.md"),
        ("THIRD_PARTY.md", "Licenses/THIRD_PARTY.md"),
    ):
        def redirect(match):
            link = match.group(1)
            relative, _, fragment = link.partition("#")
            if not relative or re.match(r"[a-zA-Z][a-zA-Z0-9+.-]*:", relative):
                return match.group(0)
            target = posixpath.normpath(posixpath.join(posixpath.dirname(original), relative))
            if target.startswith(("../", "/")) or not (source / target).is_file():
                raise ValueError(f"Missing guide target in {original}: {link}")
            path = posixpath.relpath("Source/" + target, posixpath.dirname(installed) or ".")
            return "](" + path + ("#" + fragment if fragment else "") + ")"

        text = (source / original).read_text(encoding="utf-8")
        output = docs / installed
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(re.sub(r"\]\(([^)\s]+)\)", redirect, text), encoding="utf-8")


def copy_notices(juce, dest):
    for src, name in [
        (REPO / "LICENSE", "U110-LICENSE.txt"),
        (juce / "LICENSE.md", "JUCE-LICENSE.md"),
        (REPO / "patches/juce-8.0.15/NOTICE.md", "JUCE-U110-MIDI-NOTICE.md"),
    ]:
        copy_file(src, dest / name)
    for folder in ("mcs96", "88emu-lp", "pcm-reference"):
        for src in (REPO / "third_party" / folder).iterdir():
            if src.suffix.lower() in {".txt", ".md"}:
                copy_file(src, dest / folder / src.name)
    # Preserve JUCE dependency notices as well as the top-level license.
    for src in sorted((juce / "modules").rglob("*")):
        if src.is_file() and (re.search(r"licen[cs]e|copying|copyright|notice|authors", src.name, re.I)
                              or src.as_posix().endswith("jpglib/README")):
            copy_file(src, dest / "JUCE" / src.relative_to(juce))


def validate_midi(build, juce):
    """Reproduce the five private MIDI files and verify the staged build inputs."""
    import prepare_midi
    pins = json.loads((prepare_midi.PATCHES / "upstream-sha256.json").read_text())
    if len(pins) != 5:
        raise ValueError("Incomplete JUCE MIDI recipe")
    with tempfile.TemporaryDirectory() as temp:
        scratch = Path(temp)
        for name in pins:
            (scratch / name).parent.mkdir(parents=True, exist_ok=True)
        prepare_midi.prepare(juce, scratch)
        hashes = {name: digest(scratch / name) for name in sorted(pins)}
        for name, expected in hashes.items():
            if digest(build / "juce-source" / name) != expected:
                raise ValueError(f"Unexpected build-local MIDI source: {name}")
        return hashlib.sha256(json.dumps(hashes, sort_keys=True).encode()).hexdigest()


def pe_arch(path):
    with path.open("rb") as f:
        if f.read(2) != b"MZ":
            raise ValueError(f"Not a Windows executable: {path}")
        f.seek(0x3c)
        pointer = f.read(4)
        if len(pointer) != 4:
            raise ValueError(f"Truncated Windows executable: {path}")
        offset = struct.unpack("<I", pointer)[0]
        f.seek(offset)
        if f.read(4) != b"PE\0\0":
            raise ValueError(f"Invalid PE header: {path}")
        header = f.read(2)
        if len(header) != 2:
            raise ValueError(f"Truncated PE header: {path}")
        machine = struct.unpack("<H", header)[0]
    if machine != 0x8664:
        raise ValueError("Windows installer currently supports native x64 builds only")
    return "x64"


def windows_version(path):
    # EncodedCommand avoids shell/path quoting ambiguities. Single quotes within
    # a PowerShell literal are doubled, so a path cannot become executable code.
    literal = str(path).replace("'", "''")
    command = (
        "$ErrorActionPreference='Stop'; $ProgressPreference='SilentlyContinue'; "
        f"$version = [System.Diagnostics.FileVersionInfo]::GetVersionInfo('{literal}'); "
        "if (-not $version.ProductVersion) { throw 'Missing product version resource' }; "
        "[Console]::Write(('{0}.{1}.{2}.{3}' -f $version.ProductMajorPart, "
        "$version.ProductMinorPart, $version.ProductBuildPart, $version.ProductPrivatePart))"
    )
    encoded = base64.b64encode(command.encode("utf-16-le")).decode("ascii")
    # EncodedCommand can emit CLIXML diagnostics on stderr even on success.
    result = subprocess.run(
        ["powershell.exe", "-NoProfile", "-NonInteractive", "-EncodedCommand", encoded],
        capture_output=True, text=True, check=True,
    )
    version = result.stdout.strip()
    return version.removesuffix(".0") if version.count(".") == 3 else version


def check_macos_dependencies(binary):
    for line in run("otool", "-L", binary).splitlines():
        # Universal binaries have a separate non-indented header per slice.
        if not line[:1].isspace():
            continue
        dep = line.strip().split(" (", 1)[0]
        if not dep.startswith(("/usr/lib/", "/System/Library/")):
            raise ValueError(f"Unbundled/non-system dependency in {binary}: {dep}")


def stage_binaries(artifacts, stage, system, version):
    if system == "Darwin":
        bundles = [("Standalone", ".app", "Standalone"), ("AU", ".component", "AU"),
                   ("VST3", ".vst3", "VST3")]
        architectures, minimums = set(), []
        for folder, suffix, output in bundles:
            src = artifacts / folder / (PRODUCT + suffix)
            info = plistlib.loads((src / "Contents/Info.plist").read_bytes())
            if info.get("CFBundleShortVersionString") != version:
                raise ValueError(f"Stale version in {src}")
            binary = src / "Contents/MacOS" / info["CFBundleExecutable"]
            archs = frozenset(run("lipo", "-archs", binary).split())
            architectures.add(archs)
            load = run("otool", "-l", binary)
            minimums.extend(re.findall(r"\bminos\s+(\d+\.\d+(?:\.\d+)?)", load))
            minimums.extend(re.findall(r"cmd LC_VERSION_MIN_MACOSX\s+cmdsize \d+\s+version (\S+)", load))
            check_macos_dependencies(binary)
            run("codesign", "--verify", "--deep", "--strict", src)
            shutil.copytree(src, stage / output / src.name, symlinks=True)
        if len(architectures) != 1 or not minimums:
            raise ValueError("Mismatched architectures or missing macOS deployment target")
        archs = next(iter(architectures))
        if archs != {"arm64", "x86_64"}:
            raise ValueError("macOS releases require universal arm64 and x86_64 binaries")
        return "universal", max(minimums, key=lambda x: tuple(map(int, x.split("."))))
    exe = artifacts / "Standalone" / (PRODUCT + ".exe")
    vst = artifacts / "VST3" / (PRODUCT + ".vst3")
    for binary in (exe, vst / "Contents/x86_64-win" / (PRODUCT + ".vst3")):
        pe_arch(binary)
        actual_version = windows_version(binary)
        if actual_version != version:
            raise ValueError(f"Stale product version in {binary}: expected {version}, got {actual_version!r}")
    copy_file(exe, stage / "Standalone" / exe.name)
    shutil.copytree(vst, stage / "VST3" / vst.name, symlinks=True)
    return "x64", "10.0.14393"


def make_zip(stage, output):
    # Use ZipInfo.from_file so executable permission bits survive on macOS.
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as z:
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                z.write(path, stage.name + "/" + path.relative_to(stage).as_posix())


def mac_installer(stage, output, version, arch, minimum, work, identity):
    distribution = ET.Element("installer-gui-script", minSpecVersion="2")
    ET.SubElement(distribution, "title").text = PRODUCT
    ET.SubElement(distribution, "options", {"customize": "always", "require-scripts": "false",
                  "hostArchitectures": {"arm64": "arm64", "x64": "x86_64", "universal": "arm64,x86_64"}[arch]})
    ET.SubElement(distribution, "domains", enable_anywhere="false", enable_currentUserHome="false", enable_localSystem="true")
    allowed = ET.SubElement(ET.SubElement(distribution, "volume-check", script="true"), "allowed-os-versions")
    ET.SubElement(allowed, "os-version", min=minimum)
    outline = ET.SubElement(distribution, "choices-outline")
    destinations = {"Standalone": "Applications", "AU": "Library/Audio/Plug-Ins/Components",
                    "VST3": "Library/Audio/Plug-Ins/VST3", "Documentation": "Library/Application Support/U110Emulator"}
    for component, location in destinations.items():
        root = work / (component + "-root")
        shutil.copytree(stage / component, root / location)
        identifier = "org.midivintage.u110emulator." + component.lower()
        pkg = work / (component + ".pkg")
        # --component-plist prevents relocation to an old copy of the bundle.
        plist = work / (component + ".plist")
        run("pkgbuild", "--analyze", "--root", root, plist)
        entries = plistlib.loads(plist.read_bytes())
        for entry in entries:
            entry["BundleIsRelocatable"] = False
            entry["BundleOverwriteAction"] = "upgrade"
        plist.write_bytes(plistlib.dumps(entries))
        run("pkgbuild", "--root", root, "--component-plist", plist, "--identifier", identifier,
            "--version", version, "--install-location", "/", pkg)
        ET.SubElement(outline, "line", choice=component)
        choice = ET.SubElement(distribution, "choice", id=component, title=component,
                               start_selected="true", enabled="false" if component == "Documentation" else "true")
        ET.SubElement(choice, "pkg-ref", id=identifier)
        ET.SubElement(distribution, "pkg-ref", id=identifier, version=version).text = pkg.name
    xml = work / "Distribution.xml"
    ET.ElementTree(distribution).write(xml, encoding="utf-8", xml_declaration=True)
    args = ["productbuild", "--distribution", xml, "--package-path", work]
    if identity:
        args += ["--sign", identity]
    run(*args, output)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--build-dir", required=True, type=Path)
    p.add_argument("--juce-source", required=True, type=Path)
    p.add_argument("--config", default="Release", choices=["Release"])
    p.add_argument("--output", type=Path, help="Default: BUILD/packages")
    p.add_argument("--format", choices=["all", "zip"], default="all")
    p.add_argument("--iscc", default="ISCC", help="Inno Setup 6.3+ compiler path (Windows)")
    p.add_argument("--installer-identity", help="macOS Developer ID Installer identity (bundles must already be signed)")
    args = p.parse_args(argv)
    build, juce = args.build_dir.resolve(), args.juce_source.resolve()
    meta = json.loads((build / f"u110-release-{args.config}.json").read_text())
    version, system = meta["version"], meta["system"]
    if not re.fullmatch(r"\d+\.\d+\.\d+", version) or meta["config"] != "Release":
        raise ValueError("Only versioned Release configurations can be packaged")
    if args.format == "all":
        if run("git", "rev-parse", "--is-shallow-repository", cwd=REPO) != "false":
            raise ValueError("Fetch full Git history and tags before packaging installers")
        check_release_version(version, run("git", "tag", "--list", cwd=REPO).splitlines())
    meta["juce_midi_fingerprint"] = validate_midi(build, juce)
    if run("git", "status", "--porcelain", cwd=REPO):
        raise ValueError("Commit the exact source before packaging")
    if (system, sys.platform) not in {( "Darwin", "darwin"), ("Windows", "win32")}:
        raise ValueError("Package on the target operating system (macOS or Windows)")
    true_values = {"1", "ON", "TRUE", "YES"}
    if system == "Windows" and (meta["msvc"].upper() not in true_values or meta["static_msvc_runtime"].upper() not in true_values):
        raise ValueError("Windows releases require MSVC with U110_STATIC_MSVC_RUNTIME=ON")
    output = (args.output or build / "packages").resolve()
    output.mkdir(parents=True, exist_ok=True)
    if output == REPO or output in REPO.parents:
        raise ValueError("Output must be a dedicated release directory")
    rom_hashes = rom_digests()
    with tempfile.TemporaryDirectory(prefix="u110-package-") as scratch:
        work = Path(scratch)
        stage = work / "payload"
        artifacts = build / "plugin/U110Emulator_artefacts" / args.config
        arch, minimum = stage_binaries(artifacts, stage, system, version)
        label = f"U110Emulator-{version}-{'macOS' if system == 'Darwin' else 'Windows'}-{arch}"
        stage = stage.rename(work / label)
        docs = stage / "Documentation"
        copy_file(REPO / "packaging/README.txt", stage / "README.txt")
        copy_notices(juce, docs / "Licenses")
        copy_sources(docs / "Source", rom_hashes)
        write_package_guides(docs)
        juce_version = (juce / "modules/juce_core/juce_core.h").read_text(encoding="utf-8")
        if not re.search(r"version:\s+8\.0\.15\b", juce_version):
            raise ValueError("Release recipe is validated with JUCE 8.0.15; adapt explicitly for other versions")
        report = dict(meta, architecture=arch, minimum_os=minimum,
                      source_commit=run("git", "rev-parse", "HEAD", cwd=REPO),
                      source_dirty=False,
                      juce_version="8.0.15", rom_images_included=False)
        (docs / "Build-info.json").write_text(json.dumps(report, indent=2) + "\n")
        hashes = audit_tree(stage, rom_hashes)
        (stage / "SHA256SUMS.txt").write_text("".join(f"{h}  {n}\n" for n, h in hashes.items()))
        targets = [output / (label + ".zip")]
        if args.format == "all":
            targets.append(output / (label + (".pkg" if system == "Darwin" else "-Setup.exe")))
        if (output / (label + "-SHA256SUMS.txt")).exists() or any(path.exists() for path in targets):
            raise ValueError("Release already exists; use a fresh --output directory")
        if args.format == "all":
            if system == "Darwin":
                mac_installer(stage, targets[1], version, arch, minimum, work, args.installer_identity)
            else:
                run(args.iscc, f"/DAppIcon={build / 'plugin/U110Emulator_artefacts/JuceLibraryCode/icon.ico'}",
                    f"/DPayloadDir={stage}", f"/DReleaseVersion={version}",
                    f"/DOutputDir={output}", f"/DOutputName={label}-Setup",
                    REPO / "packaging/windows/U110Emulator.iss")
        make_zip(stage, targets[0])
        (output / (label + "-SHA256SUMS.txt")).write_text(
            "".join(f"{digest(path)}  {path.name}\n" for path in targets))
        print(json.dumps(report, indent=2))
        print("\n".join(str(path) for path in targets))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        sys.exit(f"Packaging failed: {error}")
