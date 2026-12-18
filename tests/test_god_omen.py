import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class GodOmenTests(unittest.TestCase):
    def test_god_omen_smoke(self):
        compiler = shutil.which("c++") or shutil.which("g++")
        self.assertIsNotNone(compiler, "No C++ compiler available")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "god-omen-smoke"
            build = subprocess.run(
                [compiler, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror",
                 "-I", str(ROOT / "src"), str(ROOT / "tests" / "god-omen-smoke.cpp"),
                 "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertIn("PASS: god omen cues", run.stdout)


if __name__ == "__main__":
    unittest.main()
