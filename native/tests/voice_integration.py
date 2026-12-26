"""Run real native WebRTC/Opus voice against an owned temporary game server.

No microphone, speaker, headset, production server or character database is used.
The native probe supplies deterministic PCM and verifies decoded peer playback.
"""
from __future__ import annotations
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", type=Path, required=True)
    parser.add_argument("--server", type=Path, required=True)
    parser.add_argument("--worlds", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    probe, server, worlds = args.probe.resolve(), args.server.resolve(), args.worlds.resolve()
    if not probe.is_file() or not server.is_file() or not (worlds / "link-game" / "world.link").is_file():
        raise AssertionError("Native voice probe, actual game server and world must exist")
    with tempfile.TemporaryDirectory(prefix="link-native-voice-") as temporary:
        directory = Path(temporary)
        log_path = directory / "server.log"
        environment = os.environ.copy()
        environment["PYTHONIOENCODING"] = "utf-8"
        # Loopback deterministic ICE test: no external STUN/TURN credentials.
        environment["LINK_VOICE_ICE_SERVERS"] = "[]"
        with log_path.open("wb") as server_log:
            process = subprocess.Popen([
                sys.executable, str(server), "--host", "127.0.0.1", "--port", "0",
                "--worlds", str(worlds), "--database", str(directory / "characters.sqlite3"),
            ], env=environment, stdout=server_log, stderr=subprocess.STDOUT,
               creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            try:
                deadline = time.monotonic() + 12
                port = None
                while time.monotonic() < deadline:
                    if process.poll() is not None:
                        raise AssertionError("Owned voice test server exited during startup")
                    match = re.search(r"cooperative PvE alpha[^\r\n]*127\.0\.0\.1:(\d+)", log_path.read_text(encoding="utf-8", errors="replace"))
                    if match:
                        port = int(match.group(1))
                        break
                    time.sleep(.025)
                if port is None:
                    raise AssertionError("Owned voice server did not publish its ephemeral port")
                result = subprocess.run([
                    str(probe), "--address", f"link://127.0.0.1:{port}/link-game",
                ], stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=50)
                if result.returncode:
                    raise AssertionError("Native voice failed: " + result.stderr.decode("utf-8", "replace"))
                report = json.loads(result.stdout.decode("utf-8-sig"))
                for name in ("passed", "realWebRtcMedia", "defaultMuted", "twoWayDecodedPcm", "muteStopsTransmit", "focusStopsTransmit", "peerCleanup", "newGenerationReconnect"):
                    assert report[name] is True, name
                assert report["headsetVerified"] is False and report["audioHardwareVerified"] is False
                assert report["sentFrames"] >= 40 and report["receivedFrames"] >= 30
                if args.output:
                    args.output.parent.mkdir(parents=True, exist_ok=True)
                    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
            finally:
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait(timeout=5)
    print("PASS native WebRTC/Opus voice: two real native peers, decoded PCM in both directions, opt-in mute/focus gates, peer cleanup and new-generation reconnect; no hardware/headset claim")


if __name__ == "__main__":
    main()
