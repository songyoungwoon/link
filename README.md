<p align="center">
  <img src="docs/assets/link-banner.svg" alt="LINK — Linked Interactive Network. Every World. One Link." width="100%">
</p>

<p align="center">
  <strong>English</strong> · <a href="README.ko.md">한국어</a>
</p>

# LINK

**Every World. One Link.**

Build a world. Give it an address. Let someone step inside.

**LINK — Linked Interactive Network** is a project for connecting virtual worlds through a common protocol, a native browser, and shared world standards. A creator describes a place: its structure, its behavior, its appearance. A visitor opens a `link://` address and enters it. A portal can lead to another world.

**Our vision: An open standard for connected virtual worlds.**

The direction is an ecosystem where creators can author worlds and people can move between them through one browser. The current implementation is an **experimental v0.1**, with a native C++20 browser on Windows, local worlds, and a direct **LINK TCP v0.1 transport**. Open a world from another computer with `link://192.168.0.10:8000/hello-world`, using that server's actual IPv4 address.

**[Create your first world →](docs/guides/README.md)** · [Element](docs/guides/element.md) · [Script](docs/guides/script.md) · [Style](docs/guides/style.md)

## One ecosystem, three foundations

| Foundation | Purpose | In this prototype |
| --- | --- | --- |
| **LINK Protocol** | Define world addresses, navigation, and browser ↔ world/server communication contracts. | Local `link://local/...` addresses, IPv4 server connections, a binary handshake and resource exchange, and portal navigation. |
| **LINK Browser** | Visit, render, explore, and interact with worlds. | A Windows native app with 3D rendering, walking, interaction, reload, and world lifecycle management. |
| **World Standards** | Give creators a common way to describe worlds. | **Element** for structure, **Script** for behavior, **Style** for appearance, parsed and executed by the C++ runtime. |

These parts develop together. The protocol defines addresses and how world documents reach the browser. The standards describe what is there. The browser brings it to life. The [LINK TCP v0.1 contract](docs/link-protocol-v0.1.md) defines a binary handshake and bounded resource messages over one TCP connection per world load. World documents remain at v0.1; HTTP is not used.

## Create a world

A world is a small set of editable documents:

```text
first-world/
├── world.link           # Identity, entry camera, and document references
├── scene.element        # Objects, components, and visual elements
├── appearance.style     # Materials and appearance rules
└── scripts/
    └── pulse.script     # Behavior written in LINK Script
```

- **[Element](docs/guides/element.md)** composes Objects, Components, and Elements into a hierarchy. Parent transforms carry the parts together.
- **[Script](docs/guides/script.md)** adds local state, frame updates, and click behavior through a small API and lifecycle hooks.
- **[Style](docs/guides/style.md)** defines materials and class/ID rules. Change the document and reload to see the result.

The browser reads the world documents at runtime. Editing a world's structure, behavior, or appearance does not require recompiling the browser.

The visual editor **[LINK Architect](docs/architect.md)** and its LINKAuthor CLI live in the independent `link-architect` project, alongside LINK Browser and LINK Server. The shared **[authoring-v1 contract](docs/authoring-v1.md)** and [AI authoring guide](docs/guides/ai-authoring.md) remain documented here; run their tool examples from the Architect project. Existing world syntax and LINK protocol versions are unchanged.

Start with the **[authoring guide](docs/guides/README.md)** and its **[runnable first-world example](docs/guides/examples/first-world/world.link)**. The full [language specification](native/docs/language.md) documents the grammar, APIs, validation, and budgets.

## Run LINK Browser

**Requirements:** Windows 10/11 x64, Visual Studio 2022 with **Desktop development with C++**, a Windows SDK, and CMake tools. The native implementation uses C++20, Win32, and WGL/OpenGL.

From the repository root, PowerShell can build and test using the helper, which also finds Visual Studio's CMake when it is outside `PATH`:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-native.ps1 -Test
.\build\native\Release\LINK.exe
```

With CMake available in a developer terminal:

```powershell
cmake --preset windows
cmake --build --preset release --parallel
ctest --preset release
.\build\native\Release\LINK.exe
```

Once built, **[LINK_START.cmd](LINK_START.cmd)** opens the home screen. World files are copied beside the executable in `worlds/`. Keep that directory with the app when moving the build; another PC also needs a compatible MSVC runtime. Initial tool installation may need downloads. Bundled local worlds run offline; remote worlds download their documents, scripts, and images from the selected server.

![LINK Browser home](docs/assets/browser-home.png)

Open the tutorial world directly from its source directory:

```powershell
.\build\native\Release\LINK.exe --worlds "$PWD\docs\guides\examples" --open link://local/first-world
```

Or choose the repository's demo worlds:

```powershell
.\build\native\Release\LINK.exe --worlds "$PWD\native\worlds" --open link://local/room-a
```

`--worlds` selects an explicit local root; relative document references resolve inside each world. See [LINK Protocol: local addresses](docs/link-local-v0.1.md). If the checkout moved, the build helper regenerates stale CMake paths; `-Fresh -Test` also requests a clean configuration.

## Shared worlds and RPGs (experimental)

Worlds opting into `shared-state-v1` can receive player/monster snapshots and send interaction intents to a remote LINK server. Combat and rewards are server-owned. See the [shared state and Script bridge](docs/shared-state-v1.md). Use distinct profiles, such as `--profile alice --player-name Alice`, to test multiple characters on one PC.

Worlds may also opt into [input-v1](docs/input-v1.md) for semantic menu input: **Tab** in the desktop viewport or **left Y** on a Quest controller. ASTERFALL uses it to open and close a personal status panel.

## Windows PC VR (experimental)

The OpenXR mode renders existing LINK worlds on a Windows PC for a headset connected through Quest Link or Air Link. The default Windows build includes OpenXR support. Run [LINK_START.cmd](LINK_START.cmd), then press **F8** to open the browser Home screen in VR. To start directly in VR, run `.\build\native\Release\LINK.exe --vr`. Use controller rays and the virtual keyboard to enter addresses or select worlds. Click the right thumbstick to open the browser panel in a world; Home keeps VR connected. **F8** toggles VR, **F6** opens the panel, and **F9** recenters. World Standards v0.1 and LINK TCP stay the same. See [VR setup, controls, and diagnostics](docs/vr.md). A user has confirmed existing worlds work on Quest 3 through Air Link. New game performance still requires headset testing; synthetic runtime tests remain separate.

## Standalone Meta Quest (Android alpha)

A standalone arm64 Android build now reuses the LINK language runtime, browser Home, controller input and direct LINK TCP transport on the headset. Use the development [build script](scripts/build-quest.ps1) to create the APK, then connect a Quest with USB debugging enabled and use the [installation script](scripts/install-quest.ps1) with `-Launch` from PowerShell. The APK is written to `build/quest/LINK-Quest-debug.apk`. This first GLES renderer uses simple lighting; desktop rendering parity and physical headset validation remain separate milestones. See [Quest setup, installation and test checklist](docs/quest.md).

Save LINK addresses with the address-bar star or **Ctrl+D** on Windows, or **Save world** in the VR browser panel. Saved worlds persist on each device. See [bookmarks](docs/bookmarks.md).

The first opt-in voice chat connects Windows and Quest players in the same LINK Game world using native WebRTC and Opus. Choose **Join voice** in VR or the Windows browser menu; microphone access begins after consent. Start with two users on the same LAN. See [voice setup and validation](docs/voice.md).

## Open a world over LAN

The server is a separate sibling repository, `link-server`, using Python 3.10+ and its standard library. Update both the server and browser. The current browser uses native LINK TCP; older HTTP-based builds use a different transport.

On the server PC, from `link-server`:

```powershell
.\LINK_SERVER_START.cmd
# Or choose an explicit world root:
python .\link_server.py --host 0.0.0.0 --port 8000 --worlds "C:\LINK\worlds"
```

Use the IPv4 address printed by the server for the active Ethernet or Wi-Fi adapter. `0.0.0.0` is a bind setting; `127.0.0.1` reaches only the same PC. On another PC on the same trusted network, enter the server address in LINK Browser or run this from the browser repository:

```powershell
.\build\native\Release\LINK.exe --open link://192.168.0.10:8000/hello-world
```

Replace `192.168.0.10` with the server's actual IPv4 address. Omitting the port uses `8000`. The server's `hello-world` and `second-world` examples include an image, a client-side Script, and portals that stay on the same server. **F5** fetches a fresh world; failed or cancelled loading keeps the current world.

This is plaintext LINK over TCP for a trusted network. A custom protocol does not provide encryption or server authentication by itself. TLS, DNS/IPv6, authentication, multiplayer state, and OS `link://` handler registration are future work. There is no HTTP fallback; `--transport http` on the server is an explicit compatibility mode for older browsers only. The server does not change Windows Firewall. See the [LAN contract and setup guide](docs/link-lan-v0.1.md) for resource limits, hosting existing worlds, and connection checks.

## Explore and interact

The home screen centers **LINK** and an address field above a row of shortcuts: **흑룡이 전시회**, **Room A**, **Room B**, **Motor Lab**, and **Enter LINK**. Choose **Enter LINK** to travel through a native 3D data stream, pass into light, and arrive in NEXUS. The connection sequence takes about 6.9 seconds, holding in light if the destination needs more preparation. **Esc** cancels back to Home. See the [connection experience](docs/connection-experience.md), or enter another world address and press **Enter**. Inside a world, a compact address bar leaves room for exploration.

**Ctrl+L** releases mouse look and selects the address, **F5** reloads the world documents and resets runtime state, and **F12** toggles developer tools with the inspector and execution log. Developer tools start hidden. **Esc** releases mouse look, cancels the connection sequence or loading, or closes a photograph.

| Context | Controls |
| --- | --- |
| Walking worlds | Click the viewport once, then **WASD / arrow keys** to move and **move the mouse** to look around. **Esc** releases the cursor. |
| Observation worlds | **Left drag** to orbit, **right drag** to pan, **wheel** to zoom. |
| Interactive objects | While mouse look is engaged, aim at the viewport center and left-click to interact. In observation mode, click the element under the cursor. |
| Photographs | **Double-click** to open a larger view; **← / →** changes photos and **Esc** closes it. |
| Portals | Walk into the portal's trigger to prepare and open its destination LINK address. |

The first click in a walking world engages mouse look without attacking or interacting. The cursor is hidden and stays inside the viewport until **Esc**, address or menu access, a status menu, focus loss, navigation, Home, or VR entry releases it. Click the viewport again to resume. Headset tracking and observation-world drag controls keep their existing behavior.

## What works today

- A C++ lexer, document parsers, and an AST interpreter for LINK's own authoring languages.
- A renderer-independent object model with hierarchy, transforms, IDs, state, and instance-local script storage.
- Style resolution, primitive geometry, local or downloaded image resources, and native rendering.
- Experimental `particles-v1`: bounded particle systems, local-neighbor queries, vector math, and Script-driven artificial-life experiments. [Authoring guide](docs/guides/particles.md).
- Walking and local or remote portals, bounded LINK resource transfers, cancellable loading, fresh reload, validation errors, and cleanup when worlds change.
- Automated core, image, and path-confinement checks, plus native input smoke tests. Run the included checks with `ctest --preset release` after building.

This prototype targets **trusted local documents and trusted LAN servers**. Downloaded Script runs in each browser's world instance through the same constrained API. Input and interpreter budgets are implemented; process isolation and stronger permissions remain future work. The grammar and APIs are experimental and may change.

## Worlds to try

The included worlds exercise the same browser and runtime:

| World | Address | Try it |
| --- | --- | --- |
| Photo corridor — **흑룡이 전시회** | `link://local/heukryong` | Walk past photographs, double-click an image, and enter the portal at the end. |
| NEXUS | `link://local/nexus` | Pass through a colorful data stream and the light at its end, then explore a digital world with orbital structures and a gate to Hello World. [Visitor guide](docs/nexus.md). |
| Hello World | `link://local/hello-world` | Step through the corridor portal onto a cosmic plaza. Walk toward monumental 3D letters and a vast ring beneath planets and stars. |
| [AFTERLIGHT](docs/afterlight.md) | `link://local/afterlight` | Explore a small afternoon room with baked daylight; open a book and toggle a table lamp. |
| [PARTICLE LIFE](docs/particle-life.md) | `link://local/particle-life` | An image-free particle lab: local interactions, energy, bounded reproduction, and a movable source. |
| Room A | `link://local/room-a` | Open a hinged door and watch a time-based rotating sculpture. |
| Room B | `link://local/room-b` | Test independent object state with two breakable stones. |

Photo originals are read-only inputs; the demo uses separate display copies. [Demo and asset notes](docs/exhibition.md) cover preparation. The gallery is one example of what a world can contain.

## Models, materials and lighting

LINK loads self-contained GLB models and plays skeletal animation clips from Script. Model materials support base color, normal, metallic-roughness, occlusion and emissive textures, with toon or PBR shading selected in Style. See the [models-v1 authoring profile](docs/models-v1.md).

The optional [lighting-v1 profile](docs/lighting-v1.md) adds model-only directional shadows, HDR environment lighting, up to four point lights, and ACES exposure. Existing worlds retain their earlier lighting. These features extend LINK's native renderer.

The separate `link-game` project provides Moon Garden for character animation and **Stone Sanctum** for textured stone and lighting. Run its server, then `LINK_GAME_SANCTUM.cmd`, or open `link://SERVER:8002/stone-sanctum`. Advanced lighting is provided by the Windows PC/OpenXR renderer; the standalone Quest alpha uses the basic mobile lighting backend.

Static GLB cells now use per-view frustum rejection, and PC/Quest can revalidate retained assets through the optional LINK resource cache. The new large exploration biomes remain whole-world loads. See the [large-world foundation and next streaming steps](docs/large-world-foundation.md).

## Where LINK is heading

The long-term goal is a connected-world ecosystem with interoperable authoring and multiple implementations. Work ahead includes:

- Versioned world contracts and clearer interoperability requirements.
- DNS and server discovery, TLS transport, authentication, and interoperable protocol profiles.
- World permissions, stronger execution isolation, and shared state.
- Broader native platform support and expanded immersive input and rendering.

These are project directions beyond the current local and LAN prototype. An open standard is the vision; v0.1 is the starting point for testing its ideas in a working browser.

**Build a world. Explore the boundaries. Help shape how worlds connect.**

[Authoring guides](docs/guides/README.md) · [World Standards](docs/link-world-v0.1.md) · [Local protocol](docs/link-local-v0.1.md) · [LINK TCP protocol](docs/link-protocol-v0.1.md) · [LAN setup](docs/link-lan-v0.1.md) · [Run LINK Browser](#run-link-browser)


NPCs can now travel between cooperating LINK servers while browsers observe their durable identity, position and animation. See the experimental [NPC travel profile](docs/npc-travel-v1.md) and the sibling `link-game` two-server demo.

## License

The source code, standards documents, authoring guides, examples, and non-photographic project assets are licensed under the **[Apache License 2.0](LICENSE)**.

Personal photograph originals in `image/**` and their display copies in `native/worlds/heukryong/assets/**` are **excluded from Apache 2.0** and covered by the separate [photo asset terms](ASSET_LICENSE.md). Those terms permit the photographs to accompany the included LINK demo for building, running, testing, and viewing it; they do not grant general permission to reuse the photographs.

Apache 2.0 does not grant general trademark permission for the LINK name or logo; Section 6 of [LICENSE](LICENSE) applies.

## Motor Lab

Open **Motor Lab** from Home or visit `link://local/motor-lab` to drive a car assembled from individual parts, measure braking, and run barrier-impact experiments. The opt-in `vehicle-v1` profile connects Element assemblies, Script telemetry, and Style materials to a bounded planar vehicle simulation with per-part damage.

[Visit the lab and controls](docs/motor-lab.md) · [Vehicle authoring profile and simulation limits](docs/vehicle-v1.md)
