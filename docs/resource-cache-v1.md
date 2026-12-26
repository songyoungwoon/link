# Experimental resource-cache-v1

This optional LINK resource-session extension revalidates assets before reusing a bounded process-local cache. It reduces repeated asset payloads when revisiting or refreshing worlds. It does not implement spatial cell streaming, reduce the first visit's asset set, or reduce GPU draw calls. World Standards 0.1 and the existing LINK 0.1 frame header, HELLO/WELCOME, GET/RESOURCE and GOODBYE remain unchanged.

## Conditional resource messages

All integers use network byte order. Request IDs follow the same sequential session contract as GET.

| Message | Type | Payload |
| --- | ---: | --- |
| GET_CACHED | 7 | `u32 maximumBytes`, `u8 revisionLength`, previous revision bytes, decoded relative UTF-8 resource path |
| CACHED_RESOURCE | 8 | `u8 status`, exactly 64 ASCII lowercase hexadecimal revision bytes, optional resource bytes |

`revisionLength` is 0 for a cold resource or 64 for a retained validator. A path is required after the revision, and existing path validation and confinement apply. The server rejects any other length or token alphabet. The request payload is 6–2,117 bytes, bounded before allocation.

Status 0 returns the complete fresh body, which must fit the caller's cap and the resource type limit. Status 1 means unchanged and contains no body; the response is exactly 65 bytes. The client accepts it only if it still owns the entry for the exact authority, world, normalized path and requested byte cap, and the revision matches the retained revision. Unknown status, invalid revision, oversized body, wrong ID, missing entry and truncated frames fail the load.

The reference server computes the revision with Python's established `hashlib.sha256` over the exact validated bytes read for that request. A same-size edit with a restored timestamp still changes the validator. This token is a cache validator, not server authentication; plaintext LINK/TCP remains plaintext. The server still reads and validates the resource on each request.

## Memory, cancellation and compatibility

The native library leaves the extension disabled until the host calls `configureRemoteResourceCache(true)`. PC and Quest hosts use a 32 MiB body budget, at most 128 entries, least recently used eviction and no disk persistence. Keys include the numeric IPv4 authority/port, world, normalized resource path and caller byte cap. Cache state contains only document/asset resource bodies; player sessions, tokens, NPC snapshots and voice data do not use this path.

Before receiving a replacement, the client evicts entries to reserve its complete response cap while retaining an old validator body. If the requested cap cannot fit both bodies inside the configured budget, it uses ordinary GET without caching. The cache body budget covers retained bodies plus the reserved incoming body. Protocol/string metadata is separately bounded by 128 entries and bounded paths; ordinary returned-resource copies and world snapshots retain their existing per-resource and per-world limits. The cache mutex uses cancellable timed waits; rendering does not hold this lock.

Cache hits still count their full decoded resource size toward the native loader's 64 MiB world budget, the server's 64 MiB decoded session budget and the 256-resource request limit. Reuse does not increase any world/scene/texture limit. A loaded world keeps its isolated resource snapshot; clearing the cache cannot delete that snapshot.

An older LINK server may reject type 7 with its validated BAD_REQUEST response `Expected GET with a byte limit and resource path.`. Only that exact unsupported-message response permits a fresh connection and ordinary GET. The failed socket is closed; the current session remembers the legacy path. Malformed replies, denial, missing files, incompatible versions and cancellation never trigger this fallback. There is no HTTP fallback.

`clearRemoteResourceCache()` releases entries and resets counters. `remoteResourceCacheStats()` reports retained bytes, reserved peak, entries, full bodies, revalidation hits, avoided body bytes and legacy fallbacks. The statistics accessor is for diagnostics, not the render loop.

## Validation and next work

`link_resource_cache_transport` uses a disposable real TCP server and a native client to check updates, namespace isolation, LRU/pending-body budgets, cancellation, legacy compatibility, malformed replies and unchanged decoded/request limits. Server tests cover the new framing and authoritative resource checks.

Continuous large worlds still need a separately negotiated spatial manifest, distance/visibility priorities, cancellation of obsolete cells, bounded CPU/GPU residency, LOD and server interest management. The cache is an initial transport optimization, not a completed large-world streaming profile.
