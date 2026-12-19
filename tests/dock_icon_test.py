import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

class StandaloneIconTest(unittest.TestCase):
    def test_standalone_icon_configuration(self):
        cmake = (ROOT / "plugin/CMakeLists.txt").read_text()
        self.assertRegex(cmake, r'target_sources\(\w+_Standalone PRIVATE DockIcon\.mm\)')
        self.assertIn('ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/AppIcon.png"', cmake)
        self.assertEqual((ROOT / "plugin/AppIcon.png").read_bytes()[:8], bytes.fromhex("89504e470d0a1a0a"))

if __name__ == "__main__":
    unittest.main()
