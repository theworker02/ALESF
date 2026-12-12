#pragma once
#include "civic_sentinel/simulation.hpp"
namespace civic_sentinel {
enum class AssetKind {
  Character,
  Vehicle,
  Animation,
  Audio,
  Dialogue,
  Equipment,
  Navigation
};
struct AssetDescriptor {
  EntityId key;
  AssetKind kind{AssetKind::Animation};
  std::string uri, compatibilityGroup;
  std::vector<std::string> tags;
};
struct AssetPackManifest {
  std::uint32_t version{1};
  std::string id, units{"meters"}, coordinateSystem{"right-handed-y-up"};
  std::vector<AssetDescriptor> assets;
};
class AssetRegistry {
  std::unordered_map<EntityId, AssetPackManifest> packs_;
  std::unordered_map<EntityId, AssetDescriptor> assets_;

public:
  bool load(AssetPackManifest);
  const AssetDescriptor *find(std::string_view) const;
  const AssetPackManifest *pack(std::string_view) const;
};
} // namespace civic_sentinel
