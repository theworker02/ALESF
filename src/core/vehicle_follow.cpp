#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool roster(const VehicleFollow &f, const std::vector<EntityId> &ids) {
  if (ids.empty() || ids.front() != f.driver)
    return false;
  std::unordered_set<EntityId> seen;
  for (const auto &id : ids)
    if (id.empty() || id == f.lead || !seen.insert(id).second)
      return false;
  return true;
}
std::string encounterId(const EntityId &id, std::size_t index) {
  return id + "/exit/" + std::to_string(index);
}
bool validRisk(StopRisk risk) {
  return risk >= StopRisk::VisibleWeapon && risk <= StopRisk::RecentPursuit;
}
} // namespace

Incident *Simulation::activeFollow(const EntityId &id, Tick now,
                                   bool needCover) {
  auto it = i_.find(id);
  if (it == i_.end() || !it->second.follow)
    return nullptr;
  auto &call = it->second;
  auto &f = *call.follow;
  const auto &lead = o_.at(f.lead);
  if (now < f.updatedAt || now < cameras_.clock || now >= f.expiresAt ||
      v_.at(f.investigation).state == IncidentState::Resolved ||
      !lead.response || lead.response->incidentId != id || lead.restricted() ||
      (lead.response->phase == ResponsePhase::Delayed &&
       now < lead.response->blockedUntil) ||
      !lead.distressId.empty())
    return nullptr;
  bool ready = false;
  for (const auto &unit : call.assignedOfficerIds) {
    const auto &u = o_.at(unit);
    if (!u.response || u.response->updatedAt > now)
      return nullptr;
    if (unit != f.lead && u.pursuitIncident.empty() && u.response->phase == ResponsePhase::OnScene &&
        !u.restricted() && u.distressId.empty() &&
        distance(u.position, call.position) <= f.range)
      ready = true;
  }
  return !needCover || (call.coverRequested && ready) ? &call : nullptr;
}

bool Simulation::loseVehicle(const EntityId &id, const EntityId &recipient,
                             double quality, Tick now) {
  auto *call = activeFollow(id,now,false);
  if (!call || !std::isfinite(quality) || !o_.contains(recipient)) return false;
  auto &f = *call->follow;
  if (f.lostAt || f.phase != FollowPhase::Following || f.lead == recipient ||
      o_.at(f.lead).agencyId != o_.at(recipient).agencyId) return false;
  f.lostAt = now;
  auto message = "Lost sight. Last observed at " + std::to_string(call->position.x) +
                 ", " + std::to_string(call->position.y) + " tick " + std::to_string(f.updatedAt);
  RadioTransmission report{.id = "lost/"+id+"/"+std::to_string(now),
      .senderId=f.lead, .recipientId=recipient, .channel=RadioChannel::Patrol,
      .priority=TransmissionPriority::Priority, .message=message, .signalQuality=quality,
      .sentAt=now};
  // Failure to deliver does not restore visual contact or create evidence.
  transmitRadio(std::move(report));
  emit({SimulationEventKind::ContactLost,now,id,f.lead,f.vehicle});
  return true;
}

bool Simulation::reacquireVehicle(const EntityId &id, Position officer,
                                  const VehicleObservation &obs, const EntityId &plate,
                                  const VehicleDescription &description, Tick now) {
  auto *call = activeFollow(id,now,false);
  if (!call) return false;
  auto &f = *call->follow;
  if (!f.lostAt || now <= *f.lostAt || !obs.plateVisible || plate != f.plate ||
      std::none_of(cameras_.watches.begin(),cameras_.watches.end(),[&](const auto &watch) {
        return watch.stolen && watch.plate == plate && watch.investigationId == f.investigation &&
               watch.issuedAt <= now && watch.expiresAt == f.expiresAt &&
               watch.stolen->description == description;
      })) return false;
  auto lost = f.lostAt;
  f.lostAt.reset();
  if (!trackVehicle(id,officer,obs,now)) {
    f.lostAt = lost;
    return false;
  }
  emit({SimulationEventKind::ContactRestored,now,id,f.lead,f.vehicle});
  return true;
}

bool Simulation::trackVehicle(const EntityId &id, Position officer,
                              const VehicleObservation &obs, Tick now) {
  auto call = activeFollow(id, now, false);
  if (!call)
    return false;
  auto &f = *call->follow;
  if (f.lostAt || f.phase > FollowPhase::Signaled || obs.vehicleId != f.vehicle ||
      obs.driverId != f.driver || !(distance(officer, obs.position) <= f.range))
    return false;
  auto &lead = o_.at(f.lead);
  lead.position = officer;
  lead.response = ResponseProgress{id, ResponsePhase::EnRoute, now};
  f.updatedAt = now;
  call->position = obs.position;
  // A unit that arrived at the previous position must catch up again.
  for (const auto &unit : call->assignedOfficerIds) {
    auto &u = o_.at(unit);
    if (unit != f.lead && u.response->phase == ResponsePhase::OnScene &&
        distance(u.position, call->position) > f.range)
      u.response = ResponseProgress{id, ResponsePhase::EnRoute, now};
  }
  return true;
}

bool Simulation::signalHighRiskStop(const EntityId &id, StopRisk risk,
                                    bool safe, Tick now) {
  auto call = activeFollow(id, now, true);
  if (!call || !safe || !validRisk(risk))
    return false;
  auto &f = *call->follow;
  if (f.lostAt || f.phase != FollowPhase::Following || f.updatedAt != now)
    return false;
  TrafficStop stop{f.driver, f.lead, f.vehicle, DocumentStatus::NotRequested,
                   false,    now};
  stop.safeToRelease = false;
  const char *reason = risk == StopRisk::VisibleWeapon   ? "visible weapon"
                       : risk == StopRisk::ViolentThreat ? "violent threat"
                                                         : "recent pursuit";
  stop.statedReason = "Verified stolen vehicle " + f.plate + " / " +
                      f.investigation + " / " + reason;
  if (!canStartStop(stop))
    return false;
  f.phase = FollowPhase::Signaled;
  f.risk = risk;
  activateStop(std::move(stop), true);
  emit({SimulationEventKind::HighRiskStopSignaled, now, id, f.lead, f.vehicle});
  return true;
}

void Simulation::orderExit(Incident &call, Tick now) {
  auto &f = *call.follow;
  const auto &subject = f.occupants.at(f.current);
  f.phase = FollowPhase::ExitOrdered;
  f.encounter = encounterId(call.id, f.current);
  beginApprehension({f.encounter, f.lead, subject, call.id,
                     ApprehensionState::Commands, call.severity,
                     ComplianceSignal::None, false, now});
  emit({SimulationEventKind::OccupantExitOrdered, now, call.id, subject,
        f.encounter});
  emit({SimulationEventKind::OfficerDialogue, now, f.lead, subject,
        f.current == 0 ? "Driver, please step out. Everyone else stay seated."
                       : "Please step out now. Everyone else stay seated."});
}

bool Simulation::orderVehicleExits(const EntityId &id,
                                   const VehicleObservation &obs,
                                   std::vector<EntityId> people, Tick now) {
  auto call = activeFollow(id, now, true);
  if (!call)
    return false;
  auto &f = *call->follow;
  if (f.phase != FollowPhase::Signaled || obs.speedKph != 0 ||
      obs.vehicleId != f.vehicle || obs.driverId != f.driver ||
      !roster(f, people))
    return false;
  for (const auto &unit : call->assignedOfficerIds)
    if (!(distance(o_.at(unit).position, obs.position) <= f.range) ||
        std::find(people.begin(), people.end(), unit) != people.end())
      return false;
  for (std::size_t n = 0; n < people.size(); ++n)
    if (h_.contains(encounterId(id, n)))
      return false;
  call->position = obs.position;
  f.occupants = std::move(people);
  f.updatedAt = now;
  o_.at(f.lead).response = ResponseProgress{id, ResponsePhase::OnScene, now};
  orderExit(*call, now);
  return true;
}

bool Simulation::reportOccupantExited(const EntityId &id,
                                      const EntityId &person, Tick now) {
  auto call = activeFollow(id, now, true);
  if (!call)
    return false;
  auto &f = *call->follow;
  if (f.phase != FollowPhase::ExitOrdered || f.occupants[f.current] != person)
    return false;
  const auto &h = h_.at(f.encounter);
  if (h.updatedAt > now || h.immediateDanger ||
      h.state == ApprehensionState::Resolved)
    return false;
  if (h.state != ApprehensionState::ControlledExit &&
      h.state != ApprehensionState::Restraint)
    updateApprehension(f.encounter, ComplianceSignal::Surrendering, false, now);
  if (h.state != ApprehensionState::Restraint &&
      !confirmApprehensionExit(f.encounter, now))
    return false;
  f.phase = FollowPhase::Exited;
  f.updatedAt = now;
  return true;
}

bool Simulation::confirmOccupantSecured(const EntityId &id,
                                        const EntityId &person, Tick now) {
  auto call = activeFollow(id, now, true);
  if (!call)
    return false;
  auto &f = *call->follow;
  if (f.phase != FollowPhase::Exited || f.occupants[f.current] != person)
    return false;
  const auto &h = h_.at(f.encounter);
  if (h.updatedAt > now || h.immediateDanger ||
      h.state == ApprehensionState::Resolved ||
      h.compliance != ComplianceSignal::Surrendering)
    return false;
  if (f.current + 1 < f.occupants.size() &&
      h_.contains(encounterId(id, f.current + 1)))
    return false;
  if (!endApprehension(f.encounter, now))
    return false;
  emit({SimulationEventKind::OccupantSecured, now, id, person, f.encounter});
  advanceExit(*call, now);
  return true;
}

void Simulation::advanceExit(Incident &call, Tick now) {
  auto &f = *call.follow;
  f.encounter.clear();
  f.updatedAt = now;
  // Keep the original seat order and encounter IDs stable across saves.
  while (++f.current < f.occupants.size() &&
         std::any_of(call.flights.begin(), call.flights.end(), [&](const auto &flight) {
           return flight.person == f.occupants[f.current];
         })) {}
  if (f.current == f.occupants.size()) {
    f.phase = FollowPhase::Clear;
    emit({SimulationEventKind::VehicleCleared, now, call.id, f.lead, f.vehicle});
  } else
    orderExit(call, now);
}

bool Simulation::cancelVehicleFollow(const EntityId &id, Tick now) {
  auto it = i_.find(id);
  if (it == i_.end() || !it->second.follow)
    return false;
  auto &call = it->second;
  const auto &f = *call.follow;
  if (now < f.updatedAt ||
      (f.phase != FollowPhase::Following && now < t_.at(f.driver).updatedAt))
    return false;
  for (const auto &unit : call.assignedOfficerIds)
    if (o_.at(unit).response->updatedAt > now)
      return false;
  if (!f.encounter.empty() &&
      h_.at(f.encounter).state != ApprehensionState::Resolved &&
      !endApprehension(f.encounter, now))
    return false;
  if (f.phase != FollowPhase::Following && !t_.at(f.driver).ended)
    finishStop(t_.at(f.driver), now, {});
  const auto lead = f.lead;
  closeFlights(call, now);
  for (const auto &unit : call.assignedOfficerIds) {
    auto &u = o_.at(unit);
    u.response.reset();
    u.state = UnitState::Available;
  }
  call.assignedOfficerIds.clear();
  call.follow.reset();
  call.waitingForCover = false;
  call.state = IncidentState::Resolved;
  call.resolvedAt = now;
  emit({SimulationEventKind::VehicleFollowCancelled, now, id, lead,
        "Stand down"});
  emit({SimulationEventKind::IncidentResolved, now, id, lead, "Follow ended"});
  return true;
}

void Simulation::expireFollows(Tick now) {
  std::vector<EntityId> due;
  for (const auto &[id, call] : i_) {
    if (!call.follow)
      continue;
    const auto &f = *call.follow;
    if (now >= f.expiresAt ||
        v_.at(f.investigation).state == IncidentState::Resolved ||
        std::none_of(cameras_.watches.begin(), cameras_.watches.end(),
                     [&](const auto &w) {
                       return w.stolen && w.plate == f.plate &&
                              w.investigationId == f.investigation &&
                              w.expiresAt == f.expiresAt;
                     }))
      due.push_back(id);
  }
  std::sort(due.begin(), due.end());
  for (const auto &id : due)
    cancelVehicleFollow(id, now);
}

bool Simulation::validateFollows() const {
  for (const auto &[id, call] : i_) {
    if (!validateFlights(call))
      return false;
    if (!call.follow)
      continue;
    const auto &f = *call.follow;
    if (call.state != IncidentState::Active || !o_.contains(f.lead) ||
        call.kind != IncidentKind::TrafficViolation || call.severity != 3 ||
        std::none_of(radio_.begin(), radio_.end(),
                     [&](const auto &m) {
                       return m.id == id && m.recipientId == f.lead &&
                              m.stolenAlert && m.stolenAlert->closed &&
                              m.subjectId == f.plate &&
                              m.stolenAlert->investigationId ==
                                  f.investigation &&
                              m.sentAt <= call.reportedAt &&
                              call.reportedAt < m.stolenAlert->expiresAt;
                     }) ||
        !o_.at(f.lead).response || o_.at(f.lead).response->incidentId != id ||
        !v_.contains(f.investigation) || f.vehicle.empty() ||
        f.driver.empty() || f.updatedAt < call.reportedAt ||
        f.updatedAt >= f.expiresAt || f.phase < FollowPhase::Following ||
        f.phase > FollowPhase::Clear ||
        std::none_of(
            cameras_.watches.begin(), cameras_.watches.end(),
            [&](const auto &w) {
              return w.stolen && w.plate == f.plate &&
                     w.investigationId == f.investigation &&
                     w.expiresAt == f.expiresAt &&
                     w.stolen->observationRange == f.range;
            }))
      return false;
    if (f.phase == FollowPhase::Following) {
      if (f.risk != StopRisk::None)
        return false;
    } else if (!validRisk(f.risk) || !call.coverRequested ||
               !t_.contains(f.driver) || t_.at(f.driver).ended ||
               t_.at(f.driver).officerId != f.lead ||
               t_.at(f.driver).vehicleId != f.vehicle)
      return false;
    if (f.phase <= FollowPhase::Signaled) {
      if (!f.occupants.empty() || f.current || !f.encounter.empty())
        return false;
    } else if (!roster(f, f.occupants))
      return false;
    else if (f.phase == FollowPhase::Clear) {
      if (f.current != f.occupants.size() || !f.encounter.empty())
        return false;
    } else if (f.current >= f.occupants.size() || !h_.contains(f.encounter) ||
               h_.at(f.encounter).subjectId != f.occupants[f.current] ||
               h_.at(f.encounter).incidentId != id ||
               h_.at(f.encounter).officerId != f.lead)
      return false;
  }
  return true;
}
} // namespace civic_sentinel
