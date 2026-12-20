#include "civic_sentinel/core/simulation.hpp"
#include <limits>
namespace civic_sentinel {

bool Simulation::idleOfficer(std::string_view id, Tick now, Tick duration) {
  auto it = o_.find(std::string(id));
  if (it == o_.end() || !duration ||
      duration > std::numeric_limits<Tick>::max() - now)
    return false;
  auto &u = it->second;
  if (u.state != UnitState::Available || !u.pursuitIncident.empty() ||
      u.activity != DutyActivity::Patrol ||
      !u.distressId.empty() || a_.at(u.agencyId).service != Service::Police)
    return false;
  pauseBeat(u);
  u.resumePatrolAt = now + duration;
  if (u.personality.idleInterval)
    u.nextIdleAt = u.personality.idleInterval >
                           std::numeric_limits<Tick>::max() - u.resumePatrolAt
                       ? 0
                       : u.resumePatrolAt + u.personality.idleInterval;
  u.activity = u.personality.neglectsDuty ? DutyActivity::NeglectingDuty
                                          : DutyActivity::Idle;
  if (u.personality.neglectsDuty) {
    referrals_.push_back({u.id, {}, Misconduct::DutyNeglect, now});
    emit({SimulationEventKind::ConductReferred, now, u.id, {}, "duty neglect"});
  }
  emit({SimulationEventKind::DutyChanged,
        now,
        u.id,
        {},
        u.personality.neglectsDuty ? "neglecting duty" : "idle and available"});
  return true;
}

std::optional<bool> Simulation::offerBribe(std::string_view id, Tick now) {
  return offerBribe(id, now, {});
}

std::optional<bool> Simulation::offerBribe(std::string_view id, Tick now,
    const std::vector<BribeObservation> &observations) {
  auto it = t_.find(std::string(id));
  if (it == t_.end() || it->second.ended)
    return std::nullopt;
  auto &stop = it->second;
  const auto &u = o_.at(stop.officerId);
  if (!u.distressId.empty() || !canDivert(stop, u, now))
    return std::nullopt;
  if (!u.personality.corrupt) {
    stop.updatedAt = now;
    emit({SimulationEventKind::OfficerDialogue, now, u.id, stop.civilianId,
          "No. Put that away, please."});
    return false;
  }
  if (!captureBribe(u,stop.civilianId,now,observations))
    return std::nullopt;
  stop.updatedAt = now;
  emit({SimulationEventKind::ConductReferred, now, u.id, stop.civilianId,
        "improper release after payment"});
  finishStop(stop, now, {});
  if (u.response)
    resolveIncident(u.response->incidentId, now);
  return true;
}

bool Simulation::addCivilianVehicle(EntityId id, EntityId actor) {
  if (id.empty() || !identity_.contains(actor) || vehicle_.contains(id))
    return false;
  EmergencyVehicle car;
  car.id = id;
  car.assignedActorId = actor;
  car.emergencyCompatible = false;
  car.grapplerOperational = false;
  car.equipmentCondition = 0;
  vehicle_.emplace(id, std::move(car));
  return true;
}

std::optional<ComplianceDecision>
Simulation::attemptImpersonation(EntityId actor, EntityId vehicle,
                                 EntityId civilian, AuthorityContext perception,
                                 EntityId reportId, Position location,
                                 Tick now) {
  if (!identity_.contains(actor) || !vehicle_.contains(vehicle) ||
      civilian.empty() || civilian == actor || reportId.empty() ||
      i_.contains(reportId) || !std::isfinite(location.x) ||
      !std::isfinite(location.y) ||
      !std::isfinite(perception.perceivedAuthority) ||
      !std::isfinite(perception.trust) ||
      !std::isfinite(perception.emotionalStability) ||
      !std::isfinite(perception.danger) || !std::isfinite(perception.suspicion))
    return std::nullopt;
  const auto &profile = identity_.at(actor);
  const auto &car = vehicle_.at(vehicle);
  if (o_.contains(actor) || !profile.actualAgencyId.empty() ||
      profile.presentedAgencyId.empty() ||
      a_.at(profile.presentedAgencyId).service != Service::Police ||
      car.assignedActorId != actor || !car.agencyId.empty() ||
      car.emergencyCompatible)
    return std::nullopt;
  // The civilian has no credential query. Use their belief for both
  // components of the compliance score without changing actual privileges.
  perception.actualAuthorization = perception.perceivedAuthority;
  auto decision = evaluateCompliance(perception);
  emit({SimulationEventKind::AuthorityClaimed, now, actor, civilian, vehicle});
  if (decision.outcome == ComplianceOutcome::SeekHelp) {
    Incident report{reportId, IncidentKind::Disturbance, location, 3, now};
    if (!reportIncident(report))
      return std::nullopt;
    dispatch(now);
  }
  return decision;
}

std::optional<RecognitionResult>
Simulation::observeOfficerClaim(const VehicleClaimObservation &x) {
  if (!o_.contains(x.observerId) || !identity_.contains(x.actorId) ||
      !vehicle_.contains(x.vehicleId) || x.observerId == x.actorId ||
      !std::isfinite(x.visibility) || x.visibility < 0 || x.visibility > 1 ||
      !std::isfinite(x.familiarity) || x.familiarity < 0 || x.familiarity > 1)
    return std::nullopt;
  const auto &observer = o_.at(x.observerId);
  const auto &subject = identity_.at(x.actorId);
  const auto &car = vehicle_.at(x.vehicleId);
  if (observer.state == UnitState::OffDuty ||
      observer.state == UnitState::OutOfService ||
      a_.at(observer.agencyId).service != Service::Police ||
      subject.presentedAgencyId.empty() ||
      a_.at(subject.presentedAgencyId).service != Service::Police ||
      car.assignedActorId != subject.actorId)
    return std::nullopt;

  // Appearance prompts verification. Only a completed records query can
  // resolve credentials, including authorized undercover assignments.
  const double mismatch =
      (x.bodyStyleMismatch ? .40 : 0.) +
      (x.equipmentVisible && !car.emergencyCompatible ? .40 : 0.);
  const double attention = .65 + .25 * observer.personality.experience +
                           (observer.canSupervise() ? .15 : 0.) +
                           .15 * x.familiarity;
  double suspicion = std::clamp(mismatch * x.visibility * attention, 0., 1.);
  if (x.recordsChecked) {
    const bool authorized =
        subject.credentialsValid && !subject.actualAgencyId.empty() &&
        (subject.actualAgencyId == subject.presentedAgencyId ||
         subject.undercoverAuthorized);
    suspicion = authorized ? 0. : 1.;
  }
  RecognitionResult result{suspicion, suspicion >= .55};
  const char *reason =
      x.recordsChecked ? (result.identityDisputed ? "credentials disputed"
                                                  : "credentials confirmed")
      : result.identityDisputed ? "vehicle mismatch, verify identity"
                                : "insufficient visual discrepancy";
  trace_.push_back(
      {x.at, observer.id, "vehicle identity review", reason, suspicion});
  if (result.identityDisputed || x.recordsChecked)
    recordEncounter({observer.id, subject.actorId, x.at, reason, 0, false});
  if (result.identityDisputed)
    emit({SimulationEventKind::IdentityChallenged, x.at, observer.id,
          subject.actorId, reason});
  return result;
}
} // namespace civic_sentinel
