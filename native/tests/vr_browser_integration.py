"""Exercise the browser-owned VR Home, navigation menu and virtual address keyboard.

The real OpenXR loader/backend renders both eye textures. Controller rays and
button edges come from the QA-only synthetic runtime, not direct model calls.
No headset, physical tracking or human comfort is verified. Runtime selection
and the bounded event script exist only in the launched process environment.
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


def layout_from_probe(probe: Path) -> dict:
    require(probe.is_file(), f"Missing VR browser layout probe: {probe}")
    result = subprocess.run([str(probe), "--layout"], stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=10)
    require(result.returncode == 0,
            f"Layout probe failed: {result.stderr.decode('utf-8', errors='replace')}")
    layout = json.loads(result.stdout.decode("utf-8-sig"))
    for section in ("home", "homeKeyboard", "toolbar", "toolbarKeyboard"):
        require(isinstance(layout.get(section), list), f"Layout probe omitted {section}")
    return layout


def centre(layout: dict, section: str, identifier: str) -> tuple[float, float]:
    widget = next((item for item in layout[section] if item.get("id") == identifier), None)
    require(widget is not None, f"Missing widget {section}/{identifier}")
    require(widget.get("enabled", True) is True, f"Widget is disabled: {identifier}")
    x, y, width, height = (widget[name] for name in ("x", "y", "width", "height"))
    require(all(isinstance(value, (int, float)) and math.isfinite(value)
                for value in (x, y, width, height)), f"Nonfinite widget rectangle: {widget}")
    require(width > 0 and height > 0 and 0 <= x < x + width <= 1.000001
            and 0 <= y < y + height <= 1.000001, f"Invalid widget rectangle: {widget}")
    return x + width / 2, y + height / 2


def controller_script(layout: dict) -> tuple[str, int]:
    events: dict[int, tuple[float, float, int, int]] = {0: (.5, .5, 0, 0)}

    def pulse(frame: int, section: str, identifier: str) -> None:
        u, v = centre(layout, section, identifier)
        events[frame] = (u, v, 1, 0)
        events[frame + 1] = (u, v, 0, 0)

    # Leave generous frame intervals for asynchronous world activation and fonts.
    pulse(25, "home", "room_a")
    events[100] = (.5, .5, 0, 1)  # Dedicated right-stick browser button; Y stays a world action.
    events[101] = (.5, .5, 0, 0)
    pulse(125, "toolbar", "home")
    pulse(150, "home", "address")
    pulse(160, "homeKeyboard", "key:clear")
    address = "link://local/room-b"
    for index, character in enumerate(address):
        pulse(180 + index * 6, "homeKeyboard", "key:" + character)
    pulse(320, "homeKeyboard", "open")
    script = "# frame u v select browserMenu\n" + "".join(
        f"{frame} {u:.9f} {v:.9f} {select} {menu}\n"
        for frame, (u, v, select, menu) in sorted(events.items()))
    return script, len(address)


def run(executable: Path, runtime: Path, output: Path, worlds: Path | None = None,
        layout_probe: Path | None = None) -> None:
    executable, runtime, output = executable.resolve(), runtime.resolve(), output.resolve()
    worlds = worlds.resolve() if worlds else executable.parent / "worlds"
    layout_probe = layout_probe.resolve() if layout_probe else executable.parent / "link_vr_browser_tests.exe"
    require(executable.is_file() and runtime.is_file(), "Missing Browser executable or synthetic runtime")
    require(all((worlds / world / "world.link").is_file() for world in ("room-a", "room-b")),
            f"Room A/B world documents are missing: {worlds}")
    layout = layout_from_probe(layout_probe)
    script, address_characters = controller_script(layout)
    output.mkdir(parents=True, exist_ok=True)
    browser_report, runtime_report = output / "browser.json", output / "runtime.json"
    for report in (browser_report, runtime_report):
        report.unlink(missing_ok=True)
    (output / "controller.events").write_text(script, encoding="ascii")
    (output / "layout.json").write_text(json.dumps(layout, ensure_ascii=False, indent=2), encoding="utf-8")
    with tempfile.TemporaryDirectory(prefix="link-vr-browser-") as temporary:
        directory = Path(temporary)
        staged_runtime = directory / "link_xr_test_runtime.dll"
        shutil.copy2(runtime, staged_runtime)
        manifest = directory / "runtime.json"
        manifest.write_text(json.dumps({"file_format_version": "1.0.0",
            "runtime": {"name": RUNTIME_NAME, "library_path": str(staged_runtime), "api_version": "1.1"}}),
            encoding="utf-8")
        event_path = directory / "controller.events"
        event_path.write_text(script, encoding="ascii")
        environment = os.environ.copy()
        for key in ("LINK_XR_TEST_VISIBLE_ONLY", "LINK_XR_TEST_UNTRACKED_CONTROLLERS",
                    "LINK_XR_TEST_REJECT_BINDINGS", "LINK_XR_TEST_VEHICLE", "LINK_XR_TEST_BROWSER",
                    "LINK_XR_TEST_BROWSER_SCRIPT"):
            environment.pop(key, None)
        environment.update({"XR_RUNTIME_JSON": str(manifest), "LINK_XR_TEST_REPORT": str(runtime_report),
                            "LINK_XR_TEST_BROWSER": "1", "LINK_XR_TEST_BROWSER_SCRIPT": str(event_path)})
        process = subprocess.run([str(executable), "--worlds", str(worlds),
            "--vr-browser-smoke", str(browser_report), "--vr-input-log", str(output / "input.log")],
            env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=55)
        log = process.stdout.decode("utf-8", errors="replace")
        (output / "browser.log").write_text(log, encoding="utf-8")
        require(process.returncode == 0, f"VR browser smoke exited {process.returncode}:\n{log}")
        require(browser_report.is_file() and runtime_report.is_file(), f"Missing browser/runtime report:\n{log}")
        app = json.loads(browser_report.read_text(encoding="utf-8-sig"))
        fixture = json.loads(runtime_report.read_text(encoding="utf-8-sig"))
        require(app.get("passed") is True, f"Browser rejected VR Home workflow: {app}")
        require(app.get("syntheticRuntime") is True and RUNTIME_NAME in app.get("runtime", ""),
                "Browser must identify the selected synthetic runtime")
        require(app.get("headsetFramesVerified") is False and app.get("humanComfortVerified") is False,
                "Software rendering cannot verify a headset or comfort")
        require(app.get("submittedFrames", 0) >= 360 and app.get("trackedHeadSamples", 0) >= 360,
                f"Workflow must retain tracked stereo frames throughout: {app}")
        require(app.get("browserHomeFrames", 0) > 0 and app.get("browserPanelFrames", 0) > 0,
                f"Home/search panel must render without an active World: {app}")
        require(app.get("browserRoomAVisited") is True and app.get("browserRoomBVisited") is True,
                f"Controller shortcut and typed address must load both real worlds: {app}")
        require(app.get("browserReturnedHome") is True, f"Home must work without exiting VR: {app}")
        require(app.get("browserVirtualKeyPresses", 0) >= address_characters,
                f"Address must be typed with the visible VR keyboard: {app}")
        require(app.get("browserUiClicks", 0) >= address_characters + 5 and app.get("browserMenuOpens", 0) >= 1,
                f"Controller rays and the dedicated browser action must drive the workflow: {app}")
        require("Rendering stopped" not in log, f"VR Home rendering failed:\n{log}")
        require(fixture.get("browserScenario") is True and fixture.get("vehicleScenario") is False,
                "Must use the isolated browser scenario")
        require(fixture.get("createdSessions") == fixture.get("destroyedSessions") == 1,
                f"Home and world navigation must share one XR session: {fixture}")
        require(fixture.get("browserTriggerSamples") == address_characters + 5
                and fixture.get("browserMenuSamples") == 1,
                f"Every planned input edge must run exactly once: {fixture}")
        require(fixture.get("browserTouchBindings") == fixture.get("browserIndexBindings") == 1,
                f"Browser menu must bind the actual right-stick click on supported controllers: {fixture}")
        require(fixture.get("moveStickSamples") == fixture.get("turnStickSamples") == 0,
                "Panel navigation must not move or snap-turn the viewer")
        require(fixture.get("unfocusedInputCalls") == 0 and fixture.get("unfocusedFrames") == 12,
                "Input must wait for initial runtime focus")
        require(fixture.get("orderErrors") == 0 and fixture.get("resourcesReleased") is True,
                f"XR order or teardown failed: {fixture}")
        frames = app["submittedFrames"]
        require(fixture["waitFrames"] == fixture["beginFrames"] == fixture["endFrames"] == frames,
                "Every begun tracked frame must end, including Home/world transitions")
        require(fixture["submittedFrames"] == frames and fixture["acquiredImages"]
                == fixture["waitedImages"] == fixture["releasedImages"] == frames * 2,
                "Every submitted stereo image must acquire, wait and release")
        require(fixture["createdSwapchains"] == fixture["destroyedSwapchains"] == 2
                and fixture["createdSpaces"] == fixture["destroyedSpaces"] == 4,
                "Home/world transitions must retain eye swapchains and reference/controller spaces")
        require(fixture.get("eyeTexturesWritten") is True and fixture["leftEyeHash"] != fixture["rightEyeHash"],
                "Actual eye textures must be rendered and stereo must remain distinct")
        validation = {"passed": True, "kind": "synthetic-openxr-browser-home",
                      "headsetFramesVerified": False, "humanComfortVerified": False,
                      "browser": app, "runtime": fixture}
        (output / "validation.json").write_text(json.dumps(validation, indent=2) + "\n", encoding="utf-8")
        print("PASS VR browser Home: controller shortcut -> Room A -> browser menu -> Home -> "
              "virtual address keyboard -> Room B, one XR session, tracked stereo and balanced teardown. "
              "No headset verification.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--worlds", type=Path)
    parser.add_argument("--layout-probe", type=Path)
    args = parser.parse_args()
    run(args.executable, args.runtime, args.output, args.worlds, args.layout_probe)


if __name__ == "__main__":
    main()
