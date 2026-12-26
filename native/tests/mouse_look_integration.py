"""Check native mouse-look lifecycle in an owned LINK window.

No SendInput, physical mouse or keyboard events, production server, microphone,
or user profile is used. The diagnostic bypasses OS pointer clipping/hiding.
"""
from __future__ import annotations
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--worlds", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    executable, worlds, output = (path.resolve() for path in (args.executable, args.worlds, args.output))
    if os.name != "nt":
        parser.error("This diagnostic requires Windows.")
    if not executable.is_file() or not (worlds / "vr-room" / "world.link").is_file() or not (worlds / "room-a" / "world.link").is_file():
        parser.error("The native browser and vr-room / room-a local worlds must exist.")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(prefix="link-mouse-look-") as temporary:
        log_path = output.with_suffix(".log")
        with log_path.open("wb") as log:
            browser = subprocess.Popen([
                str(executable), "--worlds", str(worlds),
                "--profile-directory", str(Path(temporary) / "profile"),
                "--mouse-look-smoke", str(output),
            ], cwd=executable.parent, stdout=log, stderr=subprocess.STDOUT,
               creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            try:
                try:
                    returncode = browser.wait(timeout=45)
                except subprocess.TimeoutExpired:
                    raise AssertionError("Owned mouse-look window exceeded its 45 second deadline") from None
                if not output.is_file():
                    raise AssertionError("Mouse-look report was not written; see its adjacent log")
                report = json.loads(output.read_text(encoding="utf-8-sig"))
                if returncode or report.get("passed") is not True:
                    raise AssertionError("Native mouse look failed: " + report.get("failure", "see log"))
                for key in ("entryClickConsumed", "relativeWithoutButton", "anchoredEye", "escapeRelease", "unlockedIgnoresDelta", "addressRelease", "menuRelease", "focusRelease", "activationRelease", "navigationRelease", "observationDragPreserved", "homeCleanup"):
                    assert report[key] is True, key
                assert report["headsetVerified"] is False and report["physicalMouseVerified"] is False
                assert report["globalInputInjected"] is False
                assert abs(report["yawDelta"]) > .0001 and abs(report["pitchDelta"]) > .0001
            finally:
                if browser.poll() is None:
                    browser.terminate()
                    try:
                        browser.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        browser.kill()
                        browser.wait(timeout=5)
    print("PASS owned native mouse look: initial click isolation, no-button relative view rotation, stationary eye, Escape / address / menu / focus / navigation release, observation drag preserved and Home cleanup; no physical input claim")


if __name__ == "__main__":
    main()
