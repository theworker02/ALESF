#include "civic_sentinel/assets.hpp"
namespace civic_sentinel {
bool AssetRegistry::load(AssetPackManifest m) {
  if (m.id.empty() || m.version != 1 || m.units != "meters" ||
      m.coordinateSystem != "right-handed-y-up" || packs_.contains(m.id))
    return false;
  std::unordered_map<EntityId, AssetDescriptor> incoming;
  for (auto &a : m.assets) {
    if (a.key.empty() || a.uri.empty() || assets_.contains(a.key) ||
        incoming.contains(a.key))
      return false;
    incoming.emplace(a.key, a);
  }
  for (auto &[k, a] : incoming)
    assets_.emplace(k, std::move(a));
  packs_.emplace(m.id, std::move(m));
  return true;
}
const AssetDescriptor *AssetRegistry::find(std::string_view k) const {
  auto it = assets_.find(std::string(k));
  return it == assets_.end() ? nullptr : &it->second;
}
const AssetPackManifest *AssetRegistry::pack(std::string_view id) const {
  auto it = packs_.find(std::string(id));
  return it == packs_.end() ? nullptr : &it->second;
}
} // namespace civic_sentinel
