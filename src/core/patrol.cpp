#include "civic_sentinel/core/simulation.hpp"
#include <limits>
#include <map>
#include <queue>
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool valid(const EntityId &id) {
  return id.size() <= 512 && id.find_first_not_of(" \t\n\r") != id.npos &&
         id.find('\0') == id.npos;
}
bool preparing(const Officer &u, Tick t) {
  return u.patrol && !u.restricted() && u.state == UnitState::Preparing &&
         t >= u.patrol->updatedAt;
}
bool ready(const PatrolShift &p) {
  return !p.radio.empty() && !p.camera.empty() &&
         std::all_of(p.bulletins.begin(), p.bulletins.end(),
                     [](const auto &b) { return b.read || b.withdrawn; });
}
} // namespace

bool Simulation::validatePatrol(const SimulationSnapshot &x) const {
  std::unordered_set<EntityId> serials;
  for (const auto &[id, u] : o_) {
    const auto &env=u.conditions;
    if (!(env.visibility>=0 && env.visibility<=1 && env.daylight>=0 && env.daylight<=1 &&
          env.travelMultiplier>=1 && std::isfinite(env.travelMultiplier) &&
          u.stress>=0 && u.stress<=1) || u.stressAt>x.capturedAt) return false;
    if (u.response && u.response->replans > 8)
      return false;
    if (!u.unavailableFor.empty() &&
        (u.state != UnitState::OutOfService || !i_.contains(u.unavailableFor) ||
         u.response))
      return false;
    if (u.draft &&
        (!i_.contains(u.draft->incident) || !u.draft->generation ||
         u.draft->updated > x.capturedAt || u.draft->body.empty() ||
         u.draft->body.size() > 8192 || u.draft->state < DraftState::Editing ||
         u.draft->state > DraftState::Archived))
      return false;
    if ((u.state == UnitState::PedestrianStop) != u.pedestrian.has_value() ||
        (x.version < 23 && u.contactGeneration))
      return false;
    if (u.pedestrian) {
      const auto &hold = *u.pedestrian;
      if (!std::is_sorted(hold.candidates.begin(), hold.candidates.end()) ||
          (!hold.confirmed.empty() &&
           !std::binary_search(hold.candidates.begin(), hold.candidates.end(),
                               hold.confirmed)))
        return false;
      if (!u.contactGeneration || !valid(hold.person) || !valid(hold.grounds) ||
          hold.person == id || hold.startedAt >= hold.deadline ||
          hold.startedAt > x.capturedAt ||
          a_.at(u.agencyId).service != Service::Police || u.response ||
          u.restricted() || !u.pursuitIncident.empty() || attendingCourt(id))
        return false;
    }
    if (u.proposal) {
      const auto &p = *u.proposal;
      if (x.version < 23 || !a_.at(u.agencyId).policy.pursuitApprovalWindow ||
          !i_.contains(p.context.incidentId) || p.context.officerId != id ||
          p.proposedAt > x.capturedAt || p.reviewedAt > x.capturedAt ||
          p.decision < PursuitReview::Pending ||
          p.decision > PursuitReview::Denied)
        return false;
      if (p.decision == PursuitReview::Pending) {
        if (!p.reviewer.empty() || p.reviewedAt)
          return false;
      } else if (p.reviewedAt < p.proposedAt || !o_.contains(p.reviewer) ||
                 p.reviewer == id || o_.at(p.reviewer).agencyId != u.agencyId)
        return false;
    }
    if (x.version < 23 &&
        (u.patrol || u.legGeneration || !u.qualifications.empty() ||
         !u.deferredReports.empty()))
      return false;
    for (const auto &report : u.deferredReports) {
      if (!i_.contains(report.diversion) || report.driver.empty() ||
          report.releasedAt > x.capturedAt)
        return false;
      const auto &call = i_.at(report.diversion);
      if (report.resolution.empty() ? report.completedAt != 0
                                    : (!valid(report.resolution) ||
                                       call.state != IncidentState::Resolved ||
                                       report.completedAt < call.resolvedAt ||
                                       report.completedAt < report.releasedAt ||
                                       report.completedAt > x.capturedAt))
        return false;
    }
    if (!u.patrol) {
      if (u.state == UnitState::Preparing || u.state == UnitState::OnBreak)
        return false;
      continue;
    }
    const auto &p = *u.patrol;
    if (a_.at(u.agencyId).service != Service::Police ||
        p.updatedAt > x.capturedAt ||
        (u.state != UnitState::Preparing && !ready(p)) ||
        (u.state == UnitState::OnBreak) != bool(p.breakUntil) ||
        (p.breakUntil && p.breakUntil <= p.updatedAt) || !p.recallSeverity ||
        p.recallSeverity > 6 || p.radio.empty() != p.camera.empty() ||
        (!p.radio.empty() && (!valid(p.radio) || !valid(p.camera) ||
                              !serials.insert(p.radio).second ||
                              !serials.insert(p.camera).second)) ||
        (!p.destination.empty() &&
         (!u.legGeneration || !valid(p.destination) ||
          !std::isfinite(p.target.x) || !std::isfinite(p.target.y))) ||
        (p.vehicle.empty() && (p.roadworthy || p.lightsWorking)) ||
        (u.hasVehicle && u.state != UnitState::Preparing && !p.roadworthy))
      return false;
    if (!p.vehicle.empty()) {
      auto v = vehicle_.find(p.vehicle);
      if (v == vehicle_.end() || v->second.assignedActorId != id ||
          v->second.agencyId != u.agencyId)
        return false;
    }
    std::unordered_set<EntityId> ids;
    for (const auto &b : p.bulletins)
      if (!valid(b.id) || !b.revision || !ids.insert(b.id).second ||
          (b.withdrawn ? b.read || !b.text.empty() : !valid(b.text)))
        return false;
  }
  for (const auto &[_, call] : i_) {
    if (call.follow && call.follow->lostAt &&
        (x.version < 23 || *call.follow->lostAt > x.capturedAt ||
         *call.follow->lostAt < call.follow->updatedAt ||
         call.follow->phase != FollowPhase::Following))
      return false;
    if (x.version < 23 &&
        (call.requiresLights || call.revision || call.revisedAt ||
         !call.specialist.empty() || !call.reliefFor.empty() ||
         !call.acceptedLead.empty() || !call.safety.fallbackRecipient.empty()))
      return false;
    if (!call.acceptedLead.empty()) {
      auto it = o_.find(call.acceptedLead);
      if (it == o_.end() ||
          a_.at(it->second.agencyId).service != Service::Police ||
          (call.state != IncidentState::Resolved &&
           (!it->second.response ||
            it->second.response->incidentId != call.id ||
            it->second.response->phase != ResponsePhase::OnScene)))
        return false;
    }
    if ((call.requiresLights && !call.requiresPolice) ||
        (!call.revision && call.revisedAt) ||
        (call.revision &&
         (call.revisedAt > x.capturedAt || call.revisedAt < call.reportedAt)) ||
        (!call.specialist.empty() &&
         (!call.requiresPolice || !valid(call.specialist))))
      return false;
    if (call.reliefFor.empty()) {
      if (call.reliefAt || !call.reliefBrief.empty() ||
          !call.reliefAgency.empty())
        return false;
    } else {
      auto unit = o_.find(call.reliefFor);
      if (!a_.contains(call.reliefAgency) ||
          a_.at(call.reliefAgency).service != Service::Police ||
          !valid(call.reliefBrief) || call.reliefAt > x.capturedAt ||
          unit == o_.end() || !unit->second.response ||
          unit->second.response->incidentId != call.id ||
          unit->second.response->phase != ResponsePhase::OnScene)
        return false;
    }
  }
  return true;
}

bool Simulation::prepareShift(const EntityId &id, Tick now) {
  if (!o_.contains(id))
    return false;
  auto &u = o_.at(id);
  if (u.patrol || u.restricted() || !canStandDown(u, now) ||
      attendingCourt(id) || !u.recordingId.empty() ||
      a_.at(u.agencyId).service != Service::Police)
    return false;
  u.state = UnitState::Preparing;
  u.activity = DutyActivity::Patrol;
  u.resumePatrolAt = 0;
  u.patrol.emplace().updatedAt = now;
  return true;
}

bool Simulation::brief(const EntityId &id, DutyBulletin b, Tick now) {
  if (!o_.contains(id) || !preparing(o_.at(id), now) || !valid(b.id) ||
      !b.revision || b.read || (b.withdrawn ? !b.text.empty() : !valid(b.text)))
    return false;
  auto &p = *o_.at(id).patrol;
  auto it = std::find_if(p.bulletins.begin(), p.bulletins.end(),
                         [&](const auto &old) { return b.id == old.id; });
  if (it == p.bulletins.end())
    p.bulletins.push_back(b);
  else {
    if (it->revision >= b.revision)
      return false;
    *it = b;
  }
  p.updatedAt = now;
  emit({SimulationEventKind::BriefingUpdated, now, id, b.id,
        b.withdrawn ? "withdrawn" : "assigned"});
  return true;
}

bool Simulation::acknowledgeBrief(const EntityId &id, const EntityId &key,
                                  unsigned revision, Tick now) {
  if (!o_.contains(id) || !preparing(o_.at(id), now))
    return false;
  auto &p = *o_.at(id).patrol;
  for (auto &b : p.bulletins)
    if (b.id == key && b.revision == revision && !b.read && !b.withdrawn) {
      b.read = true;
      p.updatedAt = now;
      emit(
          {SimulationEventKind::BriefingUpdated, now, id, key, "acknowledged"});
      return true;
    }
  return false;
}

bool Simulation::checkOutKit(const EntityId &id, EntityId radio,
                             EntityId camera, Tick now) {
  if (!o_.contains(id) || !preparing(o_.at(id), now) || !valid(radio) ||
      !valid(camera) || radio == camera)
    return false;
  for (const auto &[other, u] : o_)
    if (other != id && u.patrol &&
        (u.patrol->radio == radio || u.patrol->camera == radio ||
         u.patrol->radio == camera || u.patrol->camera == camera))
      return false;
  auto &p = *o_.at(id).patrol;
  p.radio = std::move(radio);
  p.camera = std::move(camera);
  p.updatedAt = now;
  return true;
}

bool Simulation::inspectCruiser(const EntityId &id, const EntityId &car,
                                bool roadworthy, bool lights, Tick now) {
  if (!o_.contains(id) || !preparing(o_.at(id), now) || !vehicle_.contains(car))
    return false;
  auto &v = vehicle_.at(car);
  if (v.assignedActorId != id || v.agencyId != o_.at(id).agencyId ||
      (roadworthy && v.immobilized) ||
      (lights && (!v.emergencyCompatible || v.equipmentCondition < .2)))
    return false;
  auto &p = *o_.at(id).patrol;
  p.vehicle = car;
  p.roadworthy = roadworthy;
  p.lightsWorking = lights;
  if (!lights)
    v.lightsEnabled = false;
  p.updatedAt = now;
  return true;
}

bool Simulation::hasWorkingLights(const Officer &u) const {
  if (!u.hasVehicle)
    return false;
  if (u.patrol && (!u.patrol->roadworthy || !u.patrol->lightsWorking))
    return false;
  return std::any_of(vehicle_.begin(), vehicle_.end(), [&](const auto &entry) {
    const auto &v = entry.second;
    return (!u.patrol || v.id == u.patrol->vehicle) &&
           v.agencyId == u.agencyId && v.assignedActorId == u.id &&
           !v.immobilized && v.emergencyCompatible &&
           v.equipmentCondition >= .2;
  });
}

bool Simulation::startBeat(const EntityId &id, bool driving, Tick now) {
  if (!o_.contains(id) || !preparing(o_.at(id), now))
    return false;
  auto &u = o_.at(id);
  auto &p = *u.patrol;
  if (!ready(p) || !u.distressId.empty() ||
      (driving && (!p.roadworthy || vehicle_.at(p.vehicle).immobilized)))
    return false;
  u.hasVehicle = driving;
  u.state = UnitState::Available;
  p.updatedAt = now;
  emit({SimulationEventKind::PatrolReady, now, id, p.vehicle,
        driving ? "vehicle" : "foot"});
  return true;
}

bool Simulation::finishShift(const EntityId &id, Tick now) {
  if (!o_.contains(id))
    return false;
  auto &u = o_.at(id);
  if (!u.patrol || !u.patrol->missingKit.empty() || u.patrol->updatedAt > now ||
      attendingCourt(id) || !u.recordingId.empty() || !u.distressId.empty() ||
      u.response || (u.state != UnitState::Preparing && !canStandDown(u, now)))
    return false;
  u.patrol.reset();
  u.proposal.reset();
  u.state = UnitState::OffDuty;
  emit({SimulationEventKind::DutyChanged, now, id, {}, "equipment returned"});
  return true;
}

bool Simulation::authorizeBreak(const EntityId &id, const EntityId &cover,
                                Tick now, Tick duration,
                                unsigned recallSeverity) {
  if (!o_.contains(id) || !o_.contains(cover) || id == cover || !duration ||
      duration > std::numeric_limits<Tick>::max() - now || !recallSeverity ||
      recallSeverity > 6)
    return false;
  auto &u = o_.at(id);
  const auto &peer = o_.at(cover);
  if (!u.patrol || u.patrol->updatedAt > now || peer.agencyId != u.agencyId ||
      u.state != UnitState::Available || peer.state != UnitState::Available ||
      !canStandDown(u, now) || !canStandDown(peer, now) || attendingCourt(id) ||
      attendingCourt(cover) || u.activity != DutyActivity::Patrol ||
      peer.activity != DutyActivity::Patrol)
    return false;
  pauseBeat(u);
  u.state = UnitState::OnBreak;
  u.patrol->breakUntil = now + duration;
  u.patrol->restSince = now;
  u.patrol->updatedAt = now;
  u.patrol->recallSeverity = recallSeverity;
  emit({SimulationEventKind::BreakStarted, now, id, cover, "approved"});
  return true;
}

void Simulation::resumeBreak(Officer &u, Tick now) {
  auto &p = *u.patrol;
  const bool recalled = now < p.breakUntil;
  const Tick elapsed = std::min(now, p.breakUntil) - p.restSince;
  p.restOwed -= std::min(elapsed, p.restOwed);
  u.state = UnitState::Available;
  p.breakUntil = 0;
  p.updatedAt = now;
  emit({SimulationEventKind::BreakEnded,
        now,
        u.id,
        {},
        recalled ? "recalled" : "rested"});
}

void Simulation::pauseBeat(Officer &u) {
  if (u.patrol)
    u.patrol->destination.clear();
}

std::optional<BeatPoint>
Simulation::nextPoint(Position origin, const std::vector<BeatPoint> &points,
                      const std::vector<BeatLink> &links, const EntityId &goal,
                      bool driving, bool accessible) const {
  std::map<EntityId, Position> nodes;
  for (const auto &point : points)
    if (!valid(point.id) || !std::isfinite(point.position.x) ||
        !std::isfinite(point.position.y) ||
        !nodes.emplace(point.id, point.position).second)
      return {};
  if (!nodes.contains(goal))
    return {};
  EntityId start;
  double nearest = std::numeric_limits<double>::infinity();
  for (const auto &[key, position] : nodes) {
    const auto d = distance(position, origin);
    if (d < nearest) {
      nearest = d;
      start = key;
    }
  }
  if (nearest > 2 || start == goal)
    return {};
  using Cost = std::pair<double, EntityId>;
  std::map<EntityId, std::vector<Cost>> graph;
  for (const auto &edge : links) {
    if (!nodes.contains(edge.from) || !nodes.contains(edge.to) ||
        !std::isfinite(edge.cost) || edge.cost <= 0)
      return {};
    if (pathRestricted(edge.to))
      continue;
    if (driving ? edge.drivable
                : edge.walkable && (!accessible || edge.accessible))
      graph[edge.from].emplace_back(edge.cost, edge.to);
  }
  std::priority_queue<Cost, std::vector<Cost>, std::greater<Cost>> queue;
  std::map<EntityId, double> cost;
  std::map<EntityId, EntityId> parent;
  cost[start] = 0;
  queue.emplace(0, start);
  while (!queue.empty()) {
    auto [base, node] = queue.top();
    queue.pop();
    if (node == goal)
      break;
    if (base > cost[node])
      continue;
    for (const auto &[weight, next] : graph[node]) {
      const auto sum = base + weight;
      if (!std::isfinite(sum) || (cost.contains(next) && sum >= cost[next]))
        continue;
      cost[next] = sum;
      parent[next] = node;
      queue.emplace(sum, next);
    }
  }
  if (!parent.contains(goal))
    return {};
  EntityId next = goal;
  while (parent.at(next) != start)
    next = parent.at(next);
  return BeatPoint{next, nodes.at(next)};
}

// Directed links come from the host's current road or accessibility data.
// Return only the next leg so a route change can revoke an outstanding move.
std::optional<PatrolLeg>
Simulation::routeBeat(const EntityId &id, const std::vector<BeatPoint> &points,
                      const std::vector<BeatLink> &links, const EntityId &goal,
                      bool accessible, Tick now) {
  if (!o_.contains(id))
    return {};
  auto &u = o_.at(id);
  if (!u.patrol || u.patrol->restOwed || now < u.patrol->updatedAt ||
      u.state != UnitState::Available || !canStandDown(u, now) ||
      attendingCourt(id) || u.activity != DutyActivity::Patrol)
    return {};
  auto &p = *u.patrol;
  pauseBeat(u);
  p.updatedAt = now;
  if (u.hasVehicle && vehicle_.at(p.vehicle).immobilized)
    return {};
  auto leg =
      nextPoint(u.position, points, links, goal, u.hasVehicle, accessible);
  if (!leg)
    return {};
  auto next = leg->id;
  p.destination = next;
  p.target = leg->position;
  ++u.legGeneration;
  emit({SimulationEventKind::BeatRouted, now, id, next, goal});
  return PatrolLeg{{next, p.target}, u.legGeneration, u.hasVehicle};
}

bool Simulation::reachCheckpoint(const EntityId &id, std::uint64_t token,
                                 Position position, Tick now) {
  if (!o_.contains(id))
    return false;
  auto &u = o_.at(id);
  if (!u.patrol || !token || token != u.legGeneration ||
      u.state != UnitState::Available || !canStandDown(u, now) ||
      attendingCourt(id) || u.activity != DutyActivity::Patrol)
    return false;
  auto &p = *u.patrol;
  if (p.destination.empty() || now < p.updatedAt ||
      !(distance(position, p.target) <= 2))
    return false;
  u.position = position;
  p.lastCheckpoint = p.destination;
  pauseBeat(u);
  p.updatedAt = now;
  emit({SimulationEventKind::CheckpointReached, now, id, p.lastCheckpoint,
        "arrival confirmed"});
  return true;
}

std::optional<DetectionResult>
Simulation::observeActivity(const EntityId &id, const EntityId &subject,
                            ObservedActivity act, double visibility, Tick now) {
  if (!o_.contains(id) || !valid(subject) || subject == id ||
      !(visibility > 0 && visibility <= 1) || act < ObservedActivity::Passing ||
      act > ObservedActivity::Aggression)
    return {};
  const auto &u = o_.at(id);
  if (u.state != UnitState::Available || u.restricted() || attendingCourt(id) ||
      a_.at(u.agencyId).service != Service::Police ||
      (u.patrol && now < u.patrol->updatedAt))
    return {};
  static constexpr const char *labels[]{"passing", "seeking help",
                                        "obstruction", "aggression"};
  visibility*=u.conditions.visibility*u.conditions.daylight;
  if(visibility<=0)return {};
  auto result = assessDetection(
      u, {visibility, 0, 0, 0, false, act == ObservedActivity::Aggression});
  // An observation alone cannot authorize detention or force.
  if (act == ObservedActivity::Passing)
    result = {};
  else {
    result.level = std::min(result.level, SuspicionLevel::Investigating);
    result.cue = AnimationCue::Observe;
  }
  const auto summary = std::string(labels[static_cast<unsigned>(act)]) +
                       " visibility=" + std::to_string(visibility);
  if (!recordEncounter({id, subject, now, summary}))
    return {};
  return result;
}
} // namespace civic_sentinel
