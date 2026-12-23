"""Run with python tests/test_mcp.py after building temple_mcp."""
import json
from pathlib import Path
import os
import sys
import tempfile
import unittest
import wave

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from render_score import Temple


class ServerTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        options = {"exe": Path(os.environ["TEMPLE_MCP_EXE"])} if "TEMPLE_MCP_EXE" in os.environ else {}
        self.server = Temple(Path(folder.name) / "renders", **options)
        self.addCleanup(self.server.__exit__)
        self.server.__enter__()
        self.call = self.server.call

    def test_discovery_and_score(self):
        tools = self.server.request("tools/list")["tools"]
        self.assertIn("render_score", [t["name"] for t in tools])
        uri = "temple://data/river-of-steps.json"
        score = json.loads(self.server.request("resources/read", uri=uri)["contents"][0]["text"])
        score.update(duration_sec=2, events=score["events"][:4])
        state = self.call("get_temple_state")
        take = self.call("render_score", **score)
        self.assertEqual(self.call("get_temple_state"), state)
        self.assertAlmostEqual(take["metrics"]["peak_dbfs"], -2, places=3)
        with wave.open(take["wav_path"]) as wav:
            self.assertEqual((wav.getframerate(), wav.getnchannels(), wav.getnframes()), (48000, 2, 96000))

    def test_invalid_requests_recover(self):
        for args in [dict(pillar_ids=[999]), dict(pattern="unknown"),
                     dict(output_name="../outside.wav"), dict(output_name="test.json"),
                     dict(duration_sec="long")]:
            with self.assertRaises(ValueError):
                self.call("simulate_strike_experiment", **args)
        for event in [[0, 39, 2], [0, 39.5, 1], [0, 31, 1], [1, 39, 1], [-1, 39, 1]]:
            with self.assertRaises(ValueError):
                self.call("render_score", bpm=60, duration_sec=1, voices={"glass_mallet":[39]}, events=[event])
        self.assertEqual(self.server.request("ping"), {})

    def test_room_comparison(self):
        self.call("set_room_acoustics", enabled=False)
        score = dict(duration_sec=2, events=[[0,39,.7]], voices={"glass_mallet":[39]})
        def take():
            return Path(self.call("render_score", **score)["wav_path"]).read_bytes()
        dry = take()
        self.call("set_room_acoustics", enabled=True, early_gain=.7, reverb_wet=.6)
        self.assertNotEqual(dry, take())
        with self.assertRaises(ValueError):
            self.call("set_room_acoustics", rt60_scale=-1)
        self.assertTrue(self.call("get_temple_state")["room_enabled"])

    def test_pose_and_repeatability(self):
        self.call("set_listener_position", x=2, z=3, yaw_deg=90)
        pose = self.call("get_temple_state")["listener"]
        self.assertEqual((pose["x"], pose["z"]), (2, 3))
        self.assertAlmostEqual(pose["yaw_deg"], 90, places=3)
        for voice in ["breath_drone", "rubbed_stone", "bansuri_flute", "glass_mallet"]:
            self.call("set_pillar_instrument", instrument=voice)
            def strike():
                r = self.call("simulate_strike_experiment", pillar_ids=[41], duration_sec=0.8)
                return Path(r["wav_path"]).read_bytes()
            self.assertEqual(strike(), strike(), voice)
        self.assertGreater(self.call("get_vertical_wave_snapshot", pillar_id=41)["max_abs_signal"], 0)
        path = self.call("render_acoustic_map_png", pillar_id=41)["png_path"]
        self.assertEqual(Path(path).read_bytes()[:4], b"\x89PNG")

    def test_halls_and_voice(self):
        for preset in ["halebidu", "stonehenge", "el_castillo", "suleymaniye", "belur"]:
            self.call("set_temple_preset", preset=preset)
            result = self.call("simulate_strike_experiment", duration_sec=0.5)
            self.assertGreater(result["metrics"]["peak_dbfs"], -60, preset)
        ir = self.call("measure_room_impulse_response", duration_sec=2)
        self.assertGreater(ir["metrics"]["estimated_rt60_s"], 0)
        self.call("set_tuning", reference_a4_hz=435)
        self.call("simulate_vocal_resonance", freq_hz=108, duration_sec=0.8)
        self.call("compare_tuning_432_vs_440", vocal_freq_hz=108, duration_sec=1.5)
        self.assertEqual(self.call("get_temple_state")["reference_a4_hz"], 435)


if __name__ == "__main__":
    unittest.main()
