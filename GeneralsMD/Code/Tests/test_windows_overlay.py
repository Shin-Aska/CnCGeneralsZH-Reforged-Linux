"""Exercise the in-place upgrade from an unfiltered Windows package."""
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

STAGER = Path(__file__).resolve().parents[1] / "Tools/stage_overlay.py"


class WindowsOverlayTest(unittest.TestCase):
    def test_upgrade_and_repeat(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            masters, package = root / "masters", root / "private game"

            def put(path, content):
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(content)

            retired = (
                ("Window/Menus/MainMenu.wnd", "Window/Menus/MainMenu.wnd"),
                ("INI/Mouse.ini", "Data/INI/Mouse.ini"),
                ("Cursors/ReforgedNormal.ani", "Data/Cursors/ReforgedNormal.ani"),
                ("Audio/Speech/retired.wav", "Data/Audio/Speech/retired.wav"),
                ("Scenarios/preview.ini", "Scenarios/preview.ini"),
                ("dx11shaders.shipped", "dx11shaders.shipped"),
            )
            for source, old in retired:
                put(masters / source, b"retired")
                put(package / old, b"retired")
            put(package / "Data/Cursors/ReforgedObsolete.ani", b"older release")
            put(package / "Data/Cursors/SCCNormal.ani", b"retail cursor")
            put(package / "Window/Menus/MainMenu.wnd", b"edited retired menu")
            put(masters / "INI/ClassicCommands.ini", b"first\nsecond\r\nlast")
            put(masters / "Patch.str", b'GUI:DirectStrikeInfo\r\n"retired"\r\nEND\r\nGUI:Keep\n"keep"\nEND\n')
            retail = root / "stock-file"
            put(retail, b"original stock file")
            os.link(retail, package / "Data/INI/ClassicCommands.ini")

            for _ in range(2):
                subprocess.run([sys.executable, STAGER, masters, package, "--update-package"], check=True)
            for _, old in retired:
                self.assertFalse((package / old).exists(), old)
            self.assertFalse((package / "Data/Cursors/ReforgedObsolete.ani").exists())
            self.assertEqual((package / "Data/Cursors/SCCNormal.ani").read_bytes(), b"retail cursor")
            self.assertEqual(retail.read_bytes(), b"original stock file")
            self.assertEqual((package / "Data/INI/ClassicCommands.ini").read_bytes(), b"first\r\nsecond\r\nlast")
            self.assertEqual((package / "Data/Patch.str").read_bytes(), b'GUI:Keep\n"keep"\nEND\n')
            backup, = root.glob("private game-old-overlay-*")
            self.assertEqual((backup / "Window/Menus/MainMenu.wnd").read_bytes(), b"edited retired menu")
            self.assertEqual((backup / "Data/Cursors/ReforgedObsolete.ani").read_bytes(), b"older release")

            subprocess.run([sys.executable, STAGER, masters, package, "--update-package", "--native-d3d"], check=True)
            self.assertEqual((package / "dx11shaders.shipped").read_bytes(), b"retired")


if __name__ == "__main__":
    unittest.main()
