#include "civic_sentinel/simulation.hpp"
#include <limits>

namespace civic_sentinel {
namespace {
bool valid(Position p) { return std::isfinite(p.x) && std::isfinite(p.y); }
} // namespace

std::optional<std::vector<DispatchAssignment>>
Simulation::updateTravel(const TravelUpdate &u) {
  auto found = o_.find(u.officerId);
  if (found == o_.end() || !valid(u.position))
    return std::nullopt;
  auto &unit = found->second;
  auto &route = unit.response;
  const bool down = u.event == TravelEvent::OfficerDown;
  if (!down && u.generation && *u.generation!=unit.movementGeneration)return std::nullopt;
  if (route && route->replans && u.event==TravelEvent::Arrived && !u.generation)return std::nullopt;
  if (!route || (route->offerDeadline && !down) ||
      route->incidentId != u.incidentId || u.at < route->updatedAt ||
      u.at < route->check.since ||
      (!down && route->phase == ResponsePhase::OnScene))
    return std::nullopt;

  auto &original = i_.at(u.incidentId);
  if (down && original.work && original.work->updated > u.at) return std::nullopt;
  if (original.follow)
    for (const auto &other : original.assignedOfficerIds)
      if (o_.at(other).response->updatedAt > u.at)
        return std::nullopt;
  if (original.follow && (u.at < original.follow->updatedAt ||
      (original.follow->lead == unit.id && u.event == TravelEvent::Arrived)))
    return std::nullopt;
  if (down && !original.reviews.empty() &&
      original.reviews.back().report.at > u.at)
    return std::nullopt;
  switch (u.event) {
  case TravelEvent::Congestion:
  case TravelEvent::RoadClosure: {
    if (!u.delay || u.delay > std::numeric_limits<Tick>::max() - u.at)
      return std::nullopt;
    const auto until = u.at + u.delay;
    if (until <= route->blockedUntil)
      return std::nullopt;
    unit.position = u.position;
    route->phase = ResponsePhase::Delayed;
    route->eta.reset();
    route->updatedAt = u.at;
    route->blockedUntil = until;
    emit({SimulationEventKind::ResponseDelayed, u.at, original.id, unit.id,
          u.event == TravelEvent::Congestion ? "traffic congestion"
                                             : "road closure"});
    return std::vector<DispatchAssignment>{};
  }
  case TravelEvent::Arrived:
    if (route->locationVersion!=original.locationVersion ||
        (original.locationVersion && distance(u.position,original.position)>5))return std::nullopt;
    if (original.visit && distance(u.position, original.position) > 5)
      return std::nullopt;
    if (original.follow && distance(u.position, original.position) > original.follow->range)
      return std::nullopt;
    if (u.at < route->blockedUntil)
      return std::nullopt;
    unit.position = u.position;
    route->phase = ResponsePhase::OnScene;
    route->eta.reset();
    route->updatedAt = u.at;
    if (original.safety.interval &&
        a_.at(unit.agencyId).service == Service::Police)
      route->check.since = u.at;
    route->blockedUntil = 0;
    emit({SimulationEventKind::ResponseArrived, u.at, original.id, unit.id,
          "on scene"});
    return std::vector<DispatchAssignment>{};
  case TravelEvent::Collision:
  case TravelEvent::Breakdown:
    break;
  case TravelEvent::OfficerDown:
    if (a_.at(unit.agencyId).service != Service::Police || !u.vehicleId.empty())
      return std::nullopt;
    break;
  default:
    return std::nullopt;
  }

  if ((!down && !unit.hasVehicle) || u.recoveryId.empty() ||
      i_.contains(u.recoveryId))
    return std::nullopt;

  // A host may track vehicles itself. If the SDK owns the fleet, never
  // guess between two vehicles registered to the same responding unit.
  EmergencyVehicle *vehicle = nullptr;
  if (!down)
    for (auto &[id, candidate] : vehicle_) {
      if (candidate.assignedActorId != unit.id ||
          (!u.vehicleId.empty() && id != u.vehicleId))
        continue;
      if (vehicle || candidate.immobilized ||
          candidate.agencyId != unit.agencyId)
        return std::nullopt;
      vehicle = &candidate;
    }
  if (!u.vehicleId.empty() && !vehicle)
    return std::nullopt;

  Incident recovery;
  recovery.id = u.recoveryId;
  recovery.kind = down ? IncidentKind::OfficerDown
                  : u.event == TravelEvent::Collision ? IncidentKind::Collision
                                                      : IncidentKind::Breakdown;
  recovery.position = u.position;
  recovery.severity = down || u.injured ? 5 : 2;
  recovery.reportedAt = u.at;
  recovery.requiresPolice = down;
  recovery.requiresMedical = down || u.injured;
  recovery.requiresTow = !down;
  recovery.parentIncidentId = original.id;
  recovery.disabledUnitId = unit.id;
  if (vehicle) {
    recovery.disabledVehicleId = vehicle->id;
    vehicle->immobilized = true;
    vehicle->siren = SirenMode::Off;
  }
  unit.position = u.position;
  unit.state = UnitState::OutOfService;
  if (down) interruptWork(original,unit.id,u.at);
  if (!unit.pursuitIncident.empty())endPursuit(unit.id,u.at);
  for (auto &[_, stop] : t_)
    if (!stop.ended && stop.officerId == unit.id)
      finishStop(stop, u.at, {});
  unit.awaitingRecovery = u.recoveryId;
  route.reset();
  std::erase(original.assignedOfficerIds, unit.id);
  if (original.acceptedLead == unit.id) original.acceptedLead.clear();
  if (original.reliefFor == unit.id) {
    original.reliefFor.clear();
    original.reliefBrief.clear();
    original.reliefAgency.clear();
    original.reliefAt = 0;
  }
  if (original.assignedOfficerIds.empty())
    original.state = IncidentState::Reported;
  if (original.follow && original.follow->lead == unit.id)
    cancelVehicleFollow(original.id, u.at);
  else if (original.follow && original.assignedOfficerIds.size() < 3)
    for (const auto &flight : original.flights)
      if (flight.state == FlightState::Pursuing)
        finishFootPursuit(original.id, flight.person, FlightState::CalledOff, u.at);
  i_.emplace(u.recoveryId, std::move(recovery));
  emit({SimulationEventKind::ResponseInterrupted, u.at, u.incidentId,
        u.officerId,
        down                                ? "officer down"
        : u.event == TravelEvent::Collision ? "collision"
                                            : "mechanical failure"});
  emit({SimulationEventKind::IncidentReported, u.at, u.recoveryId, u.incidentId,
        "responder disabled"});
  if (down)
    emit({SimulationEventKind::OfficerDownReported, u.at, u.recoveryId,
          u.officerId, "medical aid, backup and supervisor requested"});
  else
    emit({SimulationEventKind::RecoveryRequested, u.at, u.recoveryId,
          u.officerId, u.injured ? "tow and medical aid" : "tow"});
  return dispatch(u.at);
}

bool Simulation::resolveIncident(std::string_view id, Tick now) {
  auto it = i_.find(std::string(id));
  if (it == i_.end() || it->second.state != IncidentState::Active)
    return false;
  auto &call = it->second;
  if (now<call.locationAt || !communityReady(call,now) || !workReady(call,now)) return false;
  if (!call.reliefFor.empty() || now < call.revisedAt) return false;
  if (call.road && (call.road->updatedAt > now || !call.road->closedLane.empty() ||
      std::any_of(call.road->parties.begin(),call.road->parties.end(),
                  [](const auto &p) { return p.towing == TowChoice::Pending; })))
    return false;
  bool specialistPresent = call.specialist.empty();
  if (!call.careRequestedBy.empty() &&
      (call.careAcceptedBy.empty() || now < call.careUpdatedAt))
    return false;
  if (call.visit && call.visit->outcome == VisitOutcome::Pending)
    return false;
  for (const auto &flight : call.flights)
    if (flight.state == FlightState::Reported || flight.state == FlightState::Pursuing)
      return false;
  if (call.follow && (call.follow->phase != FollowPhase::Clear ||
                      call.follow->updatedAt > now))
    return false;
  for (const auto &[_, record] : c_)
    if (record.incidentId == id && (record.procedure || !record.warrantId.empty()) &&
        record.state != CustodyState::Released && record.state != CustodyState::Booked)
      return false;
  if (!call.reviews.empty() && call.reviews.back().report.at > now)
    return false;
  unsigned police = 0;
  bool supervisor = false;
  bool fire = !call.requiresFire;
  bool medical = !call.requiresMedical, tow = !call.requiresTow;
  for (const auto &unitId : call.assignedOfficerIds) {
    const auto &unit = o_.at(unitId);
    if (!unit.response || unit.response->phase != ResponsePhase::OnScene ||
        unit.response->updatedAt > now || unit.response->check.overdue ||
        unit.response->check.since > now)
      return false;
    switch (a_.at(unit.agencyId).service) {
    case Service::Police:
      ++police;
      specialistPresent |= std::find(unit.qualifications.begin(), unit.qualifications.end(),
                                     call.specialist) != unit.qualifications.end();
      supervisor |= unit.canSupervise();
      break;
    case Service::Fire:
      fire = true;
      break;
    case Service::Medical:
      medical = true;
      break;
    case Service::Towing:
      tow = true;
      break;
    }
  }
  if (call.kind == IncidentKind::OfficerDown && (!supervisor || police < 2))
    return false;
  const unsigned required =
      (call.safety.requirePair || call.coverRequested) ? 2 : 1;
  if (!specialistPresent || (call.requiresPolice && police < required) || !(fire && medical && tow))
    return false;
  for (const auto &unitId : call.assignedOfficerIds) {
    auto &unit = o_.at(unitId);
    unit.state = UnitState::Available;
    unit.response.reset();
    for (const auto &[_,stop] : t_)
      if (!stop.ended && stop.officerId == unitId)
        unit.state = UnitState::TrafficStop;
  }
  for(auto &[_,unit]:o_)
    if(unit.pursuitIncident==call.id)endPursuit(unit.id,now);
  call.assignedOfficerIds.clear();
  call.follow.reset();
  call.waitingForCover = false;
  call.state = IncidentState::Resolved;
  call.resolvedAt = now;
  for(auto &[_,linked]:i_)if(linked.duplicateOf==call.id){
    linked.state=IncidentState::Resolved;
    linked.resolvedAt=now;
    emit({SimulationEventKind::IncidentResolved,now,linked.id,call.id,"linked response"});
  }
  clearSignal(call, now);
  emit({SimulationEventKind::IncidentResolved,
        now,
        call.id,
        {},
        "services complete"});
  return true;
}

bool Simulation::returnToService(std::string_view id, Position position,
                                 Tick now) {
  auto it = o_.find(std::string(id));
  if (it == o_.end() || it->second.awaitingRecovery.empty() || !valid(position))
    return false;
  auto &unit = it->second;
  const auto &call = i_.at(unit.awaitingRecovery);
  if (call.state != IncidentState::Resolved || now < call.resolvedAt)
    return false;
  if (!call.disabledVehicleId.empty())
    vehicle_.at(call.disabledVehicleId).immobilized = false;
  unit.position = position;
  unit.awaitingRecovery.clear();
  unit.state = UnitState::Available;
  emit({SimulationEventKind::UnitRestored, now, call.id, unit.id,
        "host confirmed readiness"});
  return true;
}
} // namespace civic_sentinel
