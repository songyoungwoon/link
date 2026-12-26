"""Run the authored magic Scripts through native Runtime and an owned real server.

Uses an ephemeral localhost port and temporary SQLite database. No production game
process or data is inspected or changed. This test does not render GPU/headset frames.
"""
from __future__ import annotations
import argparse
import json
import os
from pathlib import Path
import re
import socket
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
        raise AssertionError("Native probe, actual game server and authored world must exist")
    with tempfile.TemporaryDirectory(prefix="link-magic-world-") as temporary:
        directory = Path(temporary)
        log_path = directory / "server.log"
        environment = os.environ.copy()
        environment["PYTHONIOENCODING"] = "utf-8"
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
                        raise AssertionError("Owned test game server exited during startup")
                    match = re.search(r"cooperative PvE alpha[^\r\n]*127\.0\.0\.1:(\d+)", log_path.read_text(encoding="utf-8", errors="replace"))
                    if match:
                        port = int(match.group(1))
                        with socket.create_connection(("127.0.0.1", port), timeout=.2):
                            pass
                        break
                    time.sleep(.025)
                if port is None:
                    raise AssertionError("Owned game server did not publish its ephemeral port")
                result = subprocess.run([
                    str(probe), "--worlds", str(worlds), "--address", f"link://127.0.0.1:{port}/link-game",
                ], stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=25)
                if result.returncode:
                    raise AssertionError("Native magic integration failed: " + result.stderr.decode("utf-8", "replace"))
                report = json.loads(result.stdout.decode("utf-8-sig"))
                assert report["passed"] is True and report["headless"] is True
                assert report["graphicsVerified"] is False and report["headsetVerified"] is False
                assert report["bindingErrors"] == 0 and report["activePlayers"] == 2 and report["networkSnapshots"] >= 5
                assert report["nodes"] <= 500 and report["bindings"] >= 20 and report["particleCount"] == 256
                assert report["queuedCasts"] == 3 and report["manaSpent"] > 45
                for name in ("fireballShared", "flightAbovePlayerBounds", "frostShared", "lightningBeamShared", "spellSelection", "statusSuppressesCasting", "privateMana", "fixedParticleIds", "staleEffectsHidden"):
                    assert report[name] is True, name
                for name in ("paletteRaycast", "paletteCentered", "paletteButtonsInteractive", "meleePrimaryMiss", "meleeNearestLiveTarget", "meleeControllerAim", "meleeAcceptedPose", "meleeSuppressionGuards", "meleeSingleIntent", "meleeDirectClick", "meleeReachBounded", "meleeConeBounded", "magicFreeAimSharedDirection", "magicFreeAimIgnoresMonsterCenter", "magicFreeAimGuards"):
                    assert report[name] is True, name
                assert report["fullCapScriptBudget"] is True and report["fullCapCleanup"] is True
                assert report["fullCapProjectiles"] == 16 and report["fullCapEffects"] == 16 and report["fullCapStatuses"] == 12
                assert report["fullCapFrames"] == 96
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
    print("PASS actual magic world: two native shared clients, real server spell costs and flight, above-player-height fireball/frost particles, shared lightning beam, semantic selection, centered palette, shared offensive free-aim direction, melee controller reach/cone/menu guards, fixed particle IDs and stale-state cleanup; no GPU/headset claim")


if __name__ == "__main__":
    main()
