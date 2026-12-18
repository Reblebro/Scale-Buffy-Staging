import shutil
import subprocess
import tempfile
import unittest
import wave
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

    def test_god_omen_encounter(self):
        compiler = shutil.which("c++") or shutil.which("g++")
        self.assertIsNotNone(compiler, "No C++ compiler available")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "god-omen-encounter"
            build = subprocess.run(
                [compiler, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror",
                 "-I", str(ROOT / "src"), str(ROOT / "tests" / "god-omen-encounter.cpp"),
                 "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertIn("PASS: omen encounter", run.stdout)

    def test_god_omen_audio_clips(self):
        compiler = shutil.which("c++") or shutil.which("g++")
        self.assertIsNotNone(compiler, "No C++ compiler available")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "god-omen-audio"
            build = subprocess.run(
                [compiler, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror",
                 "-I", str(ROOT / "src"), str(ROOT / "tests" / "god-omen-audio.cpp"),
                 "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertIn("PASS: omen clips have distinct kinds", run.stdout)

    def test_omen_audio_preview_tool(self):
        compiler = shutil.which("c++") or shutil.which("g++")
        self.assertIsNotNone(compiler, "No C++ compiler available")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "omen-audio-preview"
            build = subprocess.run(
                [compiler, "-std=c++20", "-O2", "-Wall", "-Wextra", "-Werror",
                 "-I", str(ROOT / "src"), str(ROOT / "tools" / "omen-audio-preview.cpp"),
                 "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            out = Path(tmp) / "wavs"
            run = subprocess.run([str(exe), str(out)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)
            expected = {"01-near-drag.wav": 62400, "02-distant-snap.wav": 13200,
                        "03-watched-breath.wav": 52800, "04-distant-cry.wav": 67200}
            for name, frames in expected.items():
                path = out / name
                self.assertTrue(path.exists(), name)
                data = path.read_bytes()
                self.assertGreater(len(data), 44)
                self.assertEqual(data[:4], b"RIFF")
                self.assertEqual(data[8:12], b"WAVE")
                self.assertIn(name, run.stdout)
                with wave.open(str(path), "rb") as wav:
                    self.assertEqual(wav.getnchannels(), 2)
                    self.assertEqual(wav.getsampwidth(), 2)
                    self.assertEqual(wav.getframerate(), 24000)
                    self.assertEqual(wav.getnframes(), frames)
                    samples = wav.readframes(frames)
                self.assertEqual(len(samples), frames * 4)
                self.assertGreater(max(samples), 0)
                self.assertTrue(any(samples))

    def test_omen_slot_and_stop_wiring(self):
        atmosphere = (ROOT / "src" / "atmosphere.cpp").read_text()
        game = (ROOT / "src" / "game-expedition.cpp").read_text()
        self.assertIn("auto clip=omen::makeClip(kind,pan,strength,++salt);", atmosphere)
        self.assertIn("queueHorrorClip(4,std::move(clip.stereo),2);", atmosphere)
        self.assertIn("queueWitnessClip(1,pan,strength);", atmosphere)
        self.assertIn("void stopWitnessOmen(){", atmosphere)
        self.assertIn("omen::fadeOutTail(clip.data,clip.position,clip.channels,120)", atmosphere)
        self.assertIn("witnessOmenSound(cue->kind,cue->pan,cue->strength)", game)
        self.assertIn("else if(witnessOmens.justStopped())stopWitnessOmen();", game)
        self.assertIn("if(kind==omen::Kind::None || !std::isfinite(strength) || strength<=0.0)return;", atmosphere)

    def test_omen_quiet_on_capture_loss_and_pause(self):
        game = (ROOT / "src" / "game-expedition.cpp").read_text()
        keys = (ROOT / "src" / "game.cpp").read_text()
        # Capture loss must tick the director even when updateWitness returns early.
        self.assertIn("if(!wantsCapture() || !combatEnabled || witnessHealth<=0){\n        witnessOmens.tick(dt,omen::Input{});\n        if(witnessOmens.justStopped())stopWitnessOmen();", game)
        # Entering pause cuts an omen clip that would otherwise play under the menu.
        self.assertIn("if(paused){\n            witnessOmens.tick(1.0,omen::Input{});\n            stopWitnessOmen();", keys)
        # World start/load always resets the director, seeded or not, and cuts
        # any omen clip still playing from the previous world.
        self.assertIn("witnessOmens.reset(world.seed?((*world.seed)^0x6f6d656e73ULL):0ULL);", keys)
        self.assertIn("witnessOmens.reset(world.seed?((*world.seed)^0x6f6d656e73ULL):0ULL);\n    stopWitnessOmen();", keys)


if __name__ == "__main__":
    unittest.main()
