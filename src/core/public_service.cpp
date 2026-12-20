#include "civic_sentinel/core/simulation.hpp"
#include <set>
namespace civic_sentinel {
namespace {
bool valid(const EntityId &s) {
  return s.size() <= 512 && s.find_first_not_of(" \r\n\t") != s.npos &&
         s.find('\0') == s.npos;
}
bool finite(Position p) { return std::isfinite(p.x) && std::isfinite(p.y); }
bool freePatrol(const Officer &u, Tick t) {
  return u.patrol && u.patrol->updatedAt <= t && !u.patrol->restOwed &&
         u.state == UnitState::Available && !u.restricted() &&
         u.distressId.empty() && u.pursuitIncident.empty();
}
} // namespace
bool Simulation::swapLegs(const EntityId &first, const EntityId &second,
                          const std::vector<BeatLink> &links, Tick now) {
  if (!o_.contains(first) || !o_.contains(second) || first == second)
    return false;
  auto &a = o_.at(first), &b = o_.at(second);
  if (!freePatrol(a, now) || !freePatrol(b, now) || a.agencyId != b.agencyId ||
      a.patrol->destination == b.patrol->destination)
    return false;
  auto linked = [&](const Officer &u, const Officer &other) {
    const auto &to = other.patrol->destination;
    return !to.empty() && !pathRestricted(to) &&
           std::any_of(links.begin(), links.end(), [&](const auto &e) {
             return e.from == u.patrol->lastCheckpoint && e.to == to &&
                    e.cost > 0 && std::isfinite(e.cost) &&
                    (u.hasVehicle ? e.drivable : e.walkable && e.accessible);
           });
  };
  if (!linked(a, b) || !linked(b, a))
    return false;
  std::swap(a.patrol->destination, b.patrol->destination);
  std::swap(a.patrol->target, b.patrol->target);
  for (auto *u : {&a, &b}) {
    u->patrol->updatedAt = now;
    ++u->legGeneration;
    emit({SimulationEventKind::BeatRouted, now, u->id, u->patrol->destination,
          "coverage swap"});
  }
  return true;
}
bool Simulation::publicMeeting(const EntityId &actor, const EntityId &point,
                               Tick now, EntityId id, EntityId concern) {
  if (!o_.contains(actor) || !valid(point) || !freePatrol(o_.at(actor), now))
    return false;
  auto &u = o_.at(actor);
  if (u.patrol->lastCheckpoint != point || !u.patrol->destination.empty())
    return false;
  if (!concern.empty()) {
    if (!valid(concern) || !valid(id) ||
        !reportIncident({id, IncidentKind::Disturbance, u.position, 1, now}))
      return false;
    i_.at(id).anonymousConcern = std::move(concern);
  } else if (!id.empty())
    return false;
  u.patrol->updatedAt = now;
  emit({SimulationEventKind::MeetingHeld, now, actor, point, id});
  return true;
}
bool Simulation::reconcileKit(const EntityId &id,
                              const std::vector<EntityId> &returned, Tick now) {
  if (!o_.contains(id) || !o_.at(id).patrol ||
      o_.at(id).patrol->updatedAt > now ||
      o_.at(id).state != UnitState::Available)
    return false;
  auto &p = *o_.at(id).patrol;
  std::set<EntityId> missing{p.radio, p.camera};
  if (!p.vehicle.empty())
    missing.insert(p.vehicle);
  for (auto &item : returned)
    if (!missing.erase(item))
      return false;
  p.missingKit.assign(missing.begin(), missing.end());
  p.updatedAt = now;
  for (auto &item : missing)
    emit({SimulationEventKind::KitDiscrepancy, now, id, item, "not returned"});
  return true;
}
bool Simulation::requestRest(const EntityId &id, Tick workload, Tick budget,
                             Tick duration, Tick now) {
  if (!duration || !budget || workload < budget || !o_.contains(id) ||
      !o_.at(id).patrol || o_.at(id).state == UnitState::OnBreak ||
      o_.at(id).patrol->updatedAt > now)
    return false;
  auto &u = o_.at(id);
  if (u.patrol->restOwed)
    return false;
  pauseBeat(u);
  u.patrol->restOwed = duration;
  u.patrol->updatedAt = now;
  emit({SimulationEventKind::RestRequested, now, id, {}, "relief needed"});
  return true;
}
std::optional<BeatPoint> Simulation::directions(
    const EntityId &actor, Position origin,
    const std::vector<BeatPoint> &points, const std::vector<BeatLink> &links,
    const std::vector<EntityId> &goals, bool accessible) const {
  if (!finite(origin) || !o_.contains(actor) || o_.at(actor).restricted() ||
      o_.at(actor).state != UnitState::Available)
    return {};
  for (const auto &goal : goals)
    if (auto step = nextPoint(origin, points, links, goal, false, accessible))
      return step;
  return {};
}
bool Simulation::correctLocation(const EntityId &id, unsigned revision,
                                 Position position, Tick now) {
  if (!i_.contains(id) || !finite(position))
    return false;
  auto &c = i_.at(id);
  if (c.reportedAt > now || now < c.locationAt ||
      revision <= c.locationVersion || c.state == IncidentState::Resolved ||
      c.follow || !c.duplicateOf.empty() ||
      c.kind == IncidentKind::OfficerDown || !c.panicSource.empty())
    return false;
  for (const auto &key : c.assignedOfficerIds) {
    const auto &u = o_.at(key);
    if (u.response->phase == ResponsePhase::OnScene ||
        u.response->updatedAt > now)
      return false;
  }
  c.locationAt = now;
  c.position = position;
  c.locationVersion = revision;
  for (const auto &key : c.assignedOfficerIds) {
    auto &u = o_.at(key);
    u.response->eta.reset();
    ++u.movementGeneration;
  }
  emit({SimulationEventKind::PriorityRevised,
        now,
        id,
        {},
        "location corrected"});
  return true;
}
bool Simulation::readBackLocation(const EntityId &id, const EntityId &actor,
                                  unsigned revision, Position p, Tick now) {
  if (!o_.contains(actor) || !i_.contains(id))
    return false;
  const auto &c = i_.at(id);
  auto &route = o_.at(actor).response;
  if (!route || route->incidentId != id || route->updatedAt > now ||
      route->offerDeadline || c.locationAt > now ||
      revision != c.locationVersion || route->locationVersion >= revision ||
      p.x != c.position.x || p.y != c.position.y)
    return false;
  route->destination = p;
  route->locationVersion = revision;
  route->updatedAt = now;
  emit({SimulationEventKind::LocationReadBack, now, id, actor,
        std::to_string(revision)});
  return true;
}
bool Simulation::linkDuplicate(const EntityId &id, const EntityId &other,
                               bool verified, Tick now) {
  if (!i_.contains(id) || !i_.contains(other) || id == other)
    return false;
  const auto &a = i_.at(id);
  auto &b = i_.at(other);
  if (a.state == IncidentState::Resolved || a.reportedAt > now ||
      b.reportedAt > now || b.state != IncidentState::Reported ||
      !a.duplicateOf.empty() || b.kind != a.kind ||
      (a.kind != IncidentKind::Disturbance && a.kind != IncidentKind::Crime))
    return false;
  if (verified) {
    if (!b.duplicateOf.empty() || b.work || b.requiresFire ||
        b.requiresMedical || b.requiresTow || b.hasHostages ||
        b.severity > a.severity || !b.warrantId.empty() || b.coverRequested ||
        b.safety.requirePair || b.follow || !b.reviews.empty())
      return false;
    for (const auto &[_, call] : i_)
      if (call.duplicateOf == other)
        return false;
    b.duplicateOf = id;
  } else {
    if (b.duplicateOf != id)
      return false;
    b.duplicateOf.clear();
  }
  emit({SimulationEventKind::ReportsLinked, now, id, other,
        verified ? "merged" : "split"});
  return true;
}
bool Simulation::fileTrafficReport(const EntityId &archive,
                                   const EntityId &officer,
                                   TrafficReport report) {
  for (auto &a : history_)
    if (a.id == archive) {
      if (a.officerId != officer || a.report || report.filed < a.endedAt ||
          report.findings.empty())
        return false;
      std::set<EntityId> cases(a.trafficCaseIds.begin(),
                               a.trafficCaseIds.end()),
          items;
      unsigned warnings = 0;
      for (const auto &finding : report.findings) {
        if (!valid(finding.rule))
          return false;
        if (finding.warning) {
          if (!finding.ticket.empty() || finding.rule != a.statedReason ||
              !a.roadside.warningAt || ++warnings > 1)
            return false;
        } else if (!cases.erase(finding.ticket) ||
                   trafficCases_.at(finding.ticket).grounds != finding.rule)
          return false;
      }
      if (!cases.empty() || bool(warnings) != a.roadside.warningAt.has_value())
        return false;
      for (auto &item : report.returned)
        if (!valid(item) || !items.insert(item).second)
          return false;
      a.report = std::move(report);
      emit({SimulationEventKind::TrafficReportFiled, a.report->filed, archive,
            officer, "submitted"});
      return true;
    }
  return false;
}
std::optional<std::vector<EntityId>>
Simulation::exchangeCollision(const EntityId &id, const EntityId &actor,
                              const EntityId &recipient, bool permitted,
                              Tick now) {
  if (!canWork(id, actor, now) || !permitted || !valid(recipient))
    return {};
  auto &c = i_.at(id);
  if (c.kind != IncidentKind::Collision || !c.road || c.road->updatedAt > now)
    return {};
  bool involved = false;
  std::vector<EntityId> vehicles;
  for (const auto &party : c.road->parties)
    if (party.driver == recipient)
      involved = true;
    else
      vehicles.push_back(party.vehicle);
  if (!involved || vehicles.empty())
    return {};
  if (!c.work)
    c.work.emplace();
  auto &people = c.work->exchangeRecipients;
  if (std::find(people.begin(), people.end(), recipient) != people.end())
    return {};
  people.push_back(recipient);
  c.work->updated = now;
  emit({SimulationEventKind::ExchangeDelivered, now, id, recipient,
        "vehicle references only"});
  return vehicles;
}

bool Simulation::staffPost(const EntityId &id, const EntityId &lead,
                           EntityId point, EntityId actor, bool accessible,
                           Tick now) {
  if (!canWork(id, lead, now) || sceneLead(id) != lead || !valid(point) ||
      !onScene(id, actor, now))
    return false;
  auto &c = i_.at(id);
  if (!c.work)
    c.work.emplace();
  auto &posts = c.work->posts;
  for (const auto &p : posts)
    if (p.officer == actor && p.point != point)
      return false;
  auto it = std::find_if(posts.begin(), posts.end(),
                         [&](const auto &p) { return p.point == point; });
  if (it == posts.end())
    posts.push_back({point, actor, accessible});
  else {
    if (it->accessible != accessible || it->officer == actor)
      return false;
    it->officer = actor;
  }
  c.work->updated = now;
  emit({SimulationEventKind::PostChanged, now, id, actor, point});
  return true;
}
bool Simulation::evacuationCheck(const EntityId &id, const EntityId &actor,
                                 EntityId place, SceneWork::Evacuation result,
                                 Tick now) {
  using E = SceneWork::Evacuation;
  if (!canWork(id, actor, now) || !valid(place) || result < E::Pending ||
      result > E::Accounted)
    return false;
  auto &c = i_.at(id);
  if (!c.work && result != E::Pending)
    return false;
  if (!c.work)
    c.work.emplace();
  auto &areas = c.work->locations;
  auto it = std::find_if(areas.begin(), areas.end(),
                         [&](const auto &l) { return l.place == place; });
  if (it == areas.end()) {
    if (result != E::Pending)
      return false;
    areas.push_back({place, actor, result});
  } else {
    if (it->result == result || it->result == E::Accounted ||
        (actor != it->officer && onScene(id, it->officer, now)))
      return false;
    it->officer = actor;
    it->result = result;
  }
  c.work->updated = now;
  emit({SimulationEventKind::EvacuationUpdated, now, id, actor, place});
  return true;
}
bool Simulation::deferWitness(const EntityId &id, const EntityId &actor,
                              EntityId next, Position location, Tick due,
                              Tick now) {
  if (!valid(next) || i_.contains(next) || !finite(location) || due <= now ||
      !onScene(id, actor, now) || !i_.at(id).visit)
    return false;
  auto v = *i_.at(id).visit;
  if (v.role != InterviewRole::Witness)
    return false;
  for (const auto &r : referrals_)
    if (r.caseId == v.investigation)
      return false;
  WitnessContact reply;
  reply.choice = WitnessChoice::Later;
  if (interviewWitness(id, actor, reply, now) != VisitOutcome::Reschedule)
    return false;
  return scheduleWitnessVisit(next, v.investigation, v.witness,
                              VisitPlace::Station, location, due);
}
bool Simulation::validateService(Tick now) const {
  for (const auto &[id, c] : i_) {
    if (c.locationAt > now ||
        (!c.duplicateOf.empty() &&
         (!i_.contains(c.duplicateOf) || c.duplicateOf == id ||
          !i_.at(c.duplicateOf).duplicateOf.empty() ||
          c.state == IncidentState::Active)))
      return false;
    if (!c.work)
      continue;
    std::set<EntityId> points, actors, locations;
    for (const auto &p : c.work->posts)
      if (!valid(p.point) || !points.insert(p.point).second ||
          (!p.officer.empty() &&
           (!actors.insert(p.officer).second || !o_.contains(p.officer))))
        return false;
    for (const auto &l : c.work->locations)
      if (!locations.insert(l.place).second || !valid(l.place) ||
          !o_.contains(l.officer) ||
          l.result < SceneWork::Evacuation::Pending ||
          l.result > SceneWork::Evacuation::Accounted)
        return false;
  }
  for (const auto &[_, u] : o_) {
    if (u.unavailableSince > now ||
        (u.unavailableFor.empty() && u.unavailableSince))
      return false;
    for (const auto &d : u.archivedDrafts)
      if (d.state != DraftState::Archived || !i_.contains(d.incident) ||
          d.updated > now || d.body.empty() || d.body.size() > 8192 ||
          !d.generation)
        return false;
    if (u.patrol && u.patrol->breakUntil &&
        u.patrol->restSince > u.patrol->breakUntil)
      return false;
    if (u.response && u.response->locationVersion >
                          i_.at(u.response->incidentId).locationVersion)
      return false;
  }
  return true;
}
} // namespace civic_sentinel
