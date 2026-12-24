"""Play a JSON score through the local stdio MCP server. Python standard library only."""
import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


class Temple:
    def __init__(self, renders=ROOT / "renders", exe=ROOT / "build" / "temple_mcp.exe"):
        self.proc = subprocess.Popen(
            [exe, "--data-dir", ROOT / "data", "--renders-dir", renders],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8"
        )
        self.serial = 0

    def __enter__(self):
        self.request("initialize", protocolVersion="2024-11-05", capabilities={},
                     clientInfo={"name": "AncientMusic", "version": "1"})
        self.request("notifications/initialized", notify=True)
        return self

    def __exit__(self, *_):
        self.proc.stdin.close()
        self.proc.wait(timeout=10)
        self.proc.stdout.close()

    def request(self, method, notify=False, **params):
        self.serial += 1
        message = dict(jsonrpc="2.0", method=method, params=params)
        if not notify:
            message["id"] = self.serial
        print(json.dumps(message), file=self.proc.stdin, flush=True)
        if notify:
            return
        reply = json.loads(self.proc.stdout.readline())
        if reply.get("id") != self.serial or "error" in reply:
            raise RuntimeError(reply)
        return reply["result"]

    def call(self, name, /, **arguments):
        result = self.request("tools/call", name=name, arguments=arguments)
        payload = json.loads(result["content"][0]["text"])
        if result.get("isError"):
            raise ValueError(payload["error"])
        return payload


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("score", nargs="?", type=Path, default=ROOT / "data" / "river-of-steps.json")
    parser.add_argument("--output", help="WAV filename relative to renders")
    parser.add_argument("--yaw", type=float, default=0, help="Turn the listener in degrees")
    parser.add_argument("--preset", default="belur")
    parser.add_argument("--no-flute", action="store_true", help="Leave the example flute line for a live player")
    opts = parser.parse_args()
    score = json.loads(opts.score.read_text(encoding="utf-8"))
    if opts.no_flute:
        flutes = score["voices"]["bansuri_flute"]
        score["events"] = [note for note in score["events"] if note[1] not in flutes]
        score["output_name"] = opts.score.stem + "-backing.wav"
    if opts.output:
        score["output_name"] = opts.output
    with Temple() as mcp:
        mcp.call("set_temple_preset", preset=opts.preset)
        mcp.call("set_listener_position", yaw_deg=opts.yaw)
        take = mcp.call("render_score", **score)
    print(take["wav_path"])
    print(f"{take['event_count']} notes, {take['duration_sec']:.2f} s, peak {take['metrics']['peak_dbfs']:.2f} dBFS")
