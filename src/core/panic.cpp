#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool valid(Position p) { return std::isfinite(p.x) && std::isfinite(p.y); }
bool online(const Officer &u) {
  return u.state != UnitState::OffDuty && u.state != UnitState::OutOfService;
}
} // namespace
bool Simulation::addBusiness(Business b) {
  if (b.id.empty() || !valid(b.position) || b.kind < BusinessKind::Restaurant ||
      b.kind > BusinessKind::Other)
    return false;
  return businesses_.emplace(b.id, std::move(b)).second;
}

bool Simulation::pressBusinessPanic(EntityId id, EntityId source, Tick now) {
  if (id.empty() || i_.contains(id) || !businesses_.contains(source))
    return false;
  for (const auto &[_, call] : i_)
    if (call.kind == IncidentKind::BusinessPanic &&
        call.panicSource == source && call.state != IncidentState::Resolved)
      return false;
  Incident call{id, IncidentKind::BusinessPanic,
                businesses_.at(source).position, 4, now};
  call.panicSource = source;
  i_.emplace(id, std::move(call));
  emit({SimulationEventKind::IncidentReported, now, id, source,
        "business alarm, circumstances unknown"});
  emit({SimulationEventKind::PanicActivated, now, id, source,
        "silent business alarm"});
  dispatch(now);
  return true;
}

bool Simulation::pressOfficerPanic(EntityId id, EntityId source,
                                   Position location, Tick now) {
  if (id.empty() || i_.contains(id) || !valid(location) || !o_.contains(source))
    return false;
  auto &sender = o_.at(source);
  if (!online(sender) || a_.at(sender.agencyId).service != Service::Police ||
      !sender.distressId.empty() ||
      (sender.response && (sender.response->updatedAt > now ||
                           sender.response->check.since > now)))
    return false;
  for (const auto &[_, stop] : t_)
    if (!stop.ended && stop.officerId == source && stop.updatedAt > now)
      return false;
  Incident call{id, IncidentKind::OfficerDistress, location, 5, now};
  call.panicSource = source;
  if (sender.response)
    call.parentIncidentId = sender.response->incidentId;
  sender.position = location;
  pauseBeat(sender);
  if (sender.state == UnitState::OnBreak) resumeBreak(sender,now);
  sender.activity = DutyActivity::Patrol;
  sender.resumePatrolAt = 0;
  sender.distressId = id;
  i_.emplace(id, std::move(call));
  emit({SimulationEventKind::IncidentReported, now, id, source,
        "officer requesting assistance"});
  emit({SimulationEventKind::PanicActivated, now, id, source,
        "officer distress"});
  // A reliable dispatch alert is distinct from live speech. No suspect,
  // injury or offense is inferred from a button press.
  std::vector<EntityId> listeners;
  for (const auto &[key, u] : o_)
    if (key != source && online(u) &&
        a_.at(u.agencyId).service == Service::Police)
      listeners.push_back(key);
  std::sort(listeners.begin(), listeners.end());
  for (const auto &key : listeners) {
    RadioTransmission msg;
    msg.id = "distress/" + std::to_string(id.size()) + "/" + id + "/" + key;
    msg.senderId = source;
    msg.recipientId = key;
    msg.channel = RadioChannel::Emergency;
    msg.priority = TransmissionPriority::Emergency;
    msg.message = "Officer " + source + " requesting assistance. Call " + id;
    msg.sentAt = now;
    msg.status = TransmissionStatus::Delivered;
    msg.distressIncident = id;
    radio_.push_back(msg);
    emit(
        {SimulationEventKind::RadioTransmitted, now, source, key, msg.message});
  }
  dispatch(now);
  return true;
}

void Simulation::clearSignal(Incident &call, Tick now) {
  if (call.panicSource.empty())
    return;
  if (call.kind == IncidentKind::OfficerDistress)
    o_.at(call.panicSource).distressId.clear();
  emit({SimulationEventKind::PanicCleared, now, call.id, call.panicSource,
        call.verifiedFalseAlarm ? "verified false activation"
                                : "response complete"});
}

bool Simulation::confirmFalseAlarm(std::string_view id, Tick now) {
  auto it = i_.find(std::string(id));
  if (it == i_.end())
    return false;
  auto &call = it->second;
  if (call.conflictingAlarmReport || call.work || call.requiresMedical || call.requiresFire ||
      call.hasHostages || call.panicSource.empty() || call.state == IncidentState::Resolved ||
      now < call.reportedAt || !call.reviews.empty() || call.coverRequested)
    return false;
  for (const auto &key : call.assignedOfficerIds) {
    const auto &u = o_.at(key);
    if (!u.distressId.empty() || u.response->updatedAt > now ||
        u.response->phase == ResponsePhase::OnScene)
      return false;
  }
  for (const auto &key : call.assignedOfficerIds) {
    auto &u = o_.at(key);
    u.response.reset();
    u.state = UnitState::Available;
    emit({SimulationEventKind::ResponseInterrupted, now, call.id, key,
          "verified false alarm"});
  }
  call.assignedOfficerIds.clear();
  call.state = IncidentState::Resolved;
  call.resolvedAt = now;
  call.verifiedFalseAlarm = true;
  clearSignal(call, now);
  emit({SimulationEventKind::IncidentResolved,
        now,
        call.id,
        {},
        "verified false alarm"});
  dispatch(now);
  return true;
}

bool Simulation::setStopSafeToRelease(std::string_view civilian, bool safe,
                                      Tick now) {
  auto it = t_.find(std::string(civilian));
  if (it == t_.end() || it->second.ended || it->second.updatedAt > now)
    return false;
  const auto &lead = o_.at(it->second.officerId);
  if (safe && lead.response && i_.at(lead.response->incidentId).follow)
    return false;
  it->second.safeToRelease = safe;
  it->second.updatedAt = now;
  return true;
}

bool Simulation::canDivert(const TrafficStop &stop, const Officer &u,
                           Tick now) const {
  if (stop.ended || stop.updatedAt > now || !stop.safeToRelease ||
      stop.supervisorRequested || stop.documents == DocumentStatus::Invalid ||
      stop.documents == DocumentStatus::Refused)
    return false;
  for (const auto &[_, c] : c_)
    if (c.officerId == u.id && c.state != CustodyState::Released &&
        c.state != CustodyState::Booked)
      return false;
  for (const auto &[_, h] : h_)
    if (h.officerId == u.id && h.state != ApprehensionState::Resolved)
      return false;
  if (!u.response)
    return u.state == UnitState::TrafficStop;
  const auto &route = *u.response;
  const auto &call = i_.at(route.incidentId);
  return route.phase == ResponsePhase::OnScene && route.updatedAt <= now &&
         (call.reviews.empty() || call.reviews.back().report.at <= now) &&
         !route.check.attempts && route.check.since <= now &&
         call.kind == IncidentKind::TrafficViolation && call.severity <= 2 &&
         call.reliefFor.empty() && call.specialist.empty() && call.revisedAt <= now &&
         call.assignedOfficerIds.size() == 1 && !call.requiresMedical &&
         !call.requiresFire && !call.requiresTow && !call.hasHostages &&
         !call.coverRequested && !call.safety.requirePair;
}

void Simulation::finishStop(TrafficStop &stop, Tick now,
                            const EntityId &destination) {
  auto &u = o_.at(stop.officerId);
  stop.ended = true;
  releaseCamera(u,now);
  stop.updatedAt = now;
  stop.divertedTo = destination;
  if (!destination.empty())
    u.deferredReports.push_back({stop.civilianId,destination,now});
  if (u.state == UnitState::TrafficStop)
    u.state = UnitState::Available;
  if (!stop.supervisorId.empty() && stop.supervisorId != stop.officerId) {
    auto &sup = o_.at(stop.supervisorId);
    if (stop.supervisorArrived)
      releaseCamera(sup, now);
    if (sup.state == UnitState::Assigned && !sup.response)
      sup.state = UnitState::Available;
  }
  archiveStop(stop);
  emit({SimulationEventKind::TrafficStopEnded, now, stop.civilianId, u.id,
        destination});
  if (!destination.empty() && u.response) {
    const auto prior = u.response->incidentId;
    resolveIncident(prior, now);
  }
}

bool Simulation::endTrafficStop(std::string_view civilian, Tick now) {
  auto it = t_.find(std::string(civilian));
  if (it == t_.end() || it->second.ended || it->second.updatedAt > now)
    return false;
  for (const auto &[id, call] : i_)
    if (call.follow && call.follow->driver == civilian)
      return cancelVehicleFollow(id, now);
  finishStop(it->second, now, {});
  return true;
}

bool Simulation::validatePanicState() const {
  std::unordered_set<EntityId> stops, alarms;
  for (const auto &[_, s] : t_) {
    const auto &unit = o_.at(s.officerId);
    if (!validateStopReview(s))
      return false;
    const bool takeover = s.review && s.review->takeoverAt;
    if ((s.supervisorArrived && s.supervisorId.empty()) ||
        (!s.supervisorId.empty() && (!s.supervisorRequested ||
         (!s.ended && !takeover && !stops.insert(s.supervisorId).second))))
      return false;
    if ((!s.supervisorId.empty() &&
         (!o_.contains(s.supervisorId) || (!takeover && s.supervisorId == s.officerId))) ||
        (!s.divertedTo.empty() && (!s.ended || !i_.contains(s.divertedTo))))
      return false;
    if (!s.ended && (!stops.insert(s.officerId).second ||
                     (!unit.response && unit.state != UnitState::TrafficStop)))
      return false;
  }
  for (const auto &[key, u] : o_) {
    if (u.rank < PoliceRank::Trainee || u.rank > PoliceRank::Chief ||
        u.activity < DutyActivity::Patrol || u.activity > DutyActivity::NeglectingDuty ||
        (u.activity == DutyActivity::Patrol) != (u.resumePatrolAt == 0) ||
        (u.activity != DutyActivity::Patrol && u.state != UnitState::Available) ||
        bool(u.personality.idleInterval) != bool(u.personality.idleDuration))
      return false;
    if (u.state == UnitState::TrafficStop && !stops.contains(key))
      return false;
    if (!u.distressId.empty() &&
        (!i_.contains(u.distressId) ||
         i_.at(u.distressId).kind != IncidentKind::OfficerDistress ||
         i_.at(u.distressId).panicSource != key ||
         i_.at(u.distressId).state == IncidentState::Resolved))
      return false;
  }
  for (const auto &[id, c] : i_) {
    const bool active = c.state != IncidentState::Resolved;
    if (c.kind == IncidentKind::BusinessPanic) {
      if (!businesses_.contains(c.panicSource) ||
          (active && !alarms.insert(c.panicSource).second))
        return false;
    } else if (c.kind == IncidentKind::OfficerDistress) {
      if (!o_.contains(c.panicSource) ||
          (active && o_.at(c.panicSource).distressId != id) ||
          a_.at(o_.at(c.panicSource).agencyId).service != Service::Police ||
          std::find(c.assignedOfficerIds.begin(), c.assignedOfficerIds.end(),
                    c.panicSource) != c.assignedOfficerIds.end())
        return false;
    } else if (!c.panicSource.empty() || c.verifiedFalseAlarm)
      return false;
    if (!c.panicSource.empty() && (!valid(c.position) || !c.requiresPolice ||
                                   (active && c.verifiedFalseAlarm)))
      return false;
  }
  for (const auto &m : radio_)
    if (!m.distressIncident.empty() &&
        (!i_.contains(m.distressIncident) ||
         i_.at(m.distressIncident).kind != IncidentKind::OfficerDistress ||
         i_.at(m.distressIncident).panicSource != m.senderId))
      return false;
  return true;
}
} // namespace civic_sentinel
