# Large-world foundation (experimental)

This increment improves pointer interaction, repeated asset transfer and static model drawing while retaining LINK wire 0.1 and the current world document format. It does not implement continuous world streaming.

## Implemented behavior

- Pointer UI bindings use the existing `config:{inputRole:"ui"}` metadata. Windows cursor clicks and VR pointer interactions consume their own input before combat. See [input-v1](input-v1.md).
- PC and Quest enable a process-local, bounded resource cache. A conditional LINK request validates the exact server resource revision; unchanged resources reuse retained bytes. Library consumers keep the legacy path unless explicitly enabled. The default retained/pending body budget is 32 MiB and the entry count is bounded. Cached documents still count toward each loaded world's existing 64 MiB resource budget.
- Existing HELLO/WELCOME and GET/RESOURCE messages remain valid. A recognized older server's unsupported conditional-request response permits a fresh legacy resource session. Invalid responses, cancellation and resource-limit failures do not silently fall back.
- Static GLB model bounds are tested against each view's frustum before color-pass drawing. PC OpenXR and Quest use each eye's projection. Animated or skinned models retain conservative drawing; PC shadow preparation retains its possible casters.

The sibling LINK Game project provides `/lava-field` and `/frost-reach`, each with a 600-by-600-metre authored environment split into nine static 200-metre model cells. Portals preserve the connected server address. These are exploration scenes; the authoritative RPG continues in `/link-game`.

## What these changes improve

A retained asset can avoid retransmitting its body on a later visit. Frustum rejection avoids color draw submissions for static cells outside the current view. Neither mechanism removes the need to decode and upload the first world's assets. Cache residency and scene residency have separate budgets; culling alone does not release CPU or GPU assets.

`remoteResourceCacheStats()` reports retained bytes, entries, hits, misses, transferred body bytes, avoided body bytes and fallback counts. Renderer diagnostics report color draw calls and rejected static model bounds. These measurements establish regression evidence; they do not certify a particular Quest frame rate or large multiplayer capacity.

## Next contract: continuously streamed worlds

The next extension should describe cells by stable ID, bounds, revision, dependencies and optional LOD resources, with a small entry cell that can activate before the rest of the world is ready. The browser needs a cancellable, prioritized loader and bounded CPU/GPU residency, with a coarse fallback and consistent cell replacement. The server should select relevant multiplayer entities by area of interest independently of visual LOD; authority over movement, damage and rewards remains on the server.

Implementation order:

1. Capture first-entry latency, resource bytes, frame time and memory while moving between cells.
2. Add versioned cell manifests and explicit fallback behavior; retain ordinary worlds and old clients.
3. Load nearby cells and low-detail distant cells, cancel obsolete work and evict unused CPU/GPU data.
4. Extend authoritative world sessions and area-of-interest subscriptions for multiplayer biomes.
5. Measure stereo rendering and long-running residency on a physical Quest before expanding capacity.

Increasing node or byte caps is not a replacement for these mechanisms. HTTP could also carry such resource policies; the useful LINK extension is its explicit world/resource contract and coordinated browser implementation.
