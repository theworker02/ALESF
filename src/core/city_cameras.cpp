#include "civic_sentinel/core/simulation.hpp"
#include <limits>
#include <unordered_set>
namespace civic_sentinel {
namespace {
constexpr double minimumRead = .75;
constexpr Tick puzzleTime = 12, guestTime = 30, outage = 8, cooldown = 15;
bool key(const EntityId &id) {
  return id.size() <= 128 &&
         id.find_first_not_of(" \t\r\n") != std::string::npos;
}
bool validSite(const CameraSite &s) {
  return key(s.id) && std::isfinite(s.position.x) &&
         std::isfinite(s.position.y) && std::isfinite(s.radius) &&
         s.radius > 0 && s.retention && s.capacity && s.capacity <= 4096;
}
bool duty(const Officer &u, const CameraSite &s) {
  return u.agencyId == s.agencyId && !u.restricted() &&
         u.state != UnitState::OffDuty && u.state != UnitState::OutOfService &&
         u.distressId.empty();
}
bool current(const CameraState &s, Tick now) {
  return now >= s.updatedAt && now >= s.offlineUntil;
}
bool retained(const CameraSite &s, const CameraSighting &hit, Tick now) {
  return hit.at <= now && now - hit.at < s.retention;
}
bool allowedTime(Tick now, Tick length) {
  return now <= std::numeric_limits<Tick>::max() - length;
}
void prune(CameraState &s, Tick now) {
  std::erase_if(s.sightings,
                [&](const auto &h) { return !retained(s.site, h, now); });
  if (s.puzzle.expiresAt <= now)
    s.puzzle = {};
  if (s.accessUntil <= now) {
    s.guest.clear();
    s.accessUntil = 0;
  }
}
} // namespace
void Simulation::expireCameras(Tick now) {
  if (now <= cameras_.clock)
    return;
  cameras_.clock = now;
  for (auto &[_, s] : cameras_.sites) {
    if (now < s.updatedAt)
      continue;
    if (!s.sightings.empty() && !retained(s.site, s.sightings.front(), now))
      prune(s, now);
    else if ((s.puzzle.expiresAt && s.puzzle.expiresAt <= now) ||
             (s.accessUntil && s.accessUntil <= now))
      prune(s, now);
  }
  std::erase_if(cameras_.watches,
                [&](const auto &w) { return w.expiresAt <= now; });
}
bool Simulation::addCamera(CameraSite site) {
  if (!validSite(site) || !a_.contains(site.agencyId) ||
      a_.at(site.agencyId).service != Service::Police)
    return false;
  CameraState state;
  state.site = site;
  return cameras_.sites.emplace(site.id, std::move(state)).second;
}
bool Simulation::watchPlate(PlateWatch w) {
  auto it = v_.find(w.investigationId);
  if (!key(w.plate) || (w.stolen && !w.stolen->valid()) ||
      it == v_.end() || it->second.agencyId != w.agencyId ||
      it->second.state == IncidentState::Resolved ||
      w.issuedAt < cameras_.clock || w.expiresAt <= w.issuedAt)
    return false;
  for (const auto &old : cameras_.watches)
    if (old.agencyId == w.agencyId && old.plate == w.plate &&
        w.issuedAt < old.expiresAt && old.issuedAt < w.expiresAt)
      return false;
  cameras_.watches.push_back(std::move(w));
  return true;
}
bool Simulation::captureVehicle(const EntityId &site, EntityId clip,
                                const VehicleObservation &obs, EntityId plate,
                                double confidence, Tick now) {
  auto it = cameras_.sites.find(site);
  if (it == cameras_.sites.end() || !key(clip) || now < cameras_.clock ||
      !std::isfinite(confidence) || confidence < 0 || confidence > 1)
    return false;
  auto &s = it->second;
  if (!current(s, now) ||
      !(distance(s.site.position, obs.position) <= s.site.radius) ||
      !allowedTime(now, s.site.retention))
    return false;
  prune(s, now);
  for (const auto &h : s.sightings)
    if (h.clipId == clip)
      return false;
  CameraSighting h;
  const PlateWatch *theft = nullptr;
  h.clipId = std::move(clip);
  h.at = now;
  // Only observed information is retained. Driver identity and the host
  // vehicle's true flag never enter a camera observation.
  if (s.site.readsPlates && checkPlate(obs).plateRead &&
      confidence >= minimumRead && key(plate)) {
    h.plate = std::move(plate);
    h.confidence = confidence;
    for (const auto &w : cameras_.watches)
      if (w.agencyId == s.site.agencyId && w.plate == h.plate &&
          w.issuedAt <= now && now < w.expiresAt &&
          v_.at(w.investigationId).state != IncidentState::Resolved) {
        h.investigationId = w.investigationId;
        if (w.stolen)
          theft = &w;
        break;
      }
  }
  if (s.sightings.size() == s.site.capacity)
    s.sightings.erase(s.sightings.begin());
  s.sightings.push_back(h);
  s.updatedAt = now;
  if (!h.investigationId.empty())
    emit({SimulationEventKind::PlateMatchPending, now, site, h.clipId,
          h.investigationId});
  if (theft)
    alertPatrol(s.site, h, *theft);
  return true;
}
bool Simulation::verifyPlate(const EntityId &site, const EntityId &clip,
                             const EntityId &actor, const EntityId &visual,
                             Tick now) {
  auto it = cameras_.sites.find(site);
  if (it == cameras_.sites.end() || !o_.contains(actor) || now < cameras_.clock)
    return false;
  auto &s = it->second;
  if (!current(s, now) || !duty(o_.at(actor), s.site))
    return false;
  prune(s, now);
  for (auto &h : s.sightings) {
    if (h.clipId != clip || !retained(s.site, h, now) || h.plate != visual ||
        !h.verifiedBy.empty() || h.investigationId.empty() ||
        v_.at(h.investigationId).state == IncidentState::Resolved)
      continue;
    for (const auto &w : cameras_.watches) {
      if (w.stolen || w.plate != visual || w.investigationId != h.investigationId ||
          w.issuedAt > h.at || now >= w.expiresAt)
        continue;
      confirmSighting(s,h,w,actor,now);
      return true;
    }
  }
  return false;
}
std::optional<std::vector<CameraSighting>>
Simulation::cameraFeed(const EntityId &site, const EntityId &actor,
                       Tick now) const {
  auto it = cameras_.sites.find(site);
  if (it == cameras_.sites.end() || actor.empty() || now < cameras_.clock)
    return std::nullopt;
  const auto &s = it->second;
  if (!current(s, now))
    return std::nullopt;
  bool officer = o_.contains(actor) && duty(o_.at(actor), s.site);
  if (!officer && (actor != s.guest || now >= s.accessUntil))
    return std::nullopt;
  std::vector<CameraSighting> feed;
  for (auto h : s.sightings)
    if (retained(s.site, h, now)) {
      if (!officer) {
        h.investigationId.clear();
        h.verifiedBy.clear();
        h.verifiedAt = 0;
      }
      feed.push_back(std::move(h));
    }
  return feed;
}
std::optional<CameraPuzzle> Simulation::beginCameraPuzzle(const EntityId &site,
                                                          const EntityId &actor,
                                                          Tick now) {
  auto it = cameras_.sites.find(site);
  if (it == cameras_.sites.end() || !key(actor) || now < cameras_.clock ||
      !allowedTime(now, puzzleTime))
    return std::nullopt;
  auto &s = it->second;
  if (!current(s, now) || now < s.retryAt || now < s.accessUntil ||
      now < s.puzzle.expiresAt)
    return std::nullopt;
  prune(s, now);
  s.updatedAt = now;
  s.puzzle = {actor, {}, now + puzzleTime};
  // Four fictional glyphs for a host-rendered memory game.
  std::uint64_t seed = now;
  for (unsigned char ch : site)
    seed = seed * 31 + ch;
  for (int i = 0; i < 5; ++i) {
    seed = seed * 6364136223846793005ULL + 1;
    s.puzzle.symbols.push_back(static_cast<unsigned>(seed >> 62));
  }
  return s.puzzle;
}
bool Simulation::solveCameraPuzzle(const EntityId &site, const EntityId &actor,
                                   const std::vector<unsigned> &symbols,
                                   Tick now) {
  auto it = cameras_.sites.find(site);
  if (it == cameras_.sites.end() || actor.empty() || now < cameras_.clock ||
      !allowedTime(now, guestTime))
    return false;
  auto &s = it->second;
  if (!current(s, now) || s.puzzle.actor != actor || now >= s.puzzle.expiresAt)
    return false;
  const bool solved = s.puzzle.symbols == symbols;
  s.puzzle = {};
  s.updatedAt = now;
  if (!solved) {
    s.retryAt = now + cooldown;
    emit({SimulationEventKind::CameraTamperAlert, now, site, s.site.agencyId,
          "Unknown interference"});
    return false;
  }
  s.guest = actor;
  s.accessUntil = now + guestTime;
  emit({SimulationEventKind::CameraAccessGranted, now, site, actor,
        "Temporary feed"});
  return true;
}
bool Simulation::interruptCamera(const EntityId &site, const EntityId &actor,
                                 Tick now) {
  auto it = cameras_.sites.find(site);
  if (it == cameras_.sites.end() || actor.empty() || now < cameras_.clock ||
      !allowedTime(now, outage))
    return false;
  auto &s = it->second;
  if (!current(s, now) || s.guest != actor || now >= s.accessUntil)
    return false;
  s.guest.clear();
  s.accessUntil = 0;
  s.offlineUntil = now + outage;
  s.updatedAt = now;
  emit({SimulationEventKind::CameraOffline, now, site, s.site.agencyId,
        "Temporary outage"});
  return true;
}
bool Simulation::validateCameras() const {
  for (const auto &w : cameras_.watches)
    if (!key(w.plate) || (w.stolen && !w.stolen->valid()) ||
        !v_.contains(w.investigationId) ||
        v_.at(w.investigationId).agencyId != w.agencyId ||
        w.expiresAt <= w.issuedAt || w.expiresAt <= cameras_.clock)
      return false;
  for (const auto &[id, s] : cameras_.sites) {
    const auto &site = s.site;
    if (!validSite(site) || id != site.id || !a_.contains(site.agencyId) ||
        a_.at(site.agencyId).service != Service::Police ||
        s.sightings.size() > site.capacity ||
        s.guest.empty() != (s.accessUntil == 0) ||
        (!s.guest.empty() && (!key(s.guest) || s.accessUntil <= s.updatedAt ||
                              s.accessUntil - s.updatedAt > guestTime)) ||
        (s.puzzle.actor.empty()
             ? !s.puzzle.symbols.empty() || s.puzzle.expiresAt
             : !key(s.puzzle.actor) || s.puzzle.symbols.size() != 5 ||
                   s.puzzle.expiresAt <= s.updatedAt ||
                   s.puzzle.expiresAt - s.updatedAt > puzzleTime ||
                   !s.guest.empty() ||
                   std::any_of(s.puzzle.symbols.begin(), s.puzzle.symbols.end(),
                               [](unsigned n) { return n > 3; })))
      return false;
    std::unordered_set<EntityId> clips;
    Tick previous = 0;
    for (const auto &h : s.sightings) {
      if (!key(h.clipId) || !clips.insert(h.clipId).second || h.at < previous ||
          h.at > s.updatedAt || !allowedTime(h.at, site.retention) ||
          !std::isfinite(h.confidence) ||
          (h.plate.empty()
               ? h.confidence != 0 || !h.investigationId.empty()
               : !site.readsPlates || !key(h.plate) ||
                     h.confidence < minimumRead || h.confidence > 1) ||
          (!h.investigationId.empty() &&
           (!v_.contains(h.investigationId) ||
            v_.at(h.investigationId).agencyId != site.agencyId)) ||
          (h.verifiedBy.empty()
               ? h.verifiedAt != 0
               : h.investigationId.empty() || !o_.contains(h.verifiedBy) ||
                     o_.at(h.verifiedBy).agencyId != site.agencyId ||
                     h.verifiedAt < h.at || h.verifiedAt > s.updatedAt))
        return false;
      previous = h.at;
    }
  }
  return true;
}
} // namespace civic_sentinel
