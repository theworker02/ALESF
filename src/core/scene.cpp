#include "civic_sentinel/core/simulation.hpp"

namespace civic_sentinel {
namespace {
bool ordinary(const Incident &call) {
  return call.state != IncidentState::Resolved && !call.follow && !call.visit &&
         call.panicSource.empty() && call.parentIncidentId.empty() &&
         call.warrantId.empty() && !call.hasHostages &&
         (call.kind == IncidentKind::Crime ||
          call.kind == IncidentKind::Disturbance ||
          call.kind == IncidentKind::TrafficViolation ||
          call.kind == IncidentKind::Collision);
}
bool current(const Officer &unit, Tick now) {
  return unit.response && unit.response->updatedAt <= now &&
         unit.response->check.since <= now && !unit.response->check.overdue &&
         unit.pursuitIncident.empty() && unit.distressId.empty();
}
} // namespace

EntityId Simulation::sceneLead(const EntityId &id) const {
  auto it = i_.find(id);
  if (it == i_.end())
    return {};
  const auto &call = it->second;
  const Officer *best = nullptr;
  for (const auto &key : call.assignedOfficerIds) {
    const auto &unit = o_.at(key);
    if (a_.at(unit.agencyId).service != Service::Police || !unit.response ||
        unit.response->phase != ResponsePhase::OnScene || unit.restricted() ||
        unit.response->check.overdue)
      continue;
    if (key == call.reliefFor)
      return key;
    if (call.reliefFor.empty() && key == call.acceptedLead)
      return key;
    if (!best || unit.rank > best->rank ||
        (unit.rank == best->rank && key < best->id))
      best = &unit;
  }
  return best ? best->id : EntityId{};
}

bool Simulation::requestRelief(const EntityId &id, const EntityId &outgoing,
                               EntityId brief, Tick now, EntityId agency) {
  if (!i_.contains(id) || outgoing.empty() || sceneLead(id) != outgoing ||
      brief.size() > 512 || brief.find_first_not_of(" \t\r\n") == brief.npos ||
      brief.find('\0') != brief.npos)
    return false;
  auto &call = i_.at(id);
  const auto &unit = o_.at(outgoing);
  if (agency.empty())
    agency = unit.agencyId;
  if (!a_.contains(agency) || a_.at(agency).service != Service::Police ||
      (agency != unit.agencyId &&
       (!a_.at(agency).policy.permitsMutualAid ||
        !a_.at(unit.agencyId).policy.permitsMutualAid)))
    return false;
  if (!ordinary(call) || !call.requiresPolice || !call.reliefFor.empty() ||
      !current(unit, now) || cameraNeeded(unit) || call.revisedAt > now ||
      (!call.careRequestedBy.empty() && call.careAcceptedBy.empty()))
    return false;
  call.reliefFor = outgoing;
  call.reliefAgency = agency;
  call.reliefAt = now;
  call.reliefBrief = std::move(brief);
  emit({SimulationEventKind::ReliefRequested, now, id, outgoing,
        "awaiting relief"});
  return true;
}

bool Simulation::acceptRelief(const EntityId &id, const EntityId &incoming,
                              Tick requestedAt, Tick now) {
  if (!i_.contains(id) || !o_.contains(incoming))
    return false;
  auto &call = i_.at(id);
  if (call.reliefFor.empty() || call.reliefFor == incoming ||
      requestedAt != call.reliefAt || now < requestedAt || !ordinary(call) ||
      now < call.revisedAt ||
      (!call.careRequestedBy.empty() && call.careAcceptedBy.empty()))
    return false;
  auto &old = o_.at(call.reliefFor);
  auto &unit = o_.at(incoming);
  if (!current(old, now) || cameraNeeded(old) || !current(unit, now) ||
      unit.response->incidentId != id ||
      unit.response->phase != ResponsePhase::OnScene || unit.restricted() ||
      a_.at(unit.agencyId).service != Service::Police ||
      unit.agencyId != call.reliefAgency)
    return false;
  unsigned remaining = 0;
  for (const auto &key : call.assignedOfficerIds) {
    const auto &peer = o_.at(key);
    if (key != old.id && a_.at(peer.agencyId).service == Service::Police &&
        current(peer, now) && peer.response->phase == ResponsePhase::OnScene)
      ++remaining;
  }
  if (remaining < ((call.coverRequested || call.safety.requirePair) ? 2u : 1u))
    return false;
  auto outgoing = old.id;
  for (const auto &[_,r] : c_)
    if (r.procedure && r.officerId==outgoing && r.state<CustodyState::Booked) return false;
  if (call.work && call.work->updated > now) return false;
  interruptWork(call,outgoing,now);
  std::erase(call.assignedOfficerIds, outgoing);
  old.response.reset();
  old.state = UnitState::Available;
  call.reliefFor.clear();
  call.reliefAgency.clear();
  call.acceptedLead = incoming;
  call.reliefAt = 0;
  call.reliefBrief.clear();
  pauseBeat(old);
  if (!call.safety.interval)
    unit.response->updatedAt = now;
  emit({SimulationEventKind::ReliefAccepted, now, id, incoming, outgoing});
  return true;
}

bool Simulation::declineRelief(const EntityId &id, const EntityId &incoming,
                               Tick requestedAt, Tick now) {
  if (!i_.contains(id) || !o_.contains(incoming))
    return false;
  auto &call = i_.at(id);
  const auto &u = o_.at(incoming);
  if (call.reliefFor.empty() || call.reliefFor == incoming ||
      call.reliefAt != requestedAt || requestedAt > now || !current(u, now) ||
      u.response->incidentId != id || u.agencyId != call.reliefAgency ||
      u.response->offerDeadline)
    return false;
  call.acceptedLead = call.reliefFor;
  call.reliefFor.clear();
  call.reliefBrief.clear();
  call.reliefAgency.clear();
  call.reliefAt = 0;
  emit({SimulationEventKind::ReliefDeclined, now, id, incoming,
        call.acceptedLead});
  return true;
}

bool Simulation::closeDeferredReport(const EntityId &id,
                                     const EntityId &diversion,
                                     const EntityId &driver, Tick releasedAt,
                                     std::string reason, Tick now) {
  if (!o_.contains(id) || !i_.contains(diversion) || reason.size() > 512 ||
      reason.find_first_not_of(" \t\r\n") == reason.npos ||
      i_.at(diversion).state != IncidentState::Resolved ||
      i_.at(diversion).resolvedAt > now || releasedAt > now)
    return false;
  auto &u = o_.at(id);
  if (u.state != UnitState::Available || u.restricted() || attendingCourt(id))
    return false;
  for (auto &report : u.deferredReports)
    if (report.driver == driver && report.diversion == diversion &&
        report.releasedAt == releasedAt && report.resolution.empty()) {
      report.resolution = std::move(reason);
      report.completedAt = now;
      emit({SimulationEventKind::DeferredReportClosed, now, id, driver,
            diversion});
      return true;
    }
  return false;
}

bool Simulation::reviseCall(const EntityId &id, unsigned revision,
                            unsigned severity, bool injury, Tick now) {
  if (!i_.contains(id) || !severity || severity > 5)
    return false;
  auto &call = i_.at(id);
  if (!ordinary(call) || revision <= call.revision || now < call.reportedAt ||
      now < call.revisedAt || now < call.careUpdatedAt)
    return false;
  call.revision = revision;
  // A changed report needs independent triage before it can share a response.
  if (!call.duplicateOf.empty()) {
    auto primary=call.duplicateOf;
    call.duplicateOf.clear();
    emit({SimulationEventKind::ReportsLinked,now,primary,id,"split on revision"});
  }
  call.revisedAt = now;
  call.severity = severity;
  call.requiresMedical |= injury;
  call.queueAged = true;
  emit({SimulationEventKind::PriorityRevised, now, id, sceneLead(id),
        std::to_string(severity)});
  return true;
}

bool Simulation::requestSpecialist(const EntityId &id,
                                   const EntityId &requester, EntityId skill,
                                   Tick now) {
  if (requester.empty() || sceneLead(id) != requester ||
      !current(o_.at(requester), now) ||
      skill.find_first_not_of(" \t\r\n") == skill.npos || skill.size() > 512 ||
      skill.find('\0') != skill.npos)
    return false;
  auto &call = i_.at(id);
  if (!ordinary(call) || !call.requiresPolice || !call.specialist.empty() ||
      now < call.revisedAt)
    return false;
  call.specialist = std::move(skill);
  emit({SimulationEventKind::SpecialistRequested, now, id, requester,
        call.specialist});
  return true;
}

bool Simulation::recallCall(const EntityId &id, unsigned expected, Tick now) {
  auto it = i_.find(id);
  if (it == i_.end())
    return false;
  auto &call = it->second;
  if(!call.duplicateOf.empty())return false;
  for (const auto &[_,related]:i_)if(related.duplicateOf==id)return false;
  if (call.work || call.road || call.mediation || !ordinary(call) ||
      expected != call.revision || now < call.revisedAt ||
      now < call.reportedAt || call.requiresMedical || call.requiresFire ||
      call.requiresTow || !call.reviews.empty() || !call.reliefFor.empty())
    return false;
  for (const auto &key : call.assignedOfficerIds) {
    const auto &unit = o_.at(key);
    if (!current(unit, now) || unit.response->phase == ResponsePhase::OnScene ||
        cameraNeeded(unit))
      return false;
  }
  auto recalled = std::move(call.assignedOfficerIds);
  call.assignedOfficerIds.clear();
  call.state = IncidentState::Resolved;
  call.resolvedAt = now;
  call.waitingForCover = false;
  for (const auto &key : recalled) {
    auto &u = o_.at(key);
    u.response.reset();
    u.state = UnitState::Available;
  }
  for (const auto &key : recalled)
    emit({SimulationEventKind::CallRecalled, now, id, key, "cancel response"});
  emit({SimulationEventKind::IncidentResolved,
        now,
        id,
        {},
        "caller cancellation"});
  return true;
}
} // namespace civic_sentinel
