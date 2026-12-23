"""Exercise private release gates with synthetic files and measurements."""
import hashlib
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from audit_packages import verify_windows, verify_zip, verify_receipt
from performance_gate import evaluate


class Checks(unittest.TestCase):
    @unittest.skipUnless((ROOT / ".git").exists(), "Requires a source checkout")
    def test_source_snapshot(self):
        from package_release import copy_sources, rom_digests
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder)
            copy_sources(source, rom_digests())
            self.assertTrue((source/"plugin/ProcessorState.cpp").is_file())
            for path in source.rglob("*"):
                if path.is_file() and path.suffix.lower() in {".md", ".txt", ".json", ".xml", ".yml"}:
                    self.assertIsNone(re.search(rb"(?i)(?:/Users/|[a-z]:[\\/]+Users[\\/]+|/home/)[a-z0-9._-]+[\\/]", path.read_bytes()), str(path.relative_to(source)))

    def test_cpu_gate(self):
        rows = [dict(instances=n, trial=t, build=b, rate="48000", frames="128", parts="6", channels="8",
                     editor="closed", blocks=1024, cpu_pct_one_core=n*5)
                for n in [1, 4, 8, 16] for t in range(3) for b in ("baseline", "candidate")]
        rows[-1]["cpu_pct_one_core"] = 100
        self.assertEqual(evaluate(rows), [])
        rows[-3]["cpu_pct_one_core"] = 100
        self.assertEqual(evaluate(rows), [16])
        with self.assertRaises(ValueError):
            evaluate(rows[:-1])
        rows[-1]["cpu_pct_one_core"] = "nan"
        with self.assertRaises(ValueError):
            evaluate(rows)

    def test_pin_actions(self):
        workflow = (ROOT / ".github/workflows/package.yml").read_text()
        pins = re.findall(r"uses: (actions/[^\s]+)", workflow)
        self.assertTrue(pins)
        for pin in pins:
            self.assertRegex(pin, r"@[0-9a-f]{40}$")

    def test_upgrade_receipt(self):
        from xml.etree import ElementTree as ET
        info = ET.fromstring("""
            <pkg-info identifier="org.midivintage.u110emulator.au" version="1.2.3"
                      install-location="/" relocatable="false">
              <bundle path="./Library/Audio/Plug-Ins/Components/U-110 Emulator.component"
                      id="org.midivintage.u110emulator" CFBundleShortVersionString="1.2.3" CFBundleVersion="1.2.3"/>
              <upgrade-bundle><bundle id="org.midivintage.u110emulator"/></upgrade-bundle>
            </pkg-info>""")
        verify_receipt(info, "AU", "1.2.3")
        for node, key in [(info, "identifier"), (info, "relocatable"), (info, "version"),
                          (info, "install-location"), (info.find("bundle"), "path"),
                          (info.find("bundle"), "CFBundleVersion"), (info.find("upgrade-bundle/bundle"), "id")]:
            original = node.get(key)
            node.set(key, "unexpected")
            with self.assertRaises(ValueError):
                verify_receipt(info, "AU", "1.2.3")
            node.set(key, original)

    def test_windows(self):
        with tempfile.TemporaryDirectory() as folder:
            app, vst = Path(folder)/"App", Path(folder)/"VST"
            app.mkdir()
            vst.mkdir()
            (app/"U-110 Emulator.exe").write_bytes(b"x")
            (app/"unins000.exe").write_bytes(b"y")
            expected = {"Standalone/U-110 Emulator.exe": hashlib.sha256(b"x").hexdigest()}
            verify_windows(app, vst, expected)
            (vst/"stray.txt").write_text("unexpected")
            with self.assertRaises(ValueError):
                verify_windows(app, vst, expected)

    def test_archive(self):
        with tempfile.TemporaryDirectory() as folder:
            archive = Path(folder)/"preview.zip"
            for data in [b"normal", b"/Users/example/Desktop/ROM", b"C:\\Users\\example\\AppData"]:
                files = {"Documentation/Build-info.json": json.dumps(dict(source_commit="abc", source_dirty=False)).encode(),
                         "README.txt": data}
                with zipfile.ZipFile(archive, "w") as z:
                    for path, contents in files.items():
                        z.writestr("preview/"+path, contents)
                    z.writestr("preview/SHA256SUMS.txt", "".join(
                        f"{hashlib.sha256(contents).hexdigest()}  {path}\n" for path, contents in files.items()))
                if data == b"normal":
                    verify_zip(archive, "abc")
                    with self.assertRaises(ValueError):
                        verify_zip(archive, "wrong")
                    with zipfile.ZipFile(archive, "a") as z:
                        z.writestr("preview/private.rom", b"x")
                with self.assertRaises(ValueError):
                    verify_zip(archive, "abc")


if __name__ == "__main__":
    unittest.main()
