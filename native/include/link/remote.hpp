#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stop_token>
#include <string>

namespace linkworld {
// LINK TCP v0.1: numeric IPv4, a framed persistent stream; no HTTP or TLS.
struct RemoteLink {
  std::string host,world;
  std::uint16_t port=8000;
  std::string authority() const;
};
RemoteLink parseRemoteLink(const std::string& address);
// Optional process-local resource-cache-v1. Defaults off for library consumers.
// The body budget includes retained entries and one reserved conditional reply;
// ordinary returned-resource/snapshot allocations keep their existing limits.
struct RemoteResourceCacheStats {
  std::size_t bytes=0,maxBytes=0,entries=0,peakOwnedBytes=0;
  std::uint64_t hits=0,misses=0,networkBodyBytes=0,avoidedBodyBytes=0,legacyFallbacks=0;
};
void configureRemoteResourceCache(bool enabled,std::size_t maxBytes=32*1024*1024);
void clearRemoteResourceCache();
RemoteResourceCacheStats remoteResourceCacheStats();
// One sequential connection per world load. Connects lazily after validating the
// first resource, observes cancellation, and closes immediately on any failure.
// Not thread safe: a loader owns its session exclusively.
class RemoteSession {
public:
  explicit RemoteSession(RemoteLink);
  ~RemoteSession();
  RemoteSession(const RemoteSession&)=delete;
  RemoteSession& operator=(const RemoteSession&)=delete;
  std::string fetch(const std::string& decodedRelative,std::size_t maxBytes,std::stop_token stop={});
  void close() noexcept;
private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
// Convenience for a single resource. Exact bytes, including embedded NULs.
// The resource is already percent-decoded once by the document loader.
std::string fetchRemoteResource(const RemoteLink&,const std::string& decodedRelative,
                               std::size_t maxBytes,std::stop_token stop={});
} // namespace linkworld