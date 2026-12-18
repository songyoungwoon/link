# NEXUS original world assets

Copyright 2026 Song Youngwoon. Source, authored documents, generated meshes and analytic HDR sky are original work under Apache-2.0. No third-party photographs, franchise art, downloaded models, fonts or remote services are embedded in this world.

The scene is built with Element, Script and Style. Five self-contained GLB files provide the arrival deck, data city, central gate rings, orbital sculpture, planets and geometric star field. Small authored primitives provide wayfinding and drifting packets. The home entry first plays the browser-owned [data-flow connection sequence](connection-experience.md). This destination prepares behind it. On arrival or a same-world reload, the continuous deck remains visible while a six-second world-local Script sequence lights beacons, sends a signal along the path and materializes the rings and distant structures. The viewer camera remains under user control. Gate selection charges the aperture; crossing the authored portal opens the existing Hello World.

## Reproduce

```powershell
python .\tools\generate_nexus.py
```

Python 3.10+ standard library only. The generator resolves its output from its own path, uses fixed random seeds and runs offline. It regenerates `native/worlds/nexus/`, including the manifest, Element, Style, Scripts, GLB files, HDR and `ASSET_SOURCE.json`. Hand edits inside that directory should be made in the generator too.

## Geometry

| Asset | Vertices | Triangles | Bytes |
| --- | ---: | ---: | ---: |
| `architecture.glb` | 20742 | 10752 | 570356 |
| `portal-ring.glb` | 5140 | 7200 | 172908 |
| `inner-ring.glb` | 2672 | 3712 | 92100 |
| `cosmos.glb` | 16578 | 18224 | 513596 |
| `orbit.glb` | 2325 | 3600 | 83108 |

Total authored nodes: 110. Total model triangles: 43488. Each GLB fits the current models-v1 source budgets and contains only original geometry and material factors. None references external buffers or textures.

`lighting/lattice-sky.hdr` is an original 512×256 equirectangular RGBE radiance field generated from smooth spherical cyan/violet curves. It is not a photograph or image of another game's scenery. The generator writes complete bounded Radiance scanlines. The environment uses the browser's existing HDR sky and lighting pipeline; it adds no new fullscreen effects or rendering backend.

`ASSET_SOURCE.json` records byte sizes, geometry counts, author, license and SHA-256 hashes for all generated model and HDR assets. The GLB triangle directions, finite coordinates, unit normals and deterministic regeneration were checked; the native world test and actual GPU entry/interaction/portal checks cover the authored scene. Synthetic OpenXR is separate from physical headset comfort/performance validation.

## Entry and interaction

- Address: `link://local/nexus`
- Home: **Enter LINK**
- Walkable range: X −20..20m, Z −26..25m; fixed desktop eye height 1.65m
- Central portal: `/hello-world`, resolved relative to the current authority
- No server, NPC service, player account or Internet access is required for local entry

See [the visitor guide](nexus.md).
