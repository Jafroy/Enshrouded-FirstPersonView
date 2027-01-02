#pragma once
#include "kiln_runtime.hpp"
#include <cstdint>
#include <filesystem>

namespace fpv::kiln {
enum class MapStatus { pending, ready, rejected };
struct MapResult { MapStatus status; bool equipment; const char* reason; unsigned systems=0; const Runtime* runtime=nullptr; bool ownPivot=false; bool hookSlot=false; const MapPackage* mapRelay=nullptr; bool radiancePose=false,ownIterator=false,altar=false,ownAltarPivot=false; };
bool singleRadianceGeneration(const std::filesystem::path&,const std::filesystem::path& expected) noexcept;
MapResult inspectMap(const std::filesystem::path& file) noexcept;

// Polled by the loader's Activate callback. No sleep, helper thread or profile write.
class ReadyGate {
public:
 enum class Step { poll, skip, timeout };
 static constexpr std::uint64_t interval=500, limit=60000;
 Step step(std::uint64_t now) noexcept {
  if(!started){ started=true; first=last=now; return Step::poll; }
  if(now-first>=limit)return Step::timeout;
  if(now-last<interval)return Step::skip;
  last=now;return Step::poll;
 }
 void reset() noexcept { started=false; first=last=0; }
 bool waiting() const noexcept { return started; }
private:
 bool started=false; std::uint64_t first=0,last=0;
};
}
