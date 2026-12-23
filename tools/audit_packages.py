"""Verify final ZIPs and extracted installer payloads against the staged files."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile
import xml.etree.ElementTree as ET

from package_release import audit_tree, rom_digests

DESTINATIONS = {"Standalone": "Applications", "AU": "Library/Audio/Plug-Ins/Components",
                "VST3": "Library/Audio/Plug-Ins/VST3", "Documentation": "Library/Application Support/U110Emulator"}


def verify_zip(path, commit):
    with zipfile.ZipFile(path) as z:
        root = path.stem + "/"
        names = z.namelist()
        if len(set(names)) != len(names) or any(not n.startswith(root) or ".." in n.split("/")
                                               or "\\" in n for n in names):
            raise ValueError("Duplicate or unexpected ZIP paths")
        hashes = {}
        for line in z.read(root + "SHA256SUMS.txt").decode().splitlines():
            digest, name = line.split("  ", 1)
            if name in hashes:
                raise ValueError("Duplicate manifest entry")
            hashes[name] = digest
        if set(names) != {root + n for n in hashes} | {root + "SHA256SUMS.txt"}:
            raise ValueError("Unexpected ZIP payload")
        hashes["SHA256SUMS.txt"] = hashlib.sha256(z.read(root + "SHA256SUMS.txt")).hexdigest()
        info = json.loads(z.read(root + "Documentation/Build-info.json"))
        if info["source_commit"] != commit or info["source_dirty"] is not False:
            raise ValueError("Wrong source revision")
        forbidden = rom_digests()
        for name, digest in hashes.items():
            data = z.read(root + name)
            if hashlib.sha256(data).hexdigest() != digest or digest in forbidden:
                raise ValueError(f"Unexpected file contents in {name}")
            if name.endswith((".md", ".txt", ".json", ".xml", ".plist", ".ini", ".yaml", ".yml")):
                if re.search(rb"(?i)(?:/Users/|[a-z]:[\\/]+Users[\\/]+|/home/)[a-z0-9._-]+[\\/]", data):
                    raise ValueError(f"Personal path in {name}")
        return hashes


def verify_receipt(info, category, version):
    bundle_id = "org.midivintage.u110emulator"
    if (info.get("identifier") != bundle_id + "." + category.lower() or
            info.get("version") != version or info.get("install-location") != "/" or
            info.get("relocatable") != "false" or info.find("relocate/bundle") is not None):
        raise ValueError(f"Unexpected {category} installer receipt")
    if category == "Documentation":
        return
    suffix = {"Standalone": "app", "AU": "component", "VST3": "vst3"}[category]
    path = f"./{DESTINATIONS[category]}/U-110 Emulator.{suffix}"
    bundle = info.find("bundle")
    if (bundle is None or bundle.get("path") != path or bundle.get("id") != bundle_id or
            bundle.get("CFBundleShortVersionString") != version or bundle.get("CFBundleVersion") != version or
            info.find(f"upgrade-bundle/bundle[@id='{bundle_id}']") is None):
        raise ValueError(f"Unexpected {category} bundle upgrade metadata")


def verify_mac(pkg, expected):
    with tempfile.TemporaryDirectory() as work:
        root = Path(work) / "expanded"
        subprocess.run(["pkgutil", "--expand-full", pkg, root], check=True)
        version = re.fullmatch(r"U110Emulator-(\d+\.\d+\.\d+)-macOS-universal", pkg.stem)
        if not version:
            raise ValueError("Unexpected installer name or architecture")
        for category in DESTINATIONS:
            receipt = ET.parse(root / (category + ".pkg") / "PackageInfo").getroot()
            verify_receipt(receipt, category, version[1])
        actual = audit_tree(root, rom_digests())
        wanted = {}
        for name, digest in expected.items():
            category, _, rest = name.partition("/")
            if category in DESTINATIONS:
                wanted[f"{category}.pkg/Payload/{DESTINATIONS[category]}/{rest}"] = digest
        payload = {k: v for k, v in actual.items() if "/Payload/" in k}
        if not wanted or payload != wanted or any("/Scripts/" in k for k in actual):
            raise ValueError("Installer content differs from verified ZIP")


def verify_windows(app, vst, expected):
    files = audit_tree(app, rom_digests())
    actual = {}
    for name, digest in files.items():
        if re.fullmatch(r"unins[0-9]{3}\.(exe|dat|msg)", name):
            continue
        actual[("Standalone/" if name == "U-110 Emulator.exe" else "") + name] = digest
    for name, digest in audit_tree(vst, rom_digests()).items():
        actual["VST3/U-110 Emulator.vst3/" + name] = digest
    if actual != expected:
        raise ValueError("Installed Windows content differs from verified ZIP")


if __name__ == "__main__":
    folder = Path(sys.argv[1])
    archive, = folder.glob("*.zip")
    expected = verify_zip(archive, subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip())
    if sys.platform == "darwin":
        pkg, = folder.glob("*.pkg")
        verify_mac(pkg, expected)
    elif sys.platform == "win32":
        verify_windows(Path(sys.argv[2]), Path(sys.argv[3]), expected)
    else:
        sys.exit("Unsupported installer target")
