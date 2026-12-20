#include "civic_sentinel/core/simulation.hpp"
#include <algorithm>

namespace civic_sentinel {
std::vector<std::pair<EntityId, EntityId>> Simulation::expireOffers(Tick now) {
  std::vector<std::pair<EntityId, EntityId>> expired;
  for (auto &[id, unit] : o_) {
    auto &route = unit.response;
    if (!route || !route->offerDeadline || now < route->offerDeadline) continue;
    auto &call = i_.at(route->incidentId);
    expired.emplace_back(call.id, id);
    std::erase(call.assignedOfficerIds, id);
    if (call.assignedOfficerIds.empty()) call.state = IncidentState::Reported;
    route.reset();
    unit.state = UnitState::Available;
  }
  std::sort(expired.begin(), expired.end());
  for (const auto &[call, unit] : expired)
    emit({SimulationEventKind::AssignmentExpired, now, call, unit, "receipt overdue"});
  return expired;
}

bool Simulation::acknowledgeAssignment(const EntityId &call, const EntityId &unit,
                                       Tick deadline, Tick now) {
  auto it = o_.find(unit);
  if (it == o_.end() || !deadline || now >= deadline || it->second.restricted())
    return false;
  auto &route = it->second.response;
  if (!route || route->incidentId != call || route->offerDeadline != deadline ||
      now < route->updatedAt) return false;
  route->offerDeadline = 0;
  route->updatedAt = now;
  emit({SimulationEventKind::AssignmentAccepted, now, call, unit, "en route"});
  return true;
}

bool Simulation::updateEta(const EntityId &call, const EntityId &unit,
                           std::optional<Tick> arrival, Tick now) {
  if (!o_.contains(unit)) return false;
  auto &route = o_.at(unit).response;
  if (!route || route->incidentId != call || route->offerDeadline ||
      route->locationVersion!=i_.at(call).locationVersion ||
      route->phase == ResponsePhase::OnScene || now < route->updatedAt ||
      (arrival && (*arrival < now || *arrival < route->blockedUntil)) ||
      (route->phase == ResponsePhase::Delayed && now >= route->blockedUntil))
    return false;
  route->eta = arrival;
  route->updatedAt = now;
  emit({SimulationEventKind::EtaUpdated, now, call, unit,
        arrival ? std::to_string(*arrival) : "unknown"});
  return true;
}

bool Simulation::requestCare(const EntityId &id, const EntityId &officer, Tick now) {
  if (!o_.contains(officer) || !i_.contains(id)) return false;
  const auto &unit = o_.at(officer);
  auto &call = i_.at(id);
  if (unit.restricted() || a_.at(unit.agencyId).service != Service::Police ||
      !unit.response || unit.response->incidentId != id ||
      unit.response->phase != ResponsePhase::OnScene ||
      now < unit.response->updatedAt || !call.careRequestedBy.empty()) return false;
  call.requiresMedical = true;
  call.careRequestedBy = officer;
  call.careUpdatedAt = now;
  emit({SimulationEventKind::CareRequested, now, id, officer, "EMS requested"});
  return true;
}

bool Simulation::acceptCare(const EntityId &id, const EntityId &medic, Tick now) {
  if (!o_.contains(medic) || !i_.contains(id)) return false;
  const auto &unit = o_.at(medic);
  auto &call = i_.at(id);
  if (call.work && !call.work->aid.empty() && call.work->aid.back().result == AidResult::Active)
    return false;
  if (unit.restricted() || a_.at(unit.agencyId).service != Service::Medical ||
      !unit.response || unit.response->incidentId != id ||
      unit.response->phase != ResponsePhase::OnScene ||
      now < unit.response->updatedAt || now < call.careUpdatedAt ||
      call.careRequestedBy.empty() || !call.careAcceptedBy.empty()) return false;
  call.careAcceptedBy = medic;
  call.careUpdatedAt = now;
  emit({SimulationEventKind::CareAccepted, now, id, medic, "EMS assumed care"});
  return true;
}
} // namespace civic_sentinel
