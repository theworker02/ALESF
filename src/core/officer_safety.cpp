#include "civic_sentinel/core/simulation.hpp"

namespace civic_sentinel {

bool Simulation::requestCover(std::string_view incidentId,
                              std::string_view officerId, Tick now) {
  auto it = o_.find(std::string(officerId));
  if (it == o_.end() || !it->second.response ||
      it->second.response->incidentId != incidentId ||
      it->second.response->updatedAt > now ||
      a_.at(it->second.agencyId).service != Service::Police)
    return false;
  auto &call = i_.at(it->second.response->incidentId);
  if (call.visit)
    return false;
  if (call.follow && !activeFollow(call.id, now, false))
    return false;
  if (call.coverRequested || call.safety.requirePair || call.kind == IncidentKind::OfficerDown)
    return false;
  call.coverRequested = true;
  emit({SimulationEventKind::CoverRequested, now, call.id, it->first,
        "officer requested assistance"});
  dispatch(now);
  return true;
}

void Simulation::advanceStatusChecks(Tick now) {
  std::vector<EntityId> due;
  for (const auto &[id, unit] : o_) {
    if (!unit.response || unit.response->phase != ResponsePhase::OnScene ||
        unit.response->check.overdue ||
        a_.at(unit.agencyId).service != Service::Police)
      continue;
    const auto &route = *unit.response;
    const auto &policy = i_.at(route.incidentId).safety;
    const Tick interval =
        route.check.attempts ? policy.retryInterval : policy.interval;
    if (interval && now >= route.check.since &&
        now - route.check.since >= interval)
      due.push_back(id);
  }
  // Never synthesize missed calls for an unloaded part of the world. Each
  // actual request must have its own opportunity to receive a reply.
  std::sort(due.begin(), due.end());
  bool redispatch = false;
  for (const auto &id : due) {
    auto &route = *o_.at(id).response;
    auto &check = route.check;
    auto &call = i_.at(route.incidentId);
    check.since = now;
    if (check.attempts < call.safety.attempts) {
      ++check.attempts;
      const auto &recipient = check.attempts > 1 && !call.safety.fallbackRecipient.empty()
                                ? call.safety.fallbackRecipient : call.safety.radioRecipient;
      emit({SimulationEventKind::StatusCheckRequested, now, call.id, id,
            "status request " + std::to_string(check.attempts) + " via " + recipient});
    } else {
      check.overdue = true;
      redispatch = true;
      emit({SimulationEventKind::StatusCheckOverdue, now, call.id, id,
            "no reply; verify officer welfare"});
    }
  }
  if (redispatch)
    dispatch(now);
}

bool Simulation::confirmStatus(const EntityId &incidentId,
                               const EntityId &officerId,
                               const EntityId &recipient, Tick now) {
  const auto &unit = o_.at(officerId);
  if (!unit.response || unit.response->incidentId != incidentId)
    return false;
  auto &call = i_.at(incidentId);
  auto &check = o_.at(officerId).response->check;
  if (!check.attempts || now < check.since ||
      (recipient != call.safety.radioRecipient &&
       (check.attempts < 2 || recipient != call.safety.fallbackRecipient)))
    return false;
  check = StatusCheck{now};
  if ((!call.coverRequested && !call.safety.requirePair) ||
      std::count_if(call.assignedOfficerIds.begin(),
                    call.assignedOfficerIds.end(), [&](const auto &id) {
                      return a_.at(o_.at(id).agencyId).service ==
                             Service::Police;
                    }) >= 2)
    call.waitingForCover = false;
  emit({SimulationEventKind::StatusConfirmed, now, call.id, officerId,
        "officer accounted for"});
  return true;
}

bool Simulation::verifyPartner(std::string_view incidentId,
                               std::string_view observerId,
                               std::string_view officerId, Tick now) {
  const auto observer = o_.find(std::string(observerId));
  const auto subject = o_.find(std::string(officerId));
  if (observerId == officerId || observer == o_.end() || subject == o_.end() ||
      !observer->second.response || !subject->second.response)
    return false;
  const auto &route = *observer->second.response;
  if (route.incidentId != incidentId || route.phase != ResponsePhase::OnScene ||
      route.updatedAt > now || route.check.overdue ||
      a_.at(observer->second.agencyId).service != Service::Police)
    return false;
  return confirmStatus(route.incidentId, subject->first,
                       i_.at(route.incidentId).safety.radioRecipient, now);
}
} // namespace civic_sentinel
