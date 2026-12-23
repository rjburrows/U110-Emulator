"""Local packaging policy checks. No installer compiler, ROMs or network."""
import re
import hashlib
from pathlib import Path
import struct
import stat
import zipfile
import subprocess
import plistlib
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import package_release as release


class ReleaseChecks(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def test_public_versions(self):
        for tag in ("v0.0.39", "0.0.39", "v0.0.39-r2", "0.0.39-r12"):
            with self.assertRaisesRegex(ValueError, "Increment"):
                release.check_release_version("0.0.39", ["v0.0.38", tag])
        release.check_release_version("0.0.39", ["v0.0.390", "v0.0.38-r2", "0x0x39", "old-v0.0.39"])
        workflow = (release.REPO / ".github/workflows/package.yml").read_text()
        self.assertIn("fetch-depth: 0", workflow.split("repository: juce-framework")[0])

    def test_payload_filter(self):
        self.assertGreaterEqual(len(release.rom_digests()), 8)
        for name in ("state.defaultstate", "image.BIN", "song.mid", "bank.syx",
                     "card.rom", "user.settings", ".env", "test.logicx", "manual.pdf"):
            with self.subTest(name=name):
                path = self.root / name
                path.write_bytes(b"x")
                with self.assertRaises(ValueError):
                    release.check_file(path, name, set())
        path = self.root / "renamed.txt"
        path.write_bytes(b"synthetic")
        with self.assertRaises(ValueError):
            release.check_file(path, path.name, {hashlib.sha256(b"synthetic").hexdigest()})

    def test_offline_guides(self):
        docs = self.root / "Documentation"
        source = docs / "Source"
        for name in ("docs/README.md", "docs/installation.md", "docs/packaging.md", "docs/licensing.md", "THIRD_PARTY.md"):
            original = release.REPO / name
            release.copy_file(original, source / name)
            for link in re.findall(r"\]\(([^)\s]+)\)", original.read_text(encoding="utf-8")):
                target = link.split("#")[0]
                if target and ":" not in target:
                    path = (original.parent / target).resolve()
                    release.copy_file(path, source / path.relative_to(release.REPO))
        release.write_package_guides(docs)
        for name in ("Guides.md", "Installation.md", "packaging.md", "Licenses/licensing.md", "Licenses/THIRD_PARTY.md"):
            guide = docs / name
            for link in re.findall(r"\]\(([^)\s]+)\)", guide.read_text(encoding="utf-8")):
                target = link.split("#")[0]
                if target and ":" not in target:
                    resolved = (guide.parent / target).resolve()
                    self.assertIn(source.resolve(), resolved.parents)
                    self.assertTrue(resolved.is_file(), link)
        installation = (docs / "Installation.md").read_text(encoding="utf-8")
        self.assertIn("(#rom-selection)", installation)
        self.assertIn("(Source/README.md#availability)", installation)
        self.assertIn("(Source/docs/user-guide.md)", installation)
        (source / "docs/user-guide.md").unlink()
        with self.assertRaisesRegex(ValueError, "Missing guide target"):
            release.write_package_guides(docs)

    def test_inno_identity(self):
        import uuid
        spec = (release.REPO / "packaging/windows/U110Emulator.iss").read_text()
        app_id = spec.split("AppId={{")[1].split("}")[0]
        self.assertEqual(str(uuid.UUID(app_id)), "93155e31-05a9-47cd-b4b6-00d1bc23e177")
        self.assertIn("AppName=" + release.PRODUCT, spec)
        for setting in (r"AppId={{93155E31-05A9-47CD-B4B6-00D1BC23E177}",
                        r"DefaultDirName={autopf}\U-110 Emulator", "AppVersion={#ReleaseVersion}",
                        "UninstallDisplayName=U-110 Emulator", "AppPublisher=MIDI Vintage",
                        r'DestDir: "{code:Vst3Path}\U-110 Emulator.vst3"'):
            self.assertIn(setting, spec)
        self.assertIn(r"GetPreviousData('Vst3Path', ExpandConstant('{commoncf64}\VST3'))", spec)
        self.assertIn("SetPreviousData(PreviousDataKey, 'Vst3Path'", spec)
        self.assertIn("U110-LICENSE.txt", spec)
        self.assertIn(r'{app}\Documentation\Installation.md', spec)
        self.assertIn(r'{group}\Uninstall U-110 Emulator', spec)

    def test_mac_distribution(self):
        import plistlib
        import xml.etree.ElementTree as xml
        stage = self.root / "payload"
        for name in ("Standalone", "AU", "VST3", "Documentation"):
            (stage / name).mkdir(parents=True)

        def capture(*args):
            if args[:2] == ("pkgbuild", "--analyze"):
                args[-1].write_bytes(plistlib.dumps([{"BundleIsRelocatable": True}]))
            elif args[0] == "pkgbuild":
                component = args[-1].stem
                dest = {"Standalone": "Applications", "AU": "Library/Audio/Plug-Ins/Components",
                        "VST3": "Library/Audio/Plug-Ins/VST3",
                        "Documentation": "Library/Application Support/U110Emulator"}[component]
                self.assertTrue((args[args.index("--root")+1] / dest).is_dir())
                self.assertEqual(args[args.index("--identifier")+1], "org.midivintage.u110emulator."+component.lower())
                self.assertEqual(args[args.index("--version")+1], "1.2.3")
                self.assertEqual(args[args.index("--install-location")+1], "/")
                entry, = plistlib.loads(args[args.index("--component-plist")+1].read_bytes())
                self.assertFalse(entry["BundleIsRelocatable"])
                self.assertEqual(entry["BundleOverwriteAction"], "upgrade")
            else:
                self.assertEqual(args[0], "productbuild")

        with patch.object(release, "run", side_effect=capture) as commands:
            release.mac_installer(stage, self.root / "test.pkg", "1.2.3", "universal",
                                  "11.0", self.root, None)
        self.assertEqual(commands.call_count, 9)
        doc = xml.parse(self.root / "Distribution.xml")
        self.assertEqual(doc.find("options").get("hostArchitectures"), "arm64,x86_64")
        self.assertEqual(doc.find("choice[@id='Documentation']").get("enabled"), "false")
        self.assertEqual(len(doc.findall("pkg-ref")), 4)

    def test_windows_layout(self):
        # Only metadata is simulated. No Windows compiler runs on macOS.
        build = self.root / "release"
        stage = self.root / "stage"
        exe = Path("Standalone/U-110 Emulator.exe")
        vst = Path("VST3/U-110 Emulator.vst3/Contents/x86_64-win/U-110 Emulator.vst3")
        for rel in (exe, vst):
            dest = build / rel
            dest.parent.mkdir(parents=True)
            dest.write_bytes(b"MZ" + bytes(58) + struct.pack("<I4sH", 64, b"PE\0\0", 0x8664))
        with patch.object(release, "windows_version", return_value="1.2.3"):
            with self.assertRaises(ValueError):
                release.stage_binaries(build, stage, "Windows", "1.2.4")
            self.assertEqual(release.stage_binaries(build, stage, "Windows", "1.2.3")[0], "x64")
        self.assertEqual(set(release.audit_tree(stage, set())), {exe.as_posix(), vst.as_posix()})
        (build / exe).write_bytes((build / exe).read_bytes()[:-2] + b"\x4c\x01")
        with self.assertRaises(ValueError):
            release.pe_arch(build / exe)

    def test_zip_preserves_executable_and_hashes(self):
        stage = self.root / "release"
        stage.mkdir()
        exe = stage / "app"
        exe.write_bytes(b"synthetic executable")
        exe.chmod(0o755)
        hashes = release.audit_tree(stage, set())
        self.assertEqual(hashes["app"], hashlib.sha256(exe.read_bytes()).hexdigest())
        archive = self.root / "output.zip"
        release.make_zip(stage, archive)
        with zipfile.ZipFile(archive) as z:
            self.assertEqual(z.read("release/app"), exe.read_bytes())
            if release.sys.platform != "win32":
                self.assertTrue((z.getinfo("release/app").external_attr >> 16) & stat.S_IXUSR)

    def test_windows_version_uses_stdout_and_preserves_nonzero_revision(self):
        for raw, expected in (("0.1.52.0", "0.1.52"), ("0.1.52.7", "0.1.52.7")):
            with self.subTest(raw=raw):
                result = subprocess.CompletedProcess([], 0, raw, "#< CLIXML")
                with patch.object(release.subprocess, "run", return_value=result) as powershell:
                    self.assertEqual(release.windows_version(self.root / "U-110 Emulator.exe"), expected)
                    self.assertTrue(powershell.call_args.kwargs["capture_output"])
                    self.assertTrue(powershell.call_args.kwargs["check"])

    def test_reject_thin_mac_release(self):
        for folder, suffix in (("Standalone", ".app"), ("AU", ".component"), ("VST3", ".vst3")):
            contents = self.root / folder / (release.PRODUCT + suffix) / "Contents"
            contents.mkdir(parents=True)
            (contents / "Info.plist").write_bytes(plistlib.dumps({
                "CFBundleShortVersionString": "1.2.3", "CFBundleExecutable": release.PRODUCT}))
        for cpu in ("arm64", "x86_64"):
            def inspect(tool, *args):
                return cpu if tool == "lipo" else "minos 11.0"
            with patch.object(release, "run", side_effect=inspect):
                with self.assertRaisesRegex(ValueError, "universal"):
                    release.stage_binaries(self.root, self.root / cpu, "Darwin", "1.2.3")

    def test_mac_stale_version_stops_packaging(self):
        info = self.root / "Standalone/U-110 Emulator.app/Contents/Info.plist"
        info.parent.mkdir(parents=True)
        info.write_bytes(plistlib.dumps({"CFBundleShortVersionString": "0.0.1"}))
        with self.assertRaisesRegex(ValueError, "Stale version"):
            release.stage_binaries(self.root, self.root / "out", "Darwin", "1.2.3")

    def test_universal_macos_headers_are_not_dependencies(self):
        output = ("/build/app (architecture x86_64):\n"
                  "\t/usr/lib/libSystem.B.dylib (compatibility version 1.0.0, current version 1.0.0)\n"
                  "/build/app (architecture arm64):\n"
                  "\t/System/Library/Frameworks/Cocoa.framework/Versions/A/Cocoa (compatibility version 1.0.0)\n")
        with patch.object(release, "run", return_value=output):
            release.check_macos_dependencies(self.root / "app")
        with patch.object(release, "run", return_value=output + "\t/opt/local/unbundled.dylib (compatibility version 1.0.0)\n"):
            with self.assertRaisesRegex(ValueError, "Unbundled/non-system"):
                release.check_macos_dependencies(self.root / "app")

    def test_collection(self):
        workflow = (release.REPO / ".github/workflows/package.yml").read_text(encoding="utf-8")
        self.assertIn("  workflow_dispatch:", workflow)
        self.assertNotIn("  push:", workflow)
        self.assertNotIn("  pull_request:", workflow)
        from textwrap import dedent
        code = dedent(workflow.split("shell: python\n        run: |\n")[1].split("      - uses:")[0])
        root = self.root / "installers"
        root.mkdir()
        for platform, extensions in (("macOS-universal", (".zip", ".pkg")),
                                     ("Windows-x64", (".zip", "-Setup.exe"))):
            base = "U110Emulator-1.2.3-" + platform
            manifest = root / (base + "-SHA256SUMS.txt")
            lines = []
            for suffix in extensions:
                file = root / (base + suffix)
                file.write_bytes(file.name.encode())
                lines.append(f"{release.digest(file)}  {file.name}\n")
            manifest.write_text("".join(lines))
        import os
        import subprocess
        def collect():
            return subprocess.run([sys.executable, "-c", code], cwd=self.root,
                                  env=dict(os.environ, GITHUB_STEP_SUMMARY=str(self.root / "summary")),
                                  capture_output=True, text=True)
        result = collect()
        self.assertEqual(result.returncode, 0, result.stderr)
        file.write_bytes(b"changed")
        self.assertIn("Checksum mismatch", collect().stderr)
        file.unlink()
        self.assertNotEqual(collect().returncode, 0)


if __name__ == "__main__":
    unittest.main()
