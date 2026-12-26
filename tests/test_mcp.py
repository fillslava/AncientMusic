"""Run with python tests/test_mcp.py after building temple_mcp."""
from collections import Counter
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
        os.environ["TEMPLE_LIVE_PIPE"] = f"ancient-temple-test-{os.getpid()}"  # Never touch a real session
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

    def test_twin_hall_inventory_and_position(self):
        self.call("set_temple_preset", preset="halebidu")
        posts = self.call("get_temple_state")["pillars"]
        self.assertEqual(Counter(p["shape"] for p in posts), {
            "Srikara Grand Round": 8, "Indrakantha Fluted": 15, "Bhadraka Stepped": 7,
            "Turned Nandi Pillar": 49, "Outer Bench Pillar": 40, "Slender Niche Pillar": 6})
        zones = Counter(p["ring_name"] for p in posts)
        self.assertEqual([zones[s] for s in ["south dome", "north dome", "south nandi", "north nandi"]],
                         [4, 4, 30, 19])
        self.assertEqual(sum(p["freq_hz"] == 478 for p in posts), 29)
        def note(pillar):
            take = self.call("simulate_strike_experiment", pillar_ids=[pillar], duration_sec=.7)
            self.assertGreater(take["metrics"]["peak_dbfs"], -60)
            return Path(take["wav_path"]).read_bytes()
        last = note(125)
        self.assertGreater(self.call("get_vertical_wave_snapshot", pillar_id=125)["max_abs_signal"], 0)
        self.assertNotEqual(last, note(124))
        self.call("set_listener_position", x=-8, z=-9)
        self.assertNotEqual(last, note(125))
        self.assertEqual(self.call("get_temple_state")["listener"]["z"], -9)
        path = self.call("render_acoustic_map_png", pillar_id=125)["png_path"]
        self.assertTrue(Path(path).is_file())

    def test_halls_and_voice(self):
        for preset, count in [("halebidu", 125), ("stonehenge", 40), ("el_castillo", 13),
                              ("suleymaniye", 17), ("belur", 42)]:
            loaded = self.call("set_temple_preset", preset=preset)
            self.assertEqual(loaded["pillar_count"], count, preset)
            posts = self.call("get_temple_state")["pillars"]
            self.assertEqual([p["id"] for p in posts], list(range(1, count+1)))
            self.assertEqual(len({tuple(p["pos"]) for p in posts}), count)
            result = self.call("simulate_strike_experiment", duration_sec=0.5)
            self.assertGreater(result["metrics"]["peak_dbfs"], -60, preset)
        ir = self.call("measure_room_impulse_response", duration_sec=2)
        self.assertGreater(ir["metrics"]["estimated_rt60_s"], 0)
        self.call("set_tuning", reference_a4_hz=435)
        self.call("simulate_vocal_resonance", freq_hz=108, duration_sec=0.8)
        self.call("compare_tuning_432_vs_440", vocal_freq_hz=108, duration_sec=1.5)
        self.assertEqual(self.call("get_temple_state")["reference_a4_hz"], 435)

    def test_music_lab(self):
        guide = self.call("describe_music_lab")
        names = [p["name"] for p in guide["ready_made_patches"]]
        self.assertGreaterEqual(len(names), 8)
        idea = self.call("surprise_patch", seed=5)["patch"]
        self.assertEqual(idea, self.call("surprise_patch", seed=5)["patch"])
        self.assertNotEqual(idea, self.call("surprise_patch", seed=6)["patch"])
        state = self.call("get_temple_state")
        def render(**args):
            take = self.call("render_patch", duration_sec=3, **args)
            self.assertGreater(take["metrics"]["peak_dbfs"], -40)
            self.assertNotIn("warning", take)
            return Path(take["wav_path"]).read_bytes()
        self.assertEqual(render(patch=idea), render(patch=idea))
        render(name=names[0])
        self.assertEqual(self.call("get_temple_state"), state)
        with self.assertRaisesRegex(ValueError, "reader.mode"):
            self.call("render_patch", patch={"reader": {"mode": "spiral"}})
        with self.assertRaisesRegex(ValueError, "either patch or name"):
            self.call("render_patch")

    def test_blocks_and_hanging_pillar(self):
        self.call("set_temple_preset", preset="lepakshi")
        state = self.call("get_temple_state")
        self.assertEqual((state["pillar_count"], state["pillars"]), (781, []))
        self.assertIn("hint", state)
        zones = {z["zone"]: z for z in state["zones"]}
        self.assertEqual(sum(z["count"] for z in zones.values()), 781)
        self.assertEqual(len(self.call("get_temple_state", zone="dance hall")["pillars"]), 70)
        with self.assertRaisesRegex(ValueError, "No zone"):
            self.call("get_temple_state", zone="moon")
        few = self.call("get_temple_state", pillar_ids=[34, 781])["pillars"]
        self.assertEqual([(p["id"], p.get("hanging", False)) for p in few], [(34, True), (781, False)])

        pillar = self.call("describe_pillar", pillar_id=34)
        tiers = pillar["tiers"]
        self.assertTrue(pillar["hanging"] and pillar["hum_hz"] < pillar["freq_hz"] / 6)
        self.assertEqual([t["tier"] for t in tiers], list(range(1, len(tiers) + 1)))
        widest, narrowest = max(tiers, key=lambda t: t["width_m"]), min(tiers, key=lambda t: t["width_m"])
        self.assertLess(widest["freq_hz"], narrowest["freq_hz"])
        with self.assertRaisesRegex(ValueError, "no such pillar"):
            self.call("describe_pillar", pillar_id=782)

        def score(name, events):
            take = self.call("render_score", output_name=name, duration_sec=3, bpm=60, climb_beats=1,
                             voices={"modal_bell": [34]}, events=events)
            return Path(take["wav_path"]).read_bytes()
        self.assertNotEqual(score("whole.wav", [[0, 34, 0.8]]), score("up.wav", [[0, 34, 0.8, "up"]]))
        self.assertEqual(score("whole.wav", [[0, 34, 0.8]]), score("same.wav", [[0, 34, 0.8, "whole"]]))
        with self.assertRaises(ValueError):
            score("bad.wav", [[0, 34, 0.8, 40]])
        self.call("render_acoustic_map_png", pillar_id=34, output_name="lepakshi.png")
        self.call("set_temple_preset", preset="belur")

    def test_scale_and_strings(self):
        self.call("set_tuning", scale="bhupali", root="D")
        state = self.call("get_temple_state")
        self.assertEqual((state["scale"], state["scale_root"]), ("bhupali", "D"))
        self.assertEqual({p["note"].rstrip("0123456789") for p in state["pillars"]} - {"D", "E", "F#", "A", "B"}, set())
        self.call("set_pillar_instrument", instrument="plucked_string", hardness=.9)
        self.call("set_room_acoustics", sound_speed=120, sympathy=0)
        with self.assertRaises(ValueError):
            self.call("set_room_acoustics", sound_speed=5)
        with self.assertRaises(ValueError):
            self.call("set_tuning", scale="nope")
        self.assertGreater(self.call("simulate_strike_experiment", pillar_ids=[39], duration_sec=1)["metrics"]["peak_dbfs"], -40)

    def test_live_tools_explain_a_closed_app(self):
        with self.assertRaisesRegex(ValueError, "not running"):
            self.call("live_status")


if __name__ == "__main__":
    unittest.main()
