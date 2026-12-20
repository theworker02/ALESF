#include "civic_sentinel/core/simulation.hpp"
namespace civic_sentinel {
bool Simulation::endApprehension(const EntityId &id, Tick now) {
  auto it = h_.find(id);
  if (it == h_.end() || it->second.updatedAt > now ||
      it->second.state == ApprehensionState::Resolved)
    return false;
  it->second.state = ApprehensionState::Resolved;
  it->second.activeAttack = false;
  it->second.immediateDanger = false;
  it->second.updatedAt = now;
  releaseCamera(o_.at(it->second.officerId),now);
  emit({SimulationEventKind::ApprehensionUpdated, now, id, it->second.subjectId,
        "encounter ended"});
  return true;
}
bool Simulation::queueComplaint(ConductReferral r) {
  if (r.allegation.empty() || r.allegation.size() > 4096 ||
      !o_.contains(r.officerId) ||
      a_.at(o_.at(r.officerId).agencyId).service != Service::Police)
    return false;
  r.stage = ReviewStage::AwaitingSupervisor;
  r.updatedAt = std::max(r.updatedAt, r.at);
  pendingReviews_.push_back(referrals_.size());
  referrals_.push_back(std::move(r));
  const auto &saved = referrals_.back();
  emit({SimulationEventKind::ComplaintReceived, saved.updatedAt,
        saved.officerId, saved.civilianId, saved.allegation});
  return true;
}

bool Simulation::fileComplaint(const EntityId &civilian,
                               const EntityId &subject, Misconduct reason,
                               std::string statement, Tick eventAt,
                               Tick filedAt) {
  if (civilian.empty() || o_.contains(civilian) || filedAt < eventAt ||
      reason < Misconduct::DutyNeglect ||
      reason > Misconduct::CivilianComplaint)
    return false;
  ConductReferral r{subject, civilian, reason, eventAt};
  r.allegation = std::move(statement);
  r.updatedAt = filedAt;
  return queueComplaint(std::move(r));
}

bool Simulation::reportExcessiveForce(const EntityId &encounter,
                                      const EntityId &witness,
                                      std::string statement, Tick now) {
  if (!h_.contains(encounter) || !o_.contains(witness))
    return false;
  const auto &h = h_.at(encounter);
  const auto &observer = o_.at(witness);
  if (h.officerId == witness || now < h.updatedAt ||
      observer.state == UnitState::OffDuty ||
      observer.state == UnitState::OutOfService ||
      a_.at(observer.agencyId).service != Service::Police)
    return false;
  ConductReferral r{h.officerId, {}, Misconduct::ExcessiveForce, h.updatedAt};
  r.incidentId = h.incidentId;
  r.updatedAt = now;
  r.allegation = std::move(statement);
  r.record = "Apprehension record " + encounter + " involving " + h.subjectId;
  r.witnesses.push_back({witness, 1});
  return queueComplaint(std::move(r));
}

bool Simulation::submitArrivalReport(const EntityId &id, bool claimedArrival,
                                     Tick now) {
  auto it = o_.find(id);
  if (it == o_.end() || !it->second.response ||
      it->second.response->updatedAt > now ||
      a_.at(it->second.agencyId).service != Service::Police)
    return false;
  const auto &route = *it->second.response;
  bool arrived = route.phase == ResponsePhase::OnScene;
  trace_.push_back({now, id, "arrival statement",
                    claimedArrival ? "on scene" : "not on scene", 1});
  if (arrived == claimedArrival)
    return true;
  ConductReferral r{id, {}, Misconduct::FalseReport, now};
  r.incidentId = route.incidentId;
  r.allegation = "Arrival statement conflicts with dispatch";
  r.record =
      route.incidentId + (arrived ? " arrival logged, officer denied arrival"
                                  : " arrival claimed, route still open");
  r.recordSupports = true;
  return queueComplaint(std::move(r));
}

bool Simulation::neglectCall(const EntityId &id, Tick now) {
  auto it = o_.find(id);
  if (it == o_.end() || !it->second.response ||
      !it->second.distressId.empty() ||
      a_.at(it->second.agencyId).service != Service::Police)
    return false;
  auto &unit = it->second;
  const auto &route = *unit.response;
  if (route.phase != ResponsePhase::EnRoute || now < route.updatedAt)
    return false;
  auto &call = i_.at(route.incidentId);
  if (call.follow && call.follow->lead == id && !cancelVehicleFollow(call.id, now))
    return false;
  ConductReferral r{id, {}, Misconduct::DutyNeglect, now};
  r.incidentId = call.id;
  r.allegation = "Assigned call abandoned without clearance";
  r.record = "Dispatch assignment " + call.id + " abandoned en route";
  r.recordSupports = true;
  call.abandonedBy.push_back(id);
  std::erase(call.assignedOfficerIds, id);
  if (call.assignedOfficerIds.empty() && call.state != IncidentState::Resolved)
    call.state = IncidentState::Reported;
  unit.response.reset();
  unit.state = UnitState::Available;
  emit({SimulationEventKind::ResponseInterrupted, now, call.id, id,
        "assignment abandoned"});
  queueComplaint(std::move(r));
  dispatch(now);
  return true;
}
} // namespace civic_sentinel
