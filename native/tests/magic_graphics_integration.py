"""Exercise the actual magic world in LINK's Windows GPU browser.

Starts an owned loopback LINK server on port 0 with a temporary SQLite database.
The test-only join fixture starts a new character at 55 HP so an ordinary heal
can be verified. No production server, player profile, input device or desktop
window is inspected or controlled. The browser exercises its own native input.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import threading


def inspect_capture(path: Path) -> dict:
    data = path.read_bytes()
    if len(data) < 54 or data[:2] != b"BM":
        raise AssertionError(f"Invalid native GPU bitmap: {path.name}")
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bits = struct.unpack_from("<H", data, 28)[0]
    if width < 640 or abs(height) < 400 or bits != 24:
        raise AssertionError(f"Unexpected GPU capture geometry: {path.name}")
    stride = (width * 3 + 3) & ~3
    if len(data) < offset + stride * abs(height):
        raise AssertionError(f"Truncated GPU capture: {path.name}")
    pixels = data[offset:offset + stride * abs(height)]
    # Confirm an actual scene reached readback, rather than an empty framebuffer.
    colors = {pixels[i:i + 3] for i in range(0, len(pixels) - 2, 3 * 31)}
    if len(colors) < 64:
        raise AssertionError(f"GPU capture is nearly uniform: {path.name}")
    return {"file": path.name, "width": width, "height": abs(height),
            "sampledColors": len(colors), "sha256": hashlib.sha256(pixels).hexdigest()}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--game-root", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    executable, game_root, output = (path.resolve() for path in (args.executable, args.game_root, args.output))
    if os.name != "nt":
        parser.error("The GPU browser diagnostic requires Windows.")
    if not executable.is_file() or not (game_root / "server" / "asterfall.py").is_file() or not (game_root / "worlds" / "link-game" / "world.link").is_file():
        parser.error("The native executable and actual LINK Game server/world must exist.")
    output.mkdir(parents=True, exist_ok=True)
    native_report_path = output / "browser.json"
    native_report_path.unlink(missing_ok=True)
    (output / "integration.json").unlink(missing_ok=True)
    sys.path.insert(0, str(game_root))
    from server.asterfall import create_server

    captures = []
    audit = {"joinedCharacters": 0, "initialHp": 55, "acceptedSpells": [], "costs": [], "healHpRestored": 0}
    browser = None
    server = None
    server_thread = None
    environment = os.environ.copy()
    environment["PYTHONIOENCODING"] = "utf-8"
    with tempfile.TemporaryDirectory(prefix="link-magic-gpu-") as temporary:
        directory = Path(temporary)
        try:
            server = create_server("127.0.0.1", 0, game_root / "worlds", directory / "characters.sqlite3")
            game = server.game
            original_join, original_cast = game.join, game.magic.cast

            def join_fixture(token, name):
                with game.lock:
                    player, credential = original_join(token, name)
                    # A private, new database is used for each test. This fixture
                    # is never exposed as a server action or administrative RPC.
                    player.hp = audit["initialHp"]
                    game.store.save(player)
                    audit["joinedCharacters"] += 1
                    return player, credential

            def observe_cast(player, action, now):
                with game.lock:
                    mana, hp = player.mana, player.hp
                    original_cast(player, action, now)
                    if player.mana < mana - .5:
                        audit["acceptedSpells"].append(action["spell"])
                        audit["costs"].append(round(mana - player.mana, 3))
                        if action["spell"] == "heal":
                            audit["healHpRestored"] += player.hp - hp

            game.join, game.magic.cast = join_fixture, observe_cast
            server_thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": .025}, name="magic-gpu-loopback", daemon=True)
            server_thread.start()
            port = server.server_address[1]
            command = [str(executable), "--magic-smoke", str(native_report_path),
                       "--open", f"link://127.0.0.1:{port}/link-game",
                       "--player-name", "Magic GPU QA", "--profile-directory", str(directory / "profile")]
            with (output / "browser.log").open("wb") as log:
                browser = subprocess.Popen(command, cwd=str(executable.parent), env=environment,
                                           stdout=log, stderr=subprocess.STDOUT,
                                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
                try:
                    returncode = browser.wait(timeout=60)
                except subprocess.TimeoutExpired:
                    raise AssertionError("Owned magic graphics browser exceeded its 60 second deadline") from None
            if not native_report_path.is_file():
                raise AssertionError("The graphics browser did not write browser.json; see browser.log")
            native_report = json.loads(native_report_path.read_text(encoding="utf-8-sig"))
            if returncode or native_report.get("passed") is not True:
                raise AssertionError("Native magic GPU test failed: " + native_report.get("failure", "see browser.log"))
            for feature in ("nativeKeyboardFireball", "nativeKeyboardFrost", "nativeKeyboardLightning", "nativeKeyboardHeal",
                            "fixedParticleIds", "statusSuppressesCasting", "statusPreservesMana", "homeReleasesResources", "graphicsVerified"):
                if native_report.get(feature) is not True:
                    raise AssertionError("Missing GPU/native input verification: " + feature)
            assert native_report["headsetVerified"] is False
            assert native_report["particleCount"] == 256 and native_report["bindings"] >= 20
            assert native_report["nodes"] <= 500 and native_report["worldTextures"] >= 1
            assert native_report["queuedCasts"] == 4 and native_report["manaSpent"] >= 70
            assert native_report["initialHp"] == audit["initialHp"] and native_report["finalHp"] > native_report["initialHp"]
            assert native_report["liveTexturesAfterHome"] == native_report["liveModelsAfterHome"] == 0
            assert native_report["gpuCaptures"] == 5 and native_report["renderedFrames"] >= 8
            assert native_report["freeCursorPalette"] and native_report["uiDoesNotCast"] and native_report["resumeClickConsumed"]
            assert audit["joinedCharacters"] == 1
            assert audit["acceptedSpells"] == ["fireball", "frost", "lightning", "heal"], audit["acceptedSpells"]
            assert audit["costs"] == [14, 18, 24, 25], audit["costs"]
            assert audit["healHpRestored"] == 40
            for scene in ("overview", "fireball", "frost", "lightning", "heal"):
                captures.append(inspect_capture(native_report_path.with_suffix("." + scene + ".bmp")))
            assert len({capture["sha256"] for capture in captures}) == len(captures)
            report = {"passed": True, "graphicsVerified": True, "headsetVerified": False,
                      "nativeReport": native_report_path.name, "serverAudit": audit, "captures": captures}
            (output / "integration.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        finally:
            if browser is not None and browser.poll() is None:
                browser.terminate()
                try:
                    browser.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    browser.kill()
                    browser.wait(timeout=5)
            if server is not None:
                if server_thread is not None and server_thread.is_alive():
                    server.shutdown()
                server.server_close()
            if server_thread is not None:
                server_thread.join(timeout=5)
                if server_thread.is_alive():
                    raise AssertionError("Owned test server did not shut down")
    print("PASS actual GPU magic: native 1/2/3/4 and F, four server-owned casts and costs, projectile bodies/trails, lightning beam, healing HP/ring, fixed 256 particle slots, Tab input isolation, five GPU captures, Home resource cleanup; no headset claim")


if __name__ == "__main__":
    main()
