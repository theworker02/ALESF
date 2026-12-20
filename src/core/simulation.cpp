#include "civic_sentinel/simulation.hpp"
#include <limits>
#include <unordered_set>
namespace civic_sentinel {
namespace {
double cl(double x) { return std::clamp(x, 0., 1.); }
bool validSafety(const Incident &call, const std::unordered_map<EntityId, Officer> &units) {
  const auto &policy = call.safety;
  if (!policy.fallbackRecipient.empty() &&
      (!policy.interval || policy.attempts < 2 || !units.contains(policy.fallbackRecipient) ||
       policy.radioRecipient == policy.fallbackRecipient)) return false;
  if (!call.requiresPolice && (policy.requirePair || policy.interval ||
                              call.coverRequested || call.waitingForCover))
    return false;
  return !policy.interval || (policy.retryInterval && policy.attempts &&
                              units.contains(policy.radioRecipient));
}
bool match(const Incident &i, Service s) {
  return (s == Service::Police && i.requiresPolice) ||
         (s == Service::Fire && i.requiresFire) ||
         (s == Service::Medical && i.requiresMedical) ||
         (s == Service::Towing && i.requiresTow);
}
} // namespace
std::vector<EncounterMemory>
InMemoryPersistence::encountersFor(std::string_view o,
                                   std::string_view c) const {
  std::vector<EncounterMemory> r;
  for (auto &m : m_)
    if (m.officerId == o && m.civilianId == c)
      r.push_back(m);
  return r;
}
void Simulation::emit(SimulationEvent event) {
  event.sequence=++cursor_;
  if(historyLimit_) {
    journal_.push_back(event);
    if(journal_.size()>historyLimit_)journal_.pop_front();
  }
  for (const auto &sink : sinks_)
    sink(event);
}
void Simulation::subscribe(EventSink sink) {
  if (sink)
    sinks_.push_back(std::move(sink));
}
SimulationSnapshot Simulation::snapshot(Tick now) const {
  SimulationSnapshot x;
  x.capturedAt = now;
  x.cursor=cursor_;
  x.memories=memoryBranch_ ? memoryBranch_ : p_.checkpoint();
  if (x.memories)
    std::erase_if(*x.memories,[&](const auto &m){return m.recordedAt>now;});
  x.policy = policy_;
  x.referrals = referrals_;
  x.recordings = recordings_;
  x.audits = audits_;
  x.stopHistory = history_;
  x.patternReviews = patterns_;
  x.trafficCases = trafficCases_;
  x.openingBalances = balances_;
  x.cityCameras = cameras_;
  x.releasedEpisodes = releasedEpisodes_;
  for (const auto &[_, business] : businesses_)
    x.businesses.push_back(business);
  for (auto &[_, v] : a_)
    x.agencies.push_back(v);
  for (auto &[_, v] : o_)
    x.officers.push_back(v);
  for (auto &[_, v] : i_)
    x.incidents.push_back(v);
  for (auto &[_, v] : v_)
    x.investigations.push_back(v);
  for (auto &[_, v] : c_)
    x.custody.push_back(v);
  for (auto &[_, v] : t_)
    x.trafficStops.push_back(v);
  for (auto &[_, records] : k_)
    for (auto &record : records)
      x.knowledge.push_back(record);
  x.radioHistory = radio_;
  for (auto &[_, value] : h_)
    x.apprehensions.push_back(value);
  for (auto &[_, value] : identity_)
    x.identities.push_back(value);
  for (auto &[_, value] : vehicle_)
    x.vehicles.push_back(value);
  for (auto &[_, value] : grappler_)
    x.grapplerSessions.push_back(value);
  return x;
}
bool Simulation::restore(const SimulationSnapshot &x) {
  if(x.cursor==std::numeric_limits<std::uint64_t>::max())return false;
  Simulation next(p_);
  if (!next.loadSnapshot(x))
    return false;
  if(x.memories)for(const auto &m:*x.memories)
    if(m.officerId.empty()||m.civilianId.empty()||m.recordedAt>x.capturedAt||
       !std::isfinite(m.trustDelta)||std::abs(m.trustDelta)>1.)return false;
  memoryBranch_=x.memories;
  legacyCutoff_=x.capturedAt;
  newMemories_.clear();
  journal_.clear();
  // A timeline change invalidates prior live cursors even when tick values coincide.
  cursor_=std::max(cursor_,x.cursor)+1;
  // Providers and event subscriptions belong to the running host.
  policy_ = next.policy_;
  a_.swap(next.a_);
  o_.swap(next.o_);
  i_.swap(next.i_);
  v_.swap(next.v_);
  c_.swap(next.c_);
  releasedEpisodes_.swap(next.releasedEpisodes_);
  t_.swap(next.t_);
  businesses_.swap(next.businesses_);
  referrals_.swap(next.referrals_);
  recordings_.swap(next.recordings_);
  audits_.swap(next.audits_);
  history_.swap(next.history_);
  patterns_.swap(next.patterns_);
  trafficCases_.swap(next.trafficCases_);
  balances_.swap(next.balances_);
  std::swap(cameras_,next.cameras_);
  pendingAudits_.swap(next.pendingAudits_);
  pendingReviews_.swap(next.pendingReviews_);
  k_.swap(next.k_);
  h_.swap(next.h_);
  identity_.swap(next.identity_);
  vehicle_.swap(next.vehicle_);
  grappler_.swap(next.grappler_);
  radio_.swap(next.radio_);
  trace_.clear();
  return true;
}
bool Simulation::loadSnapshot(const SimulationSnapshot &x) {
  if (x.version < 2 || x.version > SimulationSnapshot::currentVersion)
    return false;
  std::unordered_map<EntityId, Agency> ag;
  std::unordered_map<EntityId, Officer> of;
  for (auto value : x.agencies) {
    if (value.id.empty() || ag.contains(value.id))
      return false;
    ag.emplace(value.id, std::move(value));
  }
  for (auto value : x.officers) {
    for (const auto &[observer, level] : value.coverSuspicion)
      if (observer.empty() || observer == value.id || !(level >= 0 && level <= 1))
        return false;
    if (value.id.empty() || of.contains(value.id) ||
        !ag.contains(value.agencyId))
      return false;
    of.emplace(value.id, std::move(value));
  }
  // Validate both sides of each route before replacing the live roster.
  std::unordered_set<EntityId> assigned, calls;
  std::unordered_map<EntityId, EntityId> disabledVehicles;
  for (const auto &call : x.incidents) {
    if (x.version < 22 && (call.acknowledgmentWindow || !call.careRequestedBy.empty()))
      return false;
    if (call.careRequestedBy.empty()) {
      if (!call.careAcceptedBy.empty() || call.careUpdatedAt) return false;
    } else {
      if (!call.requiresMedical || !of.contains(call.careRequestedBy) ||
          ag.at(of.at(call.careRequestedBy).agencyId).service != Service::Police ||
          call.careUpdatedAt < call.reportedAt || call.careUpdatedAt > x.capturedAt)
        return false;
      if (call.careAcceptedBy.empty()) {
        if (call.state == IncidentState::Resolved) return false;
      } else {
        if (!of.contains(call.careAcceptedBy)) return false;
        const auto &medic = of.at(call.careAcceptedBy);
        if (ag.at(medic.agencyId).service != Service::Medical ||
            (call.state != IncidentState::Resolved &&
             (!medic.response || medic.response->incidentId != call.id ||
              medic.response->phase != ResponsePhase::OnScene))) return false;
      }
    }
    if (call.id.empty() || !calls.insert(call.id).second || !validSafety(call, of))
      return false;
    if (call.kind == IncidentKind::OfficerDown &&
        (call.disabledUnitId.empty() || !call.requiresPolice || !call.requiresMedical ||
         call.requiresTow || !call.disabledVehicleId.empty() ||
         !of.contains(call.disabledUnitId) ||
         ag.at(of.at(call.disabledUnitId).agencyId).service != Service::Police))
      return false;
    for (const auto &review : call.reviews)
      if (!of.contains(review.report.officerId) || review.report.subjectId.empty() ||
          !std::isfinite(review.report.confidence) || review.report.confidence < 0 ||
          review.report.confidence > 1 || review.report.at < call.reportedAt ||
          review.report.source < KnowledgeSource::DirectObservation ||
          review.report.source > KnowledgeSource::AgencyRecord ||
          review.report.conduct < Conduct::Peaceful || review.report.conduct > Conduct::Assault ||
          review.outcome < Disposition::NoAction || review.outcome > Disposition::CustodyEligible)
        return false;
    for (const auto &id : call.assignedOfficerIds) {
      if (!of.contains(id) || !assigned.insert(id).second ||
          of.at(id).state != UnitState::Assigned || call.state != IncidentState::Active)
        return false;
      auto &route = of.at(id).response;
      if (x.version == 2)
        route = ResponseProgress{call.id, ResponsePhase::EnRoute, x.capturedAt};
      if (!route || route->incidentId != call.id ||
          (route->phase == ResponsePhase::Delayed && route->blockedUntil <= route->updatedAt))
        return false;
      const auto &check = route->check;
      if (route->offerDeadline &&
          (!call.acknowledgmentWindow || route->phase != ResponsePhase::EnRoute ||
           route->offerDeadline <= route->updatedAt ||
           route->offerDeadline - route->updatedAt != call.acknowledgmentWindow))
        return false;
      if (route->eta && (x.version < 22 || route->offerDeadline ||
          route->phase == ResponsePhase::OnScene || *route->eta < route->updatedAt ||
          *route->eta < route->blockedUntil)) return false;
      if (check.attempts > call.safety.attempts ||
          (check.overdue && (!check.attempts || check.attempts != call.safety.attempts)) ||
          ((check.attempts || check.since) &&
           (!call.safety.interval || route->phase != ResponsePhase::OnScene ||
            ag.at(of.at(id).agencyId).service != Service::Police ||
            check.since < route->updatedAt)))
        return false;
    }
  }
  for (const auto &[id, unit] : of) {
    if (unit.response && !assigned.contains(id))
      return false;
    if (!unit.awaitingRecovery.empty() &&
        (unit.state != UnitState::OutOfService ||
         std::none_of(x.incidents.begin(), x.incidents.end(), [&](const auto &call) {
           return call.id == unit.awaitingRecovery && call.disabledUnitId == id;
         })))
      return false;
  }
  for (const auto &call : x.incidents) {
    if (call.disabledUnitId.empty())
      continue;
    if (!calls.contains(call.parentIncidentId) || !of.contains(call.disabledUnitId))
      return false;
    const auto &unit = of.at(call.disabledUnitId);
    if (call.state != IncidentState::Resolved && unit.awaitingRecovery != call.id)
      return false;
    if (unit.awaitingRecovery == call.id && !call.disabledVehicleId.empty() &&
        !disabledVehicles.emplace(call.disabledVehicleId, unit.id).second)
      return false;
  }
  for (const auto &vehicle : x.vehicles) {
    const auto pending = disabledVehicles.find(vehicle.id);
    if (pending == disabledVehicles.end())
      continue;
    if (!vehicle.immobilized || pending->second != vehicle.assignedActorId ||
        vehicle.agencyId != of.at(pending->second).agencyId)
      return false;
    disabledVehicles.erase(pending);
  }
  if (!disabledVehicles.empty())
    return false;
  a_ = std::move(ag);
  o_ = std::move(of);
  i_.clear();
  v_.clear();
  c_.clear();
  t_.clear();
  k_.clear();
  h_.clear();
  identity_.clear();
  vehicle_.clear();
  grappler_.clear();
  radio_.clear();
  setPolicy(x.policy);
  for (auto value : x.incidents) {
    if (value.id.empty() || i_.contains(value.id))
      return false;
    i_.emplace(value.id, std::move(value));
  }
  for (auto value : x.investigations) {
    if ((x.version < 22 && !value.exhibits.empty()) ||
        !validateExhibits(value, x.capturedAt) || !validateFollowUp(value,x.capturedAt) ||
        (x.version < 24 && (!value.callbacks.empty() || !value.leads.empty()))) return false;
    if (value.id.empty() || v_.contains(value.id) ||
        !a_.contains(value.agencyId))
      return false;
    v_.emplace(value.id, std::move(value));
  }
  for (auto value : x.custody) {
    if (value.civilianId.empty() || c_.contains(value.civilianId) ||
        value.state < CustodyState::Contact || value.state > CustodyState::Released ||
        !o_.contains(value.officerId) || !i_.contains(value.incidentId))
      return false;
    c_.emplace(value.civilianId, std::move(value));
  }
  std::unordered_map<EntityId, std::unordered_set<EntityId>> episodes;
  for (const auto &prior : x.releasedEpisodes) {
    auto current = c_.find(prior.civilianId);
    if (x.version < 22 || current == c_.end() || prior.state != CustodyState::Released ||
        !o_.contains(prior.officerId) || !i_.contains(prior.incidentId) ||
        !prior.warrantId.empty() || !prior.reviewCaseId.empty() ||
        !prior.trafficArrestId.empty() || prior.updatedAt > current->second.updatedAt ||
        prior.incidentId == current->second.incidentId ||
        !episodes[prior.civilianId].insert(prior.incidentId).second)
      return false;
  }
  releasedEpisodes_ = x.releasedEpisodes;
  for (auto value : x.trafficStops) {
    if (value.civilianId.empty() || t_.contains(value.civilianId) ||
        !o_.contains(value.officerId) || value.vehicleId.empty())
      return false;
    auto &unit = o_.at(value.officerId);
    if (x.version < 6 && unit.state == UnitState::Available)
      unit.state = UnitState::TrafficStop;
    if (x.version < 11 && value.supervisorArrived && !value.ended) {
      // Older snapshots have no verified segment start. Resume with fresh accounts.
      auto &review = value.review.emplace();
      review.arrivedAt = value.updatedAt;
      review.id = "stop-review/" + std::to_string(value.updatedAt) + "/" + value.civilianId;
      review.originalOfficer = unit.id;
      if (unit.response)
        review.linkedIncident = unit.response->incidentId;
      review.clip = {{}, unit.id, 0, CameraView::ExchangeVisible};
      review.clip.requiresPlayback = true;
    }
    t_.emplace(value.civilianId, std::move(value));
  }
  for (auto value : x.knowledge) {
    if (!o_.contains(value.observerId) || value.subjectId.empty() ||
        value.claim.empty() || value.expiresAt < value.learnedAt)
      return false;
    k_[value.observerId].push_back(std::move(value));
  }
  for (auto value : x.radioHistory) {
    if (value.id.empty() || (!value.stolenAlert && !o_.contains(value.senderId)) ||
        !o_.contains(value.recipientId))
      return false;
    radio_.push_back(std::move(value));
  }
  for (auto value : x.apprehensions) {
    if ((x.version < 22 && (value.activeAttack || value.attackGeneration)) ||
        (value.activeAttack && (!value.attackGeneration || !value.immediateDanger ||
                                value.state != ApprehensionState::Commands)))
      return false;
    if (value.id.empty() || h_.contains(value.id) ||
        !o_.contains(value.officerId) || !i_.contains(value.incidentId))
      return false;
    h_.emplace(value.id, std::move(value));
  }
  for (auto value : x.identities) {
    if (value.actorId.empty() || identity_.contains(value.actorId) ||
        (!value.actualAgencyId.empty() && !a_.contains(value.actualAgencyId)) ||
        (!value.presentedAgencyId.empty() &&
         !a_.contains(value.presentedAgencyId)))
      return false;
    identity_.emplace(value.actorId, std::move(value));
  }
  for (auto value : x.vehicles) {
    if (value.agencyId.empty()) {
      if (value.emergencyCompatible || value.lightsEnabled || value.loudspeakerEnabled ||
          value.grapplerInstalled || value.siren != SirenMode::Off ||
          !addCivilianVehicle(value.id, value.assignedActorId))
        return false;
      continue;
    }
    if (value.id.empty() || vehicle_.contains(value.id) || !a_.contains(value.agencyId))
      return false;
    vehicle_.emplace(value.id, std::move(value));
  }
  for (auto value : x.grapplerSessions) {
    if (value.id.empty() || grappler_.contains(value.id) ||
        !vehicle_.contains(value.officerVehicleId) ||
        value.subjectVehicleId.empty() || !o_.contains(value.officerId) ||
        value.subjectId.empty() || !i_.contains(value.incidentId))
      return false;
    grappler_.emplace(value.id, std::move(value));
  }
  for (const auto &business : x.businesses)
    if (!addBusiness(business))
      return false;
  for (const auto &entry : x.referrals)
    if (!o_.contains(entry.officerId) || entry.reason < Misconduct::DutyNeglect ||
        entry.reason > Misconduct::SupervisorObservation)
      return false;
  referrals_ = x.referrals;
  recordings_ = x.recordings;
  audits_ = x.audits;
  history_ = x.stopHistory;
  patterns_ = x.patternReviews;
  trafficCases_ = x.trafficCases;
  if(x.version<21)
    for(const auto& [_,entry]:trafficCases_)if(entry.court)return false;
  balances_ = x.openingBalances;
  cameras_ = x.cityCameras;
  for (const auto &[_, call] : i_)
    if (!validateWork(call,x.capturedAt) || (x.version < 24 && (call.work || call.conflictingAlarmReport)) ||
        !validateVisit(call,x.capturedAt) || !validateCommunity(call,x.capturedAt) ||
        (x.version < 23 && (call.mediation || !call.welfare.empty() || call.search ||
                            call.kind == IncidentKind::WelfareCheck)))
      return false;
  if (!validatePatrol(x) || !validateRoadside(x) || !validateProcedures(x.capturedAt) || !validateService(x.capturedAt) || !validateProceedings(x.capturedAt)) return false;
  if (!validateHistory() || !validateRemedies() || !validatePayments() || !validateCameras() || !validateAlerts() || !validateFollows())
    return false;
  return validatePanicState() && validateReviews() && validateMedia() && validateDiscipline() && validateAudits();
}
bool Simulation::addAgency(Agency x) {
  const auto &d = x.policy.discipline;
  if (x.id.empty() || a_.contains(x.id) || x.policy.auditPercent>100 || !d.suspensionTicks ||
      !d.demoteAt || d.terminateAt < d.demoteAt)
    return false;
  x.policy.mutualAidPenalty = cl(x.policy.mutualAidPenalty);
  a_.emplace(x.id, std::move(x));
  return true;
}
bool Simulation::addOfficer(Officer x) {
  if (x.pedestrian || x.contactGeneration || x.state == UnitState::PedestrianStop ||
      x.patrol || x.proposal || x.legGeneration || !x.deferredReports.empty() || x.state == UnitState::Preparing ||
      x.state == UnitState::OnBreak) return false;
  if (x.id.empty() || o_.contains(x.id) || !a_.contains(x.agencyId) ||
      x.restricted() || x.resumeAfterRestriction || !x.discipline.empty() ||
      !x.layoffs.empty() || !x.coverSuspicion.empty() ||
      x.response || !x.awaitingRecovery.empty() || !x.distressId.empty() ||
      x.state == UnitState::TrafficStop || x.activity != DutyActivity::Patrol ||
      !x.recordingId.empty() || x.recordingSince || x.autoRecording ||
      !x.pursuitIncident.empty() || x.pursuitStarted || x.pursuitGeneration ||
      x.resumePatrolAt || x.rank < PoliceRank::Trainee || x.rank > PoliceRank::Chief ||
      bool(x.personality.idleInterval) != bool(x.personality.idleDuration))
    return false;
  auto &p = x.personality;
  if (!x.nextIdleAt)
    x.nextIdleAt = p.idleInterval;
  p.caution = cl(p.caution);
  p.assertiveness = cl(p.assertiveness);
  p.empathy = cl(p.empathy);
  p.negotiation = cl(p.negotiation);
  p.experience = cl(p.experience);
  o_.emplace(x.id, std::move(x));
  return true;
}
bool Simulation::addIdentity(IdentityProfile x) {
  if (x.actorId.empty() || identity_.contains(x.actorId) ||
      (!x.actualAgencyId.empty() && !a_.contains(x.actualAgencyId)) ||
      (!x.presentedAgencyId.empty() && !a_.contains(x.presentedAgencyId)))
    return false;
  identity_.emplace(x.actorId, std::move(x));
  return true;
}
bool Simulation::addVehicle(EmergencyVehicle x) {
  if (x.id.empty() || vehicle_.contains(x.id) || !a_.contains(x.agencyId))
    return false;
  x.equipmentCondition = cl(x.equipmentCondition);
  vehicle_.emplace(x.id, std::move(x));
  return true;
}
bool Simulation::setEmergencyLights(std::string_view actor,
                                    std::string_view vehicle, bool enabled,
                                    Tick now) {
  auto it = vehicle_.find(std::string(vehicle));
  if (enabled && o_.contains(std::string(actor))) {
    const auto &unit = o_.at(std::string(actor));
    if (unit.patrol && unit.patrol->vehicle == vehicle && !unit.patrol->lightsWorking)
      return false;
  }
  if (auto u=o_.find(std::string(actor)); u!=o_.end() && u->second.restricted())
    return false;
  if (it == vehicle_.end() || !it->second.emergencyCompatible ||
      it->second.equipmentCondition < .2)
    return false;
  auto identity = identity_.find(std::string(actor));
  bool authorized =
      (identity != identity_.end() && identity->second.credentialsValid &&
       identity->second.actualAgencyId == it->second.agencyId) ||
      (o_.contains(std::string(actor)) &&
       o_.at(std::string(actor)).agencyId == it->second.agencyId);
  if (!authorized)
    return false;
  it->second.lightsEnabled = enabled;
  emit({SimulationEventKind::EmergencyEquipmentChanged, now, std::string(actor),
        it->second.id, "lights changed"});
  return true;
}
bool Simulation::setSiren(std::string_view actor, std::string_view vehicle,
                          SirenMode mode, Tick now) {
  if (!setEmergencyLights(actor, vehicle, mode != SirenMode::Off, now))
    return false;
  auto it = vehicle_.find(std::string(vehicle));
  if (it == vehicle_.end())
    return false;
  it->second.siren = mode;
  emit({SimulationEventKind::EmergencyEquipmentChanged, now, std::string(actor),
        it->second.id, "siren changed"});
  return true;
}
bool Simulation::beginVehicleGrappler(VehicleGrapplerSession session) {
  if (session.id.empty() || grappler_.contains(session.id) ||
      !session.hostConfirmedSafe || !policy_.pursuit.permitVehicleGrapplers ||
      !vehicle_.contains(session.officerVehicleId) ||
      session.subjectVehicleId.empty() || !o_.contains(session.officerId) ||
      o_.at(session.officerId).restricted() ||
      session.subjectId.empty() || !i_.contains(session.incidentId))
    return false;
  const auto &vehicle = vehicle_.at(session.officerVehicleId);
  if (vehicle.immobilized || !vehicle.grapplerInstalled || !vehicle.grapplerOperational ||
      vehicle.equipmentCondition < .2 ||
      vehicle.agencyId != o_.at(session.officerId).agencyId ||
      (!vehicle.assignedActorId.empty() &&
       vehicle.assignedActorId != session.officerId))
    return false;
  auto &unit=o_.at(session.officerId);
  if (unit.pursuitIncident.empty()) {
    if (!beginPursuit({session.incidentId,session.officerId},session.updatedAt))
      return false;
  } else if (unit.pursuitIncident!=session.incidentId) return false;
  grappler_.emplace(session.id, std::move(session));
  return true;
}
std::optional<VehicleGrapplerDecision>
Simulation::updateVehicleGrappler(std::string_view id,
                                  VehicleGrapplerSignal signal, Tick now) {
  auto it = grappler_.find(std::string(id));
  if (it == grappler_.end())
    return std::nullopt;
  auto &session = it->second;
  session.updatedAt = now;
  VehicleGrapplerDecision decision;
  switch (signal) {
  case VehicleGrapplerSignal::AttachmentConfirmed:
    if (session.state != VehicleGrapplerState::Ready)
      return std::nullopt;
    session.state = VehicleGrapplerState::Attached;
    decision = {session.state, AnimationCue::VehicleContainment, true, false,
                false};
    break;
  case VehicleGrapplerSignal::RequestControlledExit:
    if (session.state != VehicleGrapplerState::Attached)
      return std::nullopt;
    session.state = VehicleGrapplerState::ExitRequested;
    decision = {session.state, AnimationCue::RequestVehicleExit, true, true,
                false};
    break;
  case VehicleGrapplerSignal::OccupantExited:
  case VehicleGrapplerSignal::OccupantEscapedOnFoot:
    if (session.state != VehicleGrapplerState::ExitRequested)
      return std::nullopt;
    session.state = VehicleGrapplerState::OccupantExited;
    decision = {session.state, AnimationCue::BeginFootPursuit, false, false,
                true};
    break;
  case VehicleGrapplerSignal::AttachmentReleased:
    session.state = VehicleGrapplerState::Released;
    decision = {session.state, AnimationCue::Observe, false, false, false};
    break;
  }
  emit({SimulationEventKind::VehicleGrapplerUpdated, now, session.id,
        session.subjectId, "vehicle grappler updated"});
  return decision;
}
RecognitionResult Simulation::recognize(const Officer &observer,
                                        const IdentityProfile &subject,
                                        double familiarity) const {
  double c = cl(familiarity) * .65 + observer.personality.experience * .2 +
             (subject.credentialsValid ? .05 : .15) +
             (subject.actualAgencyId == subject.presentedAgencyId ? 0 : .25);
  return {cl(c), c >= .7};
}
ComplianceDecision Simulation::evaluateCompliance(AuthorityContext x) const {
  double score = cl(x.perceivedAuthority) * .35 +
                 cl(x.actualAuthorization) * .3 + cl(x.trust) * .15 +
                 cl(x.emotionalStability) * .1 - cl(x.danger) * .1 -
                 cl(x.suspicion) * .2;
  if (score >= .65)
    return {ComplianceOutcome::Comply, score};
  if (score >= .4)
    return {ComplianceOutcome::Hesitate, score};
  return {x.danger > .6 ? ComplianceOutcome::SeekHelp
                        : ComplianceOutcome::Refuse,
          cl(score)};
}
bool Simulation::reportIncident(Incident x) {
  if (!x.duplicateOf.empty() || !x.anonymousConcern.empty() || x.locationVersion || x.locationAt) return false;
  if (x.work || x.conflictingAlarmReport || x.mediation || !x.welfare.empty() || x.search || x.kind == IncidentKind::MissingPerson ||
      (x.kind == IncidentKind::WelfareCheck && (!x.requiresPolice || x.state != IncidentState::Reported)))
    return false;
  if (x.road || !x.reliefAgency.empty() || !x.acceptedLead.empty() ||
      x.revision || x.revisedAt || x.reliefAt || !x.reliefFor.empty() ||
      !x.reliefBrief.empty() || !x.specialist.empty() ||
      (x.requiresLights && !x.requiresPolice)) return false;
  if (!x.careRequestedBy.empty() || !x.careAcceptedBy.empty() || x.careUpdatedAt)
    return false;
  if (x.follow || !x.flights.empty() || x.visit || x.kind == IncidentKind::WitnessVisit) return false;
  if (!x.warrantId.empty() || !x.reviewCaseId.empty()) {
    if (x.state!=IncidentState::Reported || !eligibleForWarrant(x,{}) ||
        !std::isfinite(x.position.x) || !std::isfinite(x.position.y))
      return false;
    for (const auto &[_, call] : i_)
      if (call.warrantId == x.warrantId)
        return false;
  }
  if (x.id.empty() || i_.contains(x.id) || x.severity < 1 || x.severity > 5 ||
      x.kind == IncidentKind::OfficerDown || x.kind == IncidentKind::OfficerDistress ||
      x.kind == IncidentKind::BusinessPanic || !x.panicSource.empty() ||
      x.verifiedFalseAlarm || x.queueAged || !x.reviews.empty() || !x.abandonedBy.empty() ||
      !x.assignedOfficerIds.empty() || !x.disabledUnitId.empty() ||
      !x.disabledVehicleId.empty() || x.waitingForCover || x.coverRequested ||
      !validSafety(x, o_))
    return false;
  const auto id = x.id;
  const auto at = x.reportedAt;
  i_.emplace(id, std::move(x));
  emit(
      {SimulationEventKind::IncidentReported, at, id, {}, "incident reported"});
  return true;
}
bool Simulation::openInvestigation(Investigation x) {
  if (x.proceedings || !x.exhibits.empty() || !x.leads.empty() || !x.callbacks.empty()) return false;
  if (x.id.empty() || v_.contains(x.id) || !a_.contains(x.agencyId) ||
      std::any_of(audits_.begin(), audits_.end(),
                  [&](const auto &a) { return a.id == x.id; }))
    return false;
  v_.emplace(x.id, std::move(x));
  return true;
}
bool Simulation::recordWitness(EntityId id, WitnessStatement s) {
  auto it = v_.find(id);
  if (it == v_.end() || s.witnessId.empty() || !std::isfinite(s.reliability))
    return false;
  auto &file=it->second;
  if (s.readback!=Readback::Pending || s.confirmedAt ||
      (s.observedAt && *s.observedAt>s.recordedAt)) return false;
  std::optional<std::size_t> prior;
  for (auto n=file.witnesses.size(); n>0; --n)
    if (file.witnesses[n-1].witnessId==s.witnessId) {prior=n-1;break;}
  if ((s.previous && s.previous!=prior) || (prior &&
      std::max(file.witnesses[*prior].recordedAt,file.witnesses[*prior].confirmedAt)>s.recordedAt))
    return false;
  s.previous=prior;
  s.reliability = cl(s.reliability);
  it->second.witnesses.push_back(s);
  double z = 0;
  // Keep only the latest version per speaker, then count each origin once.
  std::unordered_set<EntityId> sources, speakers;
  for (auto w = it->second.witnesses.rbegin(); w != it->second.witnesses.rend(); ++w)
    if (speakers.insert(w->witnessId).second &&
        sources.insert(w->originalSource.empty()?w->witnessId:w->originalSource).second)
      z += w->reliability;
  it->second.leadConfidence =
      cl((z + it->second.evidence.size()) /
         (sources.size() + it->second.evidence.size()));
  emit({SimulationEventKind::ReadbackRequested,s.recordedAt,id,s.witnessId,
        std::to_string(file.witnesses.size()-1)});
  if (s.observedAt && disputedTimeline(id))
    emit({SimulationEventKind::CorroborationRequested,s.recordedAt,id,{},"timeline disputed"});
  return true;
}
bool Simulation::addEvidence(EntityId id, std::string e, double r) {
  auto it = v_.find(id);
  if (it == v_.end() || e.empty())
    return false;
  it->second.evidence.push_back(std::move(e));
  it->second.leadConfidence = cl(it->second.leadConfidence + cl(r) * .15);
  return true;
}
bool Simulation::recordEncounter(EncounterMemory m) {
  if (!o_.contains(m.officerId) || m.civilianId.empty() || !std::isfinite(m.trustDelta))
    return false;
  m.trustDelta = std::clamp(m.trustDelta, -1., 1.);
  p_.saveEncounter(m);
  if(memoryBranch_)memoryBranch_->push_back(m);
  else if(legacyCutoff_ && m.recordedAt>*legacyCutoff_)newMemories_.push_back(m);
  return true;
}
std::vector<EncounterMemory> Simulation::memoriesFor(std::string_view x,
                                                     std::string_view y) const {
  std::vector<EncounterMemory> result;
  if(!memoryBranch_){
    result=p_.encountersFor(x,y);
    if(legacyCutoff_)std::erase_if(result,[&](const auto &m){return m.recordedAt>*legacyCutoff_;});
  }
  for(const auto &m:memoryBranch_?*memoryBranch_:newMemories_)
    if(m.officerId==x&&m.civilianId==y)result.push_back(m);
  return result;
}
void Simulation::setPolicy(Policy x) {
  x.reasonableSuspicion = cl(x.reasonableSuspicion);
  x.probableCause = std::max(x.reasonableSuspicion, cl(x.probableCause));
  x.confidenceDecayPerTick = cl(x.confidenceDecayPerTick);
  policy_ = x;
}
bool Simulation::shareKnowledge(KnowledgeRecord x) {
  if (!o_.contains(x.observerId) || x.subjectId.empty() || x.claim.empty() ||
      x.expiresAt < x.learnedAt)
    return false;
  x.confidence = cl(x.confidence);
  k_[x.observerId].push_back(x);
  trace_.push_back(
      {x.learnedAt, x.observerId, "knowledge received", x.claim, x.confidence});
  emit({SimulationEventKind::KnowledgeShared, x.learnedAt, x.observerId,
        x.subjectId, x.claim});
  return true;
}
std::vector<KnowledgeRecord> Simulation::knowledgeFor(std::string_view observer,
                                                      std::string_view subject,
                                                      Tick now) const {
  std::vector<KnowledgeRecord> r;
  auto it = k_.find(std::string(observer));
  if (it == k_.end())
    return r;
  for (auto x : it->second)
    if (x.subjectId == subject && x.learnedAt <= now && now <= x.expiresAt) {
      x.confidence = cl(x.confidence -
                        (now - x.learnedAt) * policy_.confidenceDecayPerTick);
      r.push_back(std::move(x));
    }
  return r;
}
ThreatAssessment Simulation::assessThreat(std::string_view observer,
                                          std::string_view subject,
                                          Tick now) const {
  auto facts = knowledgeFor(observer, subject, now);
  std::erase_if(facts, [](const auto &f){return f.source==KnowledgeSource::PlateSighting ||
                                               f.source==KnowledgeSource::WitnessInterview;});
  double total = 0;
  for (auto &f : facts)
    total += f.confidence;
  double score = facts.empty() ? 0 : cl(total / facts.size());
  LegalThreshold level = score >= 1 ? LegalThreshold::Confirmed
                         : score >= policy_.probableCause
                             ? LegalThreshold::ProbableCause
                         : score >= policy_.reasonableSuspicion
                             ? LegalThreshold::ReasonableSuspicion
                         : score > 0 ? LegalThreshold::Suspicion
                                     : LegalThreshold::None;
  return {score, level, level == LegalThreshold::Confirmed};
}
bool Simulation::allows(LegalThreshold have, LegalThreshold need) const {
  return static_cast<int>(have) >= static_cast<int>(need);
}
bool Simulation::shouldUpdate(SimulationLod lod, Tick now) const {
  switch (lod) {
  case SimulationLod::Full:
    return true;
  case SimulationLod::Reduced:
    return now % 4 == 0;
  case SimulationLod::Abstract:
    return now % 30 == 0;
  case SimulationLod::Statistical:
    return now % 300 == 0;
  }
  return false;
}
bool Simulation::transmitRadio(RadioTransmission x) {
  if (!x.distressIncident.empty() || x.stolenAlert || x.id.starts_with("alpr/"))
    return false; // Reserved for the dispatch broadcast.
  if (x.id.empty() || !o_.contains(x.senderId) || !o_.contains(x.recipientId) ||
      o_.at(x.senderId).restricted() || o_.at(x.recipientId).restricted() ||
      x.message.empty() || !std::isfinite(x.signalQuality) ||
      (!x.statusForIncident.empty() &&
       std::any_of(radio_.begin(), radio_.end(), [&](const auto &r){ return r.id == x.id; })))
    return false;
  x.signalQuality = cl(x.signalQuality);
  x.confidence = cl(x.confidence);
  if (x.signalQuality < .25)
    x.status = TransmissionStatus::Interfered;
  else {
    x.status = TransmissionStatus::Delivered;
    if (!x.subjectId.empty() && !x.claim.empty())
      shareKnowledge({x.recipientId, x.subjectId, KnowledgeSource::Dispatch,
                      x.claim, x.confidence * x.signalQuality, x.sentAt,
                      x.sentAt + 600});
  }
  radio_.push_back(x);
  if (x.status == TransmissionStatus::Delivered && !x.statusForIncident.empty())
    confirmStatus(x.statusForIncident, x.senderId, x.recipientId, x.sentAt);
  emit({SimulationEventKind::RadioTransmitted, x.sentAt, x.senderId,
        x.recipientId, x.message});
  return true;
}
bool Simulation::beginApprehension(HighRiskEncounter x) {
  if (x.activeAttack || x.attackGeneration || attendingCourt(x.officerId))
    return false;
  if (x.id.empty() || h_.contains(x.id) || !o_.contains(x.officerId) ||
      o_.at(x.officerId).restricted() ||
      x.subjectId.empty() || !i_.contains(x.incidentId) ||
      x.offenseSeverity < 1 || x.offenseSeverity > 5)
    return false;
  if (x.state!=ApprehensionState::Resolved)
    ensureCamera(o_.at(x.officerId),x.updatedAt);
  h_.emplace(x.id, std::move(x));
  return true;
}
std::optional<ResponseDecision>
Simulation::updateApprehension(std::string_view id, ComplianceSignal signal,
                               bool immediateDanger, Tick now) {
  // Compatibility overload: an unqualified danger report cannot authorize
  // defensive fire. Hosts must explicitly report an attack on an officer.
  return updateApprehension(id, signal, {false, immediateDanger}, now);
}
std::optional<ResponseDecision>
Simulation::updateApprehension(std::string_view id, ComplianceSignal signal,
                               EncounterThreat threat, Tick now) {
  auto it = h_.find(std::string(id));
  if ((threat.observedAt && *threat.observedAt != now) ||
      it == h_.end() || it->second.state == ApprehensionState::Resolved ||
      now < it->second.updatedAt)
    return std::nullopt;
  auto &x = it->second;
  x.compliance = signal;
  x.immediateDanger = threat.officerAttacked || threat.activeThreatToOthers;
  if (threat.officerAttacked && !x.activeAttack)
    ++x.attackGeneration;
  x.activeAttack = threat.officerAttacked;
  x.updatedAt = now;
  ResponseDecision d;
  if (threat.officerAttacked) {
    x.state = ApprehensionState::Commands;
    d = {ResponseState::DefensiveLethal, AnimationCue::EmergencyResponse, true,
         true};
  } else if (threat.activeThreatToOthers) {
    x.state = ApprehensionState::Commands;
    d = {ResponseState::ArmedContainment, AnimationCue::EmergencyResponse, true,
         false};
  } else if (signal == ComplianceSignal::Surrendering) {
    if (x.state != ApprehensionState::Restraint)
      x.state = ApprehensionState::ControlledExit;
    d = {x.state == ApprehensionState::Restraint
             ? ResponseState::PhysicalRestraint
             : ResponseState::VerbalDirection,
         x.state == ApprehensionState::Restraint ? AnimationCue::ApproachVehicle
                                                 : AnimationCue::IssueCommands,
         false};
  } else if (signal == ComplianceSignal::Resisting) {
    x.state = ApprehensionState::ComplianceAssessment;
    d = {ResponseState::ProtectiveReadiness, AnimationCue::SeekCover, false};
  } else {
    x.state = ApprehensionState::Commands;
    d = {ResponseState::VerbalDirection, AnimationCue::IssueCommands, false};
  }
  emit({SimulationEventKind::ApprehensionUpdated, now, x.id, x.subjectId,
        "compliance updated"});
  return d;
}
bool Simulation::confirmApprehensionExit(const EntityId &id, Tick now) {
  auto it = h_.find(id);
  if (it == h_.end() || it->second.state != ApprehensionState::ControlledExit ||
      it->second.updatedAt > now || it->second.immediateDanger ||
      it->second.compliance != ComplianceSignal::Surrendering)
    return false;
  auto &x = it->second;
  x.state = ApprehensionState::Restraint;
  x.updatedAt = now;
  emit({SimulationEventKind::ApprehensionUpdated, now, id, x.subjectId,
        "exit confirmed, awaiting restraint confirmation"});
  return true;
}
PursuitDecision Simulation::planPursuit(const PursuitContext &context) const {
  PursuitDecision decision;
  const bool extremeFlight =
      context.vehicleCannotBeSafelyStopped && context.activeThreatToOthers;
  if (!extremeFlight) {
    decision.action = context.supervisorAvailable
                          ? PursuitAction::RequestSupervisor
                          : PursuitAction::Follow;
    decision.rationale = "Tracking and coordination remain preferred.";
    return decision;
  }

  // Pick between high-level alternatives rather than selecting the same tool
  // in every pursuit. The host supplies a replay-stable variety seed.
  const auto choice =
      context.variationSeed % (context.supervisorAvailable ? 3U : 2U);
  if (context.supervisorAvailable && choice == 0U) {
    decision.action = PursuitAction::RequestSupervisor;
    decision.rationale = "Supervisor review selected for this escalation.";
  } else if (policy_.pursuit.permitSpikeStrips &&
             context.safeDeploymentWindow && choice == 1U) {
    decision.action = PursuitAction::DeploySpikeStrip;
    decision.spikeStripAuthorized = true;
    decision.rationale =
        "A limited intervention is available in a safe window.";
  } else {
    decision.action = PursuitAction::CoordinateContainment;
    decision.rationale =
        "Containment selected instead of a vehicle intervention.";
  }

  // Disabled by default and never enabled merely because a vehicle is fleeing.
  decision.tireTargetingAuthorized = policy_.pursuit.permitTireTargeting &&
                                     extremeFlight &&
                                     context.safeDeploymentWindow;
  return decision;
}
std::optional<Incident> Simulation::reportTrafficObservation(EntityId id,
                                                             Position p,
                                                             TrafficViolation x,
                                                             Tick t) const {
  unsigned s = 1;
  bool med = false;
  if (x == TrafficViolation::RedLight)
    s = 2;
  if (x == TrafficViolation::RecklessDriving)
    s = 3;
  if (x == TrafficViolation::DUI)
    s = 4;
  if (x == TrafficViolation::Collision) {
    s = 4;
    med = true;
  }
  return Incident{std::move(id),
                  IncidentKind::TrafficViolation,
                  p,
                  s,
                  t,
                  IncidentState::Reported,
                  true,
                  false,
                  med};
}
std::vector<DispatchAssignment> Simulation::dispatch(Tick now) {
  const auto expired = expireOffers(now);
  expireContacts(now);
  std::unordered_set<EntityId> inCourt;
  for(const auto &[_,f]:v_)if(f.proceedings&&f.state!=IncidentState::Resolved)
    for(const auto &a:f.proceedings->appearances)
      if(a.role==AppearanceRole::Officer&&a.attended&&!a.released)inCourt.insert(a.person);
  for (const auto &[_, c] : trafficCases_)
    if (reservesOfficer(c))
      inCourt.insert(c.officerId);
  expireFollows(now);
  std::vector<DispatchAssignment> r;
  std::unordered_map<EntityId, TrafficStop *> stops;
  for (auto &[_, stop] : t_)
    if (!stop.ended)
      stops.emplace(stop.officerId, &stop);
  std::vector<Incident *> queue;
  for (auto &[_, call] : i_)
    if (call.duplicateOf.empty() && call.state != IncidentState::Resolved && call.reportedAt <= now)
      queue.push_back(&call);
  std::sort(queue.begin(), queue.end(), [](const Incident *a, const Incident *b) {
    if (a->severity != b->severity) return a->severity > b->severity;
    if ((a->kind == IncidentKind::OfficerDown) != (b->kind == IncidentKind::OfficerDown))
      return a->kind == IncidentKind::OfficerDown;
    if ((a->kind == IncidentKind::OfficerDistress) != (b->kind == IncidentKind::OfficerDistress))
      return a->kind == IncidentKind::OfficerDistress;
    if (a->reportedAt != b->reportedAt) return a->reportedAt < b->reportedAt;
    return a->id < b->id;
  });
  for (auto *call : queue) {
    auto &in = *call;
    if (in.acknowledgmentWindow > std::numeric_limits<Tick>::max() - now)
      continue;
    if (in.state == IncidentState::Resolved)
      continue;
    const auto &id = in.id;
    // Fill command first, then release any open backup slot independently.
    // A lone supervisor can lead, but cannot also count as backup.
    const bool down = in.kind == IncidentKind::OfficerDown;
    struct Slot { Service service; bool command = false, specialist = false; };
    for (const auto [service, command, specialist] :
         {Slot{Service::Police, true}, Slot{Service::Police}, Slot{Service::Police,false,true}, Slot{Service::Fire},
          Slot{Service::Medical}, Slot{Service::Towing}}) {
      if ((command && !down) || (specialist && in.specialist.empty()) || !match(in, service))
        continue;
      auto qualifies = [&](const Officer &unit) {
        return std::find(unit.qualifications.begin(),unit.qualifications.end(),
                         in.specialist) != unit.qualifications.end();
      };
      if (specialist && std::any_of(in.assignedOfficerIds.begin(), in.assignedOfficerIds.end(),
          [&](const auto &key) {
            const auto &unit = o_.at(key);
            return a_.at(unit.agencyId).service == Service::Police && qualifies(unit);
          })) continue;
      unsigned covered = 0;
      bool hasSupervisor = false;
      unsigned overdue = 0;
      for (auto &assigned : in.assignedOfficerIds)
        if (a_.at(o_.at(assigned).agencyId).service == service) {
          ++covered;
          hasSupervisor |= o_.at(assigned).canSupervise();
          overdue += o_.at(assigned).response->check.overdue;
        }
      const bool pair = service == Service::Police &&
                        (in.safety.requirePair || in.coverRequested || overdue);
      // Two silent partners cannot verify one another. Request one reachable
      // responder beyond the silent group, even on an already paired call.
      if (command && hasSupervisor)
        continue;
      const bool distress = in.kind == IncidentKind::OfficerDistress && service == Service::Police;
      const bool flight = in.follow && std::any_of(in.flights.begin(), in.flights.end(),
          [](const auto &f) { return f.state == FlightState::Reported || f.state == FlightState::Pursuing; });
      unsigned required = specialist ? covered + 1 : flight ? 3u : command ? covered + 1 :
          std::max(pair || distress || (down && service == Service::Police && hasSupervisor)
                     ? 2u : 1u, overdue + 1);
      if (!specialist && service == Service::Police && !in.reliefFor.empty()) {
        ++required;
        const bool hasRelief = std::any_of(in.assignedOfficerIds.begin(),in.assignedOfficerIds.end(),
            [&](const auto &key) {
              return key != in.reliefFor && o_.at(key).agencyId == in.reliefAgency;
            });
        if (!hasRelief) required = std::max(required,covered+1);
      }
      if (covered >= required)
        continue;
      auto count = required - covered;
      struct Candidate {
        Officer *unit{};
        double score{}, travelCost{};
        bool mutualAid{};
        TrafficStop *stop{};
      };
      // A split response can require a third patrol officer.
      std::vector<Candidate> candidates(count);
      for (auto &[_, u] : o_) {
        if (!u.unavailableFor.empty() || (u.draft && u.draft->updated>now) ||
            inCourt.contains(u.id) || (specialist && !qualifies(u)) ||
            (!in.reliefFor.empty() && !specialist && service == Service::Police &&
             u.agencyId != in.reliefAgency) ||
            (service == Service::Police && in.requiresLights && !hasWorkingLights(u)) ||
            (u.patrol && now < u.patrol->updatedAt)) continue;
        if (!expired.empty() && std::binary_search(expired.begin(), expired.end(),
                                                   std::pair{id, u.id}))
          continue;
        if ((in.visit && (u.agencyId != v_.at(in.visit->investigation).agencyId ||
                          u.id == in.visit->witness || cameraNeeded(u) || u.restricted())) ||
            (in.follow && (!u.hasVehicle || cameraNeeded(u))) ||
            !u.distressId.empty() || !u.pursuitIncident.empty() ||
            std::find(in.abandonedBy.begin(),in.abandonedBy.end(),u.id)!=in.abandonedBy.end() ||
            (!in.warrantId.empty() && !eligibleForWarrant(in,u.id)) ||
            (command && !u.canSupervise()) ||
            (u.activity == DutyActivity::NeglectingDuty && now < u.resumePatrolAt &&
             in.severity < 4) ||
            (in.safety.interval && (u.id == in.safety.radioRecipient ||
                                    u.id == in.safety.fallbackRecipient)) ||
            (service == Service::Towing && !u.hasVehicle))
          continue;
        auto ag = a_.find(u.agencyId);
        if (ag == a_.end() || ag->second.service != service)
          continue;
        TrafficStop *stop = nullptr;
        if (auto found = stops.find(u.id); found != stops.end()) {
          if (in.acknowledgmentWindow) continue; // Do not end a stop on an unaccepted offer.
          stop = found->second;
          if (in.severity < ag->second.policy.stopDiversionSeverity ||
              !canDivert(*stop, u, now))
            continue;
        } else if (u.state != UnitState::Available &&
                   !(u.state == UnitState::OnBreak && u.patrol &&
                     (now >= u.patrol->breakUntil || in.severity >= u.patrol->recallSeverity)))
          continue;
        bool local = ag->second.jurisdiction.contains(in.position);
        if (!local && !ag->second.policy.permitsMutualAid)
          continue;
        std::optional<double> cost = routeCost_ ? routeCost_(u, in, now)
                                               : distance(u.position, in.position);
        if (!cost || !std::isfinite(*cost) || *cost < 0)
          continue;
        double q = in.severity * 20 + u.personality.experience * 10 - *cost -
                   (local ? 0 : ag->second.policy.mutualAidPenalty * 20);
        Candidate candidate{&u, q, *cost, !local, stop};
        for (unsigned j = 0; j < count; ++j) {
          const auto &current = candidates[j];
          const bool preferFree = !distress && !down && bool(candidate.stop) != bool(current.stop);
          if (!current.unit || (preferFree ? !candidate.stop :
              candidate.score > current.score ||
              (candidate.score == current.score && candidate.unit->id < current.unit->id)))
            std::swap(candidates[j], candidate);
          if (!candidate.unit)
            break;
        }
      }
      // Send a lone responder immediately. Keep seeking a second unit.
      if ((distress || flight) && count == 2 && !candidates[1].unit && candidates[0].unit)
        count = 1;
      if (!candidates[count - 1].unit) {
        if (pair && !specialist && !in.waitingForCover) {
          in.waitingForCover = true;
          emit({SimulationEventKind::CoverUnavailable, now, id, {}, "waiting for a second unit"});
        }
        continue;
      }
      for (unsigned j = 0; j < count; ++j) {
        const auto &choice = candidates[j];
        auto &best = *choice.unit;
        if (choice.stop) {
          finishStop(*choice.stop, now, id);
          stops.erase(best.id);
        }
        if (best.state == UnitState::OnBreak) resumeBreak(best, now);
        pauseBeat(best);
        ++best.movementGeneration;
        if(best.draft && best.draft->state==DraftState::Editing){
          best.draft->state=DraftState::Paused;
          best.draft->updated=now;
          ++best.draft->generation;
          emit({SimulationEventKind::DraftPaused,now,best.draft->incident,best.id,id});
        }
        best.proposal.reset();
        best.state = UnitState::Assigned;
        best.activity = DutyActivity::Patrol;
        best.resumePatrolAt = 0;
        best.response = ResponseProgress{id, ResponsePhase::EnRoute, now};
        best.response->locationVersion=in.locationVersion;
        best.response->destination=in.position;
        if (in.acknowledgmentWindow)
          best.response->offerDeadline = now + in.acknowledgmentWindow;
        in.state = IncidentState::Active;
        in.assignedOfficerIds.push_back(best.id);
        r.push_back({id, best.id, choice.score, choice.mutualAid, choice.travelCost,
                     best.response->offerDeadline});
      }
      if (pair && !specialist) {
        in.waitingForCover = false;
        emit({SimulationEventKind::CoverAssigned, now, id, candidates[count-1].unit->id,
              overdue ? "welfare response assigned" :
              flight ? "additional unit for foot pursuit" : "second unit assigned"});
      }
    }
  }
  for (const auto &assignment : r)
    emit({assignment.offerDeadline ? SimulationEventKind::AssignmentOffered
                                   : SimulationEventKind::DispatchAssigned, now, assignment.incidentId,
          assignment.officerId, assignment.mutualAid ? "mutual aid" : "local response"});
  return r;
}
ResponsePlan Simulation::planResponse(const Incident &in,
                                      const Officer &u) const {
  auto &p = u.personality;
  return {p.empathy + p.negotiation >= p.assertiveness,
          in.hasHostages || (in.severity >= 4 && p.negotiation < .6),
          in.requiresMedical || in.hasHostages,
          in.severity >= 4 && p.caution >= .4};
}
DetectionResult
Simulation::assessDetection(const Officer &u,
                            const DetectionObservation &x) const {
  double s = cl(x.visibility * .35 + x.noise * .2 + x.proximity * .2 +
                x.priorSuspicion * .25 + (x.restrictedArea ? .2 : 0) +
                (x.hostileAct ? .6 : 0) + u.personality.experience * .05);
  SuspicionLevel l = SuspicionLevel::Unaware;
  AnimationCue q = AnimationCue::Observe;
  if (s >= .15) {
    l = SuspicionLevel::Curious;
  }
  if (s >= .35) {
    l = SuspicionLevel::Observed;
    q = AnimationCue::Observe;
  }
  if (s >= .55) {
    l = SuspicionLevel::Investigating;
    q = AnimationCue::ApproachVehicle;
  }
  if (s >= .75) {
    l = SuspicionLevel::Detaining;
    q = AnimationCue::IssueCommands;
  }
  if (x.hostileAct) {
    l = SuspicionLevel::Emergency;
    q = AnimationCue::EmergencyResponse;
  }
  return {s, l, q};
}
PlateCheckResult Simulation::checkPlate(const VehicleObservation &x) const {
  return {x.plateVisible, x.plateVisible && x.plateFlagged,
          x.plateVisible ? AnimationCue::RunPlate : AnimationCue::Observe};
}
TrafficEnforcementDecision
Simulation::assessTrafficViolation(const Officer &,
                                   const VehicleObservation &x) const {
  TrafficEnforcementDecision d;
  const double excess = std::max(0., x.speedKph - x.postedLimitKph);
  d.runPlate =
      x.plateVisible && (excess > 0 || x.cutOffOfficer || x.unsafeManeuver || x.plateFlagged);
  d.severity = excess >= 30 || x.unsafeManeuver ? 3
               : excess > 0 || x.cutOffOfficer  ? 2
                                                : 0;
  d.initiateStop = d.severity > 0;
  d.followVehicle = d.initiateStop || (x.plateVisible && x.plateFlagged);
  if (d.runPlate) {
    d.cues.push_back(AnimationCue::UseMobileDataTerminal);
    d.cues.push_back(AnimationCue::RunPlate);
  }
  if (d.followVehicle)
    d.cues.push_back(AnimationCue::FollowVehicle);
  if (d.initiateStop) {
    d.cues.push_back(AnimationCue::PositionForStop);
    d.cues.push_back(AnimationCue::ActivateEmergencyLights);
  }
  return d;
}
bool Simulation::startTrafficStop(TrafficStop x) {
  return startTrafficStop(std::move(x), false);
}
bool Simulation::startTrafficStop(TrafficStop x, bool deferDocuments) {
  for (const auto &[_, call] : i_)
    if (call.follow && (call.follow->vehicle == x.vehicleId ||
        call.follow->driver == x.civilianId ||
        (o_.contains(x.officerId) && o_.at(x.officerId).response &&
         o_.at(x.officerId).response->incidentId == call.id)))
      return false;
  if (!canStartStop(x))
    return false;
  activateStop(std::move(x),deferDocuments);
  return true;
}
bool Simulation::canStartStop(const TrafficStop &x) const {
  if (x.roadside.source && !x.roadside.source->validAt(x.updatedAt)) return false;
  if (x.roadside.warningAt || x.roadside.pullOver || x.roadside.checks) return false;
  if (attendingCourt(x.officerId)) return false;
  if (x.civilianId.empty() || !o_.contains(x.officerId) || x.vehicleId.empty() ||
      x.ended || x.review || !x.trafficCaseIds.empty() ||
      x.civilianId == x.officerId || x.statedReason.size() > 4096 ||
      x.supervisorRequested || x.supervisorArrived ||
      !x.supervisorId.empty() || !x.divertedTo.empty())
    return false;
  auto &unit = o_.at(x.officerId);
  if ((unit.response && (unit.response->offerDeadline ||
                         i_.at(unit.response->incidentId).visit)) ||
      a_.at(unit.agencyId).service != Service::Police || !unit.distressId.empty() ||
      (unit.state != UnitState::Available && !unit.response) ||
      (unit.response && unit.response->updatedAt > x.updatedAt))
    return false;
  for (const auto &[_, prior] : t_)
    if ((!prior.ended && prior.officerId == x.officerId) ||
        (prior.civilianId == x.civilianId && (!prior.ended || prior.updatedAt > x.updatedAt)))
      return false;
  return true;
}
void Simulation::activateStop(TrafficStop x, bool deferDocuments) {
  auto &unit = o_.at(x.officerId);
  if (!unit.response)
    unit.state = UnitState::TrafficStop;
  pauseBeat(unit);
  unit.activity = DutyActivity::Patrol;
  unit.resumePatrolAt = 0;
  x.documents = deferDocuments ? DocumentStatus::NotRequested : DocumentStatus::Requested;
  x.startedAt = x.updatedAt;
  t_.insert_or_assign(x.civilianId, x);
  ensureCamera(unit,x.updatedAt);
  t_.at(x.civilianId).initialRecording = unit.recordingId;
  emit({SimulationEventKind::TrafficStopStarted, x.updatedAt, x.civilianId, x.officerId, x.vehicleId});
  if (deferDocuments) return;
  const char *line = "May I see your license and registration, please?";
  if (!x.safeToRelease || unit.personality.demeanor == Demeanor::Serious)
    line = "License and registration, please.";
  else if (unit.personality.demeanor == Demeanor::Humorous)
    line = "I'll keep the paperwork shorter than the traffic. License and registration, please?";
  else if (unit.personality.demeanor == Demeanor::Friendly)
    line = "Hi there. When you're ready, may I see your license and registration?";
  emit({SimulationEventKind::OfficerDialogue, x.updatedAt, unit.id, x.civilianId, line});
}
bool Simulation::requestStopDocuments(const EntityId& driver,const EntityId& lead,Tick now){
  auto it=t_.find(driver);
  if(it==t_.end()||it->second.ended||it->second.officerId!=lead||it->second.updatedAt>now)return false;
  if(auto& response=o_.at(lead).response;response&&i_.at(response->incidentId).follow)return false;
  it->second.documents=DocumentStatus::Requested;
  it->second.roadside.checks.reset();
  it->second.updatedAt=now;
  return true;
}
bool Simulation::submitDocuments(std::string_view id, DocumentStatus d,
                                 Tick now) {
  auto it = t_.find(std::string(id));
  if (it == t_.end() || it->second.ended || now < it->second.updatedAt ||
      d < DocumentStatus::Presented || d > DocumentStatus::Invalid)
    return false;
  it->second.documents = d;
  it->second.safeToRelease = false;
  it->second.updatedAt = now;
  return true;
}
std::optional<EntityId> Simulation::requestSupervisor(std::string_view id,
                                                      Tick now) {
  auto it = t_.find(std::string(id));
  if (it == t_.end() || it->second.ended || !it->second.supervisorId.empty() ||
      now < it->second.updatedAt)
    return std::nullopt;
  const Officer &base = o_.at(it->second.officerId);
  auto &stop = it->second;
  if (!stop.supervisorRequested) {
    stop.supervisorRequested = true;
    stop.updatedAt = now;
    emit({SimulationEventKind::SupervisorRequested, now, stop.civilianId,
          base.id, "Driver requested a supervisor"});
  }
  Incident destination{"stop/" + stop.civilianId, IncidentKind::TrafficViolation,
                       base.position, 1, stop.updatedAt};
  Officer *best = nullptr;
  double score = -1e99;
  for (auto &[_, candidate] : o_)
    if (candidate.id != stop.civilianId &&
        candidate.agencyId == base.agencyId && candidate.distressId.empty() && candidate.pursuitIncident.empty() &&
        candidate.canSupervise() && candidate.rank > base.rank &&
        candidate.activity != DutyActivity::NeglectingDuty &&
        candidate.state == UnitState::Available && !attendingCourt(candidate.id) &&
        !cameraNeeded(candidate)) {
      std::optional<double> cost = routeCost_ ? routeCost_(candidate, destination, now)
                                             : distance(candidate.position, base.position);
      if (!cost || !std::isfinite(*cost) || *cost < 0)
        continue;
      const auto &p = candidate.personality;
      double s = 10 * p.experience + 8 * p.negotiation + 4 * p.empathy - *cost;
      if (s > score || (best && s == score && candidate.id < best->id)) {
        score = s;
        best = &candidate;
      }
    }
  if (!best)
    return std::nullopt;
  best->state = UnitState::Assigned;
  pauseBeat(*best);
  best->activity = DutyActivity::Patrol;
  best->resumePatrolAt = 0;
  it->second.supervisorId = best->id;
  it->second.updatedAt = now;
  emit({SimulationEventKind::TrafficSupervisorAssigned, now, it->first, best->id, "En route"});
  return best->id;
}
bool Simulation::arriveTrafficSupervisor(const EntityId &driver,
                                         const EntityId &unit, Tick now) {
  auto it = t_.find(driver);
  if (it == t_.end() || unit.empty() || it->second.ended ||
      it->second.supervisorId != unit || it->second.supervisorArrived ||
      now < it->second.updatedAt)
    return false;
  auto &stop = it->second;
  auto &sup = o_.at(unit);
  const auto &lead = o_.at(stop.officerId);
  if (sup.state != UnitState::Assigned || sup.response || !sup.canSupervise() ||
      sup.rank <= lead.rank || !sup.distressId.empty())
    return false;
  stop.supervisorArrived = true;
  stop.updatedAt = now;
  auto &review = stop.review.emplace();
  review.id = "stop-review/" + std::to_string(now) + "/" + driver;
  review.originalOfficer = lead.id;
  review.arrivedAt = now;
  if (lead.response)
    review.linkedIncident = lead.response->incidentId;
  review.clip = {stop.initialRecording, lead.id, stop.startedAt, CameraView::ExchangeVisible};
  review.clip.requiresPlayback = true;
  sup.position = lead.position;
  ensureCamera(sup, now);
  emit({SimulationEventKind::TrafficSupervisorArrived, now, driver, unit, {}});
  emit({SimulationEventKind::OfficerDialogue, now, unit, driver,
        "I'm the supervisor you requested. What would you like me to review?"});
  return true;
}
bool Simulation::beginCustody(CustodyRecord x) {
  const auto officer = o_.find(x.officerId);
  const auto call = i_.find(x.incidentId);
  if (officer == o_.end() || call == i_.end() ||
      x.updatedAt < call->second.reportedAt ||
      call->second.state == IncidentState::Resolved ||
      x.state != CustodyState::Contact)
    return false;
  const auto &unit = officer->second;
  const auto &agency = a_.at(unit.agencyId);
  if (agency.service != Service::Police || agency.policy.requireReviewedCustody ||
      unit.state == UnitState::OnBreak || unit.state == UnitState::Preparing || unit.pedestrian ||
      attendingCourt(unit.id) ||
      unit.state == UnitState::OffDuty || unit.state == UnitState::OutOfService ||
      !unit.distressId.empty() ||
      (!unit.pursuitIncident.empty() && unit.pursuitIncident != x.incidentId) ||
      (unit.response && (unit.response->incidentId != x.incidentId ||
                         unit.response->updatedAt > x.updatedAt ||
                         unit.response->phase != ResponsePhase::OnScene)))
    return false;
  return importCustody(std::move(x));
}
bool Simulation::importCustody(CustodyRecord x) {
  if (x.procedure || x.state < CustodyState::Contact || x.state > CustodyState::Released)
    return false;
  if (x.civilianId.empty() || o_.contains(x.civilianId) ||
      !x.warrantId.empty() || !x.reviewCaseId.empty() || !x.trafficArrestId.empty() ||
      !o_.contains(x.officerId) || o_.at(x.officerId).restricted() || !i_.contains(x.incidentId))
    return false;
  if (auto it = c_.find(x.civilianId); it != c_.end()) {
    const auto &prior = it->second;
    if (prior.procedure && !prior.procedure->reviewer.empty() && prior.procedure->disposition.empty())
      return false;
    if (prior.state != CustodyState::Released || !prior.warrantId.empty() ||
        !prior.reviewCaseId.empty() ||
        prior.updatedAt > x.updatedAt || prior.incidentId == x.incidentId)
      return false;
    for (const auto &episode : releasedEpisodes_)
      if (episode.civilianId == x.civilianId && episode.incidentId == x.incidentId)
        return false;
    for (const auto &[_, entry] : trafficCases_)
      if (entry.driverId == x.civilianId && entry.archivedCustody &&
          entry.custodyIncident == x.incidentId)
        return false;
    if (prior.trafficArrestId.empty())
      releasedEpisodes_.push_back(prior);
    else
      trafficCases_.at(prior.trafficArrestId).archivedCustody = prior;
  }
  if (x.state!=CustodyState::Released && x.state!=CustodyState::Booked)
    ensureCamera(o_.at(x.officerId),x.updatedAt);
  c_.insert_or_assign(x.civilianId, std::move(x));
  return true;
}
bool Simulation::transitionCustody(std::string_view id, CustodyState n,
                                   Tick t) {
  auto it = c_.find(std::string(id));
  if (it == c_.end())
    return false;
  auto f = it->second.state;
  if (t < it->second.updatedAt)
    return false;
  bool ok = (f == CustodyState::Contact &&
             (n == CustodyState::Negotiating ||
              n == CustodyState::Surrendered || n == CustodyState::Released)) ||
            (f == CustodyState::Negotiating &&
             (n == CustodyState::Surrendered || n == CustodyState::Released)) ||
            (f == CustodyState::Surrendered && n == CustodyState::Detained) ||
            (f == CustodyState::Detained && (n == CustodyState::Transporting ||
                                             n == CustodyState::Released)) ||
            (f == CustodyState::Transporting && n == CustodyState::Booked);
  if (!ok || (n == CustodyState::Transporting &&
              !o_.at(it->second.officerId).canTransport))
    return false;
  if (auto &p=it->second.procedure) {
    if (n==CustodyState::Surrendered && (p->understanding!=Understanding::Understood || !p->offer.empty()))return false;
    if (n==CustodyState::Detained && !p->verified)return false;
    if (n==CustodyState::Transporting && p->legs.empty())return false;
    if (n==CustodyState::Booked && p->facility.empty())return false;
  }
  it->second.state = n;
  it->second.updatedAt = t;
  if(n==CustodyState::Released)reconcileRelease(it->second,t);
  auto &custodian=o_.at(it->second.officerId);
  if(n==CustodyState::Released || n==CustodyState::Booked)
    releaseCamera(custodian,t);
  else if(n==CustodyState::Detained)
    ensureCamera(custodian,t);
  if (n == CustodyState::Released && !it->second.warrantId.empty()) {
    auto &subject=o_.at(it->first);
    subject.inCustody=false;
    restoreDuty(subject);
  }
  return true;
}
void Simulation::tick(Tick t) {
  updateAppearances(t);
  monitorCustody(t);
  updateFollowUp(t);
  expireContacts(t);
  for (auto &[_, unit] : o_)
    if (unit.state == UnitState::OnBreak && t >= unit.patrol->breakUntil)
      resumeBreak(unit, t);
  for (auto &[id, encounter] : h_) {
    if (!encounter.immediateDanger || encounter.state == ApprehensionState::Resolved ||
        t < encounter.updatedAt) continue;
    const auto lifetime = a_.at(o_.at(encounter.officerId).agencyId).policy.threatLifetime;
    if (lifetime && t - encounter.updatedAt >= lifetime)
      updateApprehension(id, ComplianceSignal::None, false, t);
  }
  expireCameras(t);
  expireFollows(t);
  for (auto &[id, unit] : o_) {
    if (unit.suspendedUntil && t >= unit.suspendedUntil) {
      unit.suspendedUntil=0;
      restoreDuty(unit);
      emit({SimulationEventKind::SuspensionExpired,t,id,{},"suspension expired"});
    }
  }
  advanceStatusChecks(t);
  std::vector<EntityId> waiting;
  for (const auto &[id, stop] : t_)
    if (!stop.ended && stop.supervisorRequested && stop.supervisorId.empty())
      waiting.push_back(id);
  std::sort(waiting.begin(), waiting.end(), [&](const auto &a, const auto &b) {
    return std::tie(t_.at(a).updatedAt, a) < std::tie(t_.at(b).updatedAt, b);
  });
  for (const auto &id : waiting)
    requestSupervisor(id, t);
  advanceReviews(t);
  assignAudits(t);
  for (auto &[id, unit] : o_) {
    if (unit.activity != DutyActivity::Patrol && t >= unit.resumePatrolAt) {
      unit.activity = DutyActivity::Patrol;
      unit.resumePatrolAt = 0;
      emit({SimulationEventKind::DutyChanged,t,id,{},"patrol resumed"});
    }
    if (unit.nextIdleAt && unit.nextIdleAt <= t && unit.personality.idleInterval &&
        unit.activity == DutyActivity::Patrol && unit.state == UnitState::Available &&
        unit.distressId.empty() && unit.pursuitIncident.empty() &&
        a_.at(unit.agencyId).service == Service::Police)
      idleOfficer(id,t,unit.personality.idleDuration);
    auto &route = unit.response;
    if (route && route->phase == ResponsePhase::Delayed && t >= route->blockedUntil) {
      route->phase = ResponsePhase::EnRoute;
      route->updatedAt = route->blockedUntil;
      route->blockedUntil = 0;
      emit({SimulationEventKind::ResponseResumed, t, route->incidentId, id, "route reopened"});
    }
  }
  for (auto &[_, x] : i_) {
    // Waiting gives a call one priority bump within its tier. Frame rate
    // must never turn a routine complaint into an emergency diversion.
    if (x.state == IncidentState::Reported && !x.queueAged &&
        t > x.reportedAt && t - x.reportedAt > 60 && x.severity < 3) {
      ++x.severity;
      x.queueAged = true;
    }
    if (x.hasHostages)
      x.severity = 5;
  }
}
} // namespace civic_sentinel
