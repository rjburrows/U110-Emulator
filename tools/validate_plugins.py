"""Validate staged release plug-ins. AU registration is isolated to hosted macOS runners."""
import hashlib
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request
import zipfile

SHA = {
    "Darwin": ("macOS", "3c4c533bda0c5059eea3ddaea752d757ee2025041f0f47e6bcb0e87f6082b29f"),
    "Windows": ("Windows", "c08e61ce3b96db41636f8ec7e76f4c7e2c13ebdac7fa1b5a1f52b4f32ec715ab"),
}


def validate(root, work):
    system = platform.system()
    name, expected = SHA[system]
    archive = work / "validator.zip"
    url = f"https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_{name}.zip"
    with urllib.request.urlopen(url, timeout=90) as src, archive.open("wb") as dst:
        shutil.copyfileobj(src, dst)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != expected:
        raise ValueError("Unexpected pluginval archive")
    if system == "Darwin":
        subprocess.run(["ditto", "-x", "-k", archive, work], check=True)
        validator = work / "pluginval.app/Contents/MacOS/pluginval"
    else:
        with zipfile.ZipFile(archive) as z:
            z.extract("pluginval.exe", work)
        validator = work / "pluginval.exe"
    vst = root / "VST3/U-110 Emulator.vst3"
    subprocess.run([validator, "--strictness-level", "5", "--skip-gui-tests", "--validate", vst],
                   check=True, timeout=480)
    if system == "Darwin" and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted":
        target = Path.home() / "Library/Audio/Plug-Ins/Components/U-110 Emulator.component"
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copytree(root / "AU/U-110 Emulator.component", target)
        try:
            for _ in range(10):
                listing = subprocess.check_output(["auval", "-a"], timeout=60, text=True)
                if "aumu Uone Rmid" in " ".join(listing.split()):
                    break
                time.sleep(2)
            subprocess.run(["auval", "-v", "aumu", "Uone", "Rmid"], check=True, timeout=180)
        finally:
            shutil.rmtree(target)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        validate(Path(sys.argv[1]).resolve(), Path(directory))
