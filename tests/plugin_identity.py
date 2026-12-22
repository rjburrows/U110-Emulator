"""Compare actual release bundle metadata with the published U-110 plug-in IDs."""
import json
import plistlib
import re
import sys
from pathlib import Path

EXPECTED = {
    "Audio Module Class": "ABCDEF019182FAEB526D6964556F6E65",
    "Component Controller Class": "ABCDEF011234ABCD526D6964556F6E65",
}


def check(vst, au=None):
    # Steinberg's manifest writer emits trailing commas.
    manifest = json.loads(re.sub(r",\s*([}\]])", r"\1", vst.read_text(encoding="utf-8-sig")))
    classes = manifest["Classes"]
    if len(classes) != len(EXPECTED) or {c["Category"]: c["CID"] for c in classes} != EXPECTED:
        raise ValueError("VST3 processor or controller identity changed")
    if au is not None:
        plist = plistlib.loads(au.read_bytes())
        if plist["CFBundleIdentifier"] != "org.midivintage.u110emulator":
            raise ValueError("AU bundle identifier changed")
        components = [(c["type"], c["subtype"], c["manufacturer"]) for c in plist["AudioComponents"]]
        if components != [("aumu", "Uone", "Rmid")]:
            raise ValueError("AU instrument identity changed")


if __name__ == "__main__":
    check(*(Path(path) for path in sys.argv[1:]))
