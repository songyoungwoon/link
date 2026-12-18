"""Run the real MOTOR LAB world through a deterministic software OpenXR runtime.

Checks seated vehicle movement and release-before-rearm after lost XR focus.
This exercises the Windows loader, browser, GL eye images and vehicle simulation;
it does not verify a headset, Quest hardware, tracking hardware, or human comfort.
XR_RUNTIME_JSON and the fixture selector are changed only in the child process.
"""
from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

RUNTIME_NAME = "LINK Synthetic Test Runtime"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def run(executable: Path, runtime: Path, output: Path, worlds: Path | None = None) -> None:
    executable = executable.resolve()
    runtime = runtime.resolve()
    output = output.resolve()
    worlds = worlds.resolve() if worlds is not None else executable.parent / "worlds"
    require(executable.is_file(), f"Missing Browser executable: {executable}")
    require(runtime.is_file(), f"Missing synthetic runtime DLL: {runtime}")
    require((worlds / "motor-lab" / "world.link").is_file(), f"Missing actual MOTOR LAB world: {worlds}")
    output.mkdir(parents=True, exist_ok=True)
    browser_report = output / "browser.json"
    runtime_report = output / "runtime.json"
    for report in (browser_report, runtime_report):
        report.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(prefix="link-vehicle-xr-") as temporary:
        directory = Path(temporary)
        # The loader-facing path is ASCII even if the source repo path contains Korean.
        staged_runtime = directory / "link_xr_test_runtime.dll"
        shutil.copy2(runtime, staged_runtime)
        manifest = directory / "runtime.json"
        manifest.write_text(json.dumps({
            "file_format_version": "1.0.0",
            "runtime": {"name": RUNTIME_NAME, "library_path": str(staged_runtime), "api_version": "1.1"},
        }), encoding="utf-8")
        environment = os.environ.copy()
        for name in ("LINK_XR_TEST_VISIBLE_ONLY", "LINK_XR_TEST_UNTRACKED_CONTROLLERS", "LINK_XR_TEST_REJECT_BINDINGS"):
            environment.pop(name, None)
        environment["XR_RUNTIME_JSON"] = str(manifest)
        environment["LINK_XR_TEST_REPORT"] = str(runtime_report)
        environment["LINK_XR_TEST_VEHICLE"] = "1"
        process = subprocess.run([
            str(executable), "--worlds", str(worlds), "--open", "link://local/motor-lab",
            "--vr-smoke", str(browser_report),
        ], env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=55)
        log = process.stdout.decode("utf-8", errors="replace")
        (output / "browser.log").write_text(log, encoding="utf-8")
        require(process.returncode == 0, f"Vehicle VR smoke exited {process.returncode}:\n{log}")
        require(browser_report.is_file() and runtime_report.is_file(), f"Missing Browser/runtime report:\n{log}")
        app = json.loads(browser_report.read_text(encoding="utf-8-sig"))
        fixture = json.loads(runtime_report.read_text(encoding="utf-8-sig"))

        require(app.get("passed") is True, f"Browser reported a VR failure: {app}")
        require(app.get("syntheticRuntime") is True and RUNTIME_NAME in app.get("runtime", ""), "Must use the selected software runtime")
        require(app.get("headsetFramesVerified") is False and app.get("humanComfortVerified") is False, "Synthetic execution must not claim headset or comfort verification")
        require(app.get("submittedFrames") == 120 and app.get("trackedHeadSamples") == 120, "Must render 120 tracked stereo frames")
        require(app.get("vehicleDrivingFrames", 0) >= 75, f"Y must enter the actual authored car: {app}")
        require(app.get("vehicleDistance", 0) > .3 and app.get("vehicleMaxSpeedKph", 0) > 3, f"Controller accelerator must move the component-built car: {app}")
        require(app.get("vehiclePedalSuppressedFrames", 0) >= 15, f"Held accelerator must remain suppressed for frames 61..75 after focus returns: {app}")
        require(app.get("vehiclePedalArms", 0) >= 2, f"Controls must arm initially and rearm after the neutral sample at frame 76: {app}")
        seat_error = app.get("vehicleSeatError")
        require(isinstance(seat_error, (int, float)) and math.isfinite(seat_error) and seat_error < 1e-6, f"Seated rig must preserve the measured physical head offset: {app}")
        require(app.get("rigMovementFrames", -1) == 0 and app.get("rigTurnFrames", -1) == 0, "Seated left-stick steering must not also walk or snap-turn the VR rig")
        require(app.get("triggerInteractions", -1) == 0 and app.get("menuInteractions", -1) == 0, "Driving triggers and Y enter must not leak to world selection/menu actions")
        require("Vehicle API requires" not in log and "Rendering stopped" not in log and "[error]" not in log, f"Vehicle world must run its actual Scripts and renderer without errors:\n{log}")

        require(fixture.get("vehicleScenario") is True and fixture.get("vehicleFocusLost") is True and fixture.get("vehicleFocusReturned") is True, "Runtime must exercise focused-visible-focused transitions")
        require(fixture.get("vehicleHeldAfterFocusSamples") == 15 and fixture.get("vehicleNeutralSamples") == 5, "Must supply held input after refocus, followed by explicit neutral")
        require(fixture.get("vehicleAcceleratorSamples") == 56, "Must supply both acceleration intervals")
        require(fixture.get("moveStickSamples") == 11 and fixture.get("turnStickSamples") == 0, "Must exercise steering without a snap-turn input")
        require(fixture.get("focusedFrames") == 97 and fixture.get("unfocusedFrames") == 23, "Must include initial 12 unfocused frames plus loss at frames 50..60")
        require(fixture.get("unfocusedInputCalls") == 0 and fixture.get("focusedSyncs") == 97, "No action reads or haptics may occur while unfocused")
        require(fixture.get("haptics") == 0, "Driving triggers must not select world objects")
        require(fixture.get("orderErrors") == 0 and fixture.get("resourcesReleased") is True, f"XR frame ordering and teardown must remain balanced: {fixture}")
        require(fixture["waitFrames"] == fixture["beginFrames"] == fixture["endFrames"] == 120, "Every frame must wait, begin and end once")
        require(fixture["submittedFrames"] == app["submittedFrames"], "Browser/runtime frame counts must match")
        require(fixture["acquiredImages"] == fixture["waitedImages"] == fixture["releasedImages"] == 240, "Every stereo image must be acquired, waited and released")
        require(fixture["createdSwapchains"] == fixture["destroyedSwapchains"] == 2, "Both eye swapchains must be destroyed")
        require(fixture["createdSpaces"] == fixture["destroyedSpaces"] == 4, "Reference and controller spaces must be destroyed")
        require(fixture.get("eyeTexturesWritten") is True and fixture["leftEyeHash"] != fixture["rightEyeHash"], "Actual GL stereo eye textures must be rendered and different")
        combined = {"passed": True, "kind": "synthetic-openxr-vehicle-integration", "syntheticRuntime": True,
                    "headsetFramesVerified": False, "humanComfortVerified": False, "browser": app, "runtime": fixture}
        (output / "validation.json").write_text(json.dumps(combined, indent=2) + "\n", encoding="utf-8")
        print("PASS synthetic MOTOR LAB: 120 stereo frames, Y enters actual 28-part car, trigger driving and steering, lost-focus held-pedal suppression and neutral rearm, physical seated-head offset, balanced XR/GL teardown. No headset validation.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--worlds", type=Path)
    args = parser.parse_args()
    run(args.executable, args.runtime, args.output, args.worlds)


if __name__ == "__main__":
    main()
