#include "civic_sentinel/simulation.hpp"
#include <limits>
namespace civic_sentinel {
namespace {
double cl(double x) { return std::clamp(x, 0., 1.); }
bool match(const Incident &i, Service s) {
  return (s == Service::Police && i.requiresPolice) ||
         (s == Service::Fire && i.requiresFire) ||
         (s == Service::Medical && i.requiresMedical);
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
  x.policy = policy_;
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
  return x;
}
bool Simulation::restore(const SimulationSnapshot &x) {
  if (x.version != SimulationSnapshot::currentVersion)
    return false;
  std::unordered_map<EntityId, Agency> ag;
  std::unordered_map<EntityId, Officer> of;
  for (auto value : x.agencies) {
    if (value.id.empty() || ag.contains(value.id))
      return false;
    ag.emplace(value.id, std::move(value));
  }
  for (auto value : x.officers) {
    if (value.id.empty() || of.contains(value.id) ||
        !ag.contains(value.agencyId))
      return false;
    of.emplace(value.id, std::move(value));
  }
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
  radio_.clear();
  setPolicy(x.policy);
  for (auto value : x.incidents) {
    if (value.id.empty() || i_.contains(value.id))
      return false;
    i_.emplace(value.id, std::move(value));
  }
  for (auto value : x.investigations) {
    if (value.id.empty() || v_.contains(value.id) ||
        !a_.contains(value.agencyId))
      return false;
    v_.emplace(value.id, std::move(value));
  }
  for (auto value : x.custody) {
    if (value.civilianId.empty() || c_.contains(value.civilianId) ||
        !o_.contains(value.officerId) || !i_.contains(value.incidentId))
      return false;
    c_.emplace(value.civilianId, std::move(value));
  }
  for (auto value : x.trafficStops) {
    if (value.civilianId.empty() || t_.contains(value.civilianId) ||
        !o_.contains(value.officerId) || value.vehicleId.empty())
      return false;
    t_.emplace(value.civilianId, std::move(value));
  }
  for (auto value : x.knowledge) {
    if (!o_.contains(value.observerId) || value.subjectId.empty() ||
        value.claim.empty() || value.expiresAt < value.learnedAt)
      return false;
    k_[value.observerId].push_back(std::move(value));
  }
  for (auto value : x.radioHistory) {
    if (value.id.empty() || !o_.contains(value.senderId) ||
        !o_.contains(value.recipientId))
      return false;
    radio_.push_back(std::move(value));
  }
  for (auto value : x.apprehensions) {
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
    if (value.id.empty() || vehicle_.contains(value.id) ||
        !a_.contains(value.agencyId))
      return false;
    vehicle_.emplace(value.id, std::move(value));
  }
  return true;
}
bool Simulation::addAgency(Agency x) {
  if (x.id.empty() || a_.contains(x.id))
    return false;
  x.policy.mutualAidPenalty = cl(x.policy.mutualAidPenalty);
  a_.emplace(x.id, std::move(x));
  return true;
}
bool Simulation::addOfficer(Officer x) {
  if (x.id.empty() || o_.contains(x.id) || !a_.contains(x.agencyId))
    return false;
  auto &p = x.personality;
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
  if (!setEmergencyLights(actor, vehicle, mode != SirenMode::Off, now) &&
      mode != SirenMode::Off)
    return false;
  auto it = vehicle_.find(std::string(vehicle));
  if (it == vehicle_.end())
    return false;
  it->second.siren = mode;
  emit({SimulationEventKind::EmergencyEquipmentChanged, now, std::string(actor),
        it->second.id, "siren changed"});
  return true;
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
  if (x.id.empty() || i_.contains(x.id) || x.severity < 1 || x.severity > 5)
    return false;
  const auto id = x.id;
  const auto at = x.reportedAt;
  i_.emplace(id, std::move(x));
  emit(
      {SimulationEventKind::IncidentReported, at, id, {}, "incident reported"});
  return true;
}
bool Simulation::openInvestigation(Investigation x) {
  if (x.id.empty() || v_.contains(x.id) || !a_.contains(x.agencyId))
    return false;
  v_.emplace(x.id, std::move(x));
  return true;
}
bool Simulation::recordWitness(EntityId id, WitnessStatement s) {
  auto it = v_.find(id);
  if (it == v_.end() || s.witnessId.empty())
    return false;
  s.reliability = cl(s.reliability);
  it->second.witnesses.push_back(s);
  double z = 0;
  for (auto &w : it->second.witnesses)
    z += w.reliability;
  it->second.leadConfidence =
      cl((z + it->second.evidence.size()) /
         (it->second.witnesses.size() + it->second.evidence.size()));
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
  if (!o_.contains(m.officerId) || m.civilianId.empty())
    return false;
  m.trustDelta = std::clamp(m.trustDelta, -1., 1.);
  p_.saveEncounter(m);
  return true;
}
std::vector<EncounterMemory> Simulation::memoriesFor(std::string_view x,
                                                     std::string_view y) const {
  return p_.encountersFor(x, y);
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
    if (x.subjectId == subject && now <= x.expiresAt) {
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
  if (x.id.empty() || !o_.contains(x.senderId) || !o_.contains(x.recipientId) ||
      x.message.empty())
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
  emit({SimulationEventKind::RadioTransmitted, x.sentAt, x.senderId,
        x.recipientId, x.message});
  return true;
}
bool Simulation::beginApprehension(HighRiskEncounter x) {
  if (x.id.empty() || h_.contains(x.id) || !o_.contains(x.officerId) ||
      x.subjectId.empty() || !i_.contains(x.incidentId) ||
      x.offenseSeverity < 1 || x.offenseSeverity > 5)
    return false;
  h_.emplace(x.id, std::move(x));
  return true;
}
std::optional<ResponseDecision>
Simulation::updateApprehension(std::string_view id, ComplianceSignal signal,
                               bool immediateDanger, Tick now) {
  auto it = h_.find(std::string(id));
  if (it == h_.end() || it->second.state == ApprehensionState::Resolved)
    return std::nullopt;
  auto &x = it->second;
  x.compliance = signal;
  x.immediateDanger = immediateDanger;
  x.updatedAt = now;
  ResponseDecision d;
  if (immediateDanger) {
    x.state = ApprehensionState::Commands;
    d = {ResponseState::DefensiveLethal, AnimationCue::EmergencyResponse, true};
  } else if (signal == ComplianceSignal::Surrendering) {
    x.state = x.state == ApprehensionState::ControlledExit
                  ? ApprehensionState::Restraint
                  : ApprehensionState::ControlledExit;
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
std::vector<DispatchAssignment> Simulation::dispatch(Tick) {
  std::vector<DispatchAssignment> r;
  for (auto &[id, in] : i_) {
    if (in.state == IncidentState::Resolved)
      continue;
    for (const auto service :
         {Service::Police, Service::Fire, Service::Medical}) {
      bool needed = match(in, service), covered = false;
      for (auto &assigned : in.assignedOfficerIds)
        if (a_.at(o_.at(assigned).agencyId).service == service)
          covered = true;
      if (!needed || covered)
        continue;
      Officer *best = nullptr;
      double bs = -1e99;
      bool aid = false;
      for (auto &[_, u] : o_) {
        if (u.state != UnitState::Available)
          continue;
        auto ag = a_.find(u.agencyId);
        if (ag == a_.end() || ag->second.service != service)
          continue;
        bool local = ag->second.jurisdiction.contains(in.position);
        if (!local && !ag->second.policy.permitsMutualAid)
          continue;
        double q = in.severity * 20 + u.personality.experience * 10 -
                   distance(u.position, in.position) -
                   (local ? 0 : ag->second.policy.mutualAidPenalty * 20);
        if (q > bs) {
          bs = q;
          best = &u;
          aid = !local;
        }
      }
      if (best) {
        best->state = UnitState::Assigned;
        in.state = IncidentState::Active;
        in.assignedOfficerIds.push_back(best->id);
        r.push_back({id, best->id, bs, aid});
      }
    }
  }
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
      x.plateVisible && (excess > 0 || x.cutOffOfficer || x.unsafeManeuver);
  d.severity = excess >= 30 || x.unsafeManeuver ? 3
               : excess > 0 || x.cutOffOfficer  ? 2
                                                : 0;
  d.initiateStop = d.severity > 0 || x.plateFlagged;
  d.followVehicle = d.initiateStop;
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
  if (x.civilianId.empty() || t_.contains(x.civilianId) ||
      !o_.contains(x.officerId) || x.vehicleId.empty())
    return false;
  x.documents = DocumentStatus::Requested;
  t_.emplace(x.civilianId, std::move(x));
  return true;
}
bool Simulation::submitDocuments(std::string_view id, DocumentStatus d,
                                 Tick now) {
  auto it = t_.find(std::string(id));
  if (it == t_.end() || d == DocumentStatus::NotRequested ||
      d == DocumentStatus::Requested)
    return false;
  it->second.documents = d;
  it->second.updatedAt = now;
  return true;
}
std::optional<EntityId> Simulation::requestSupervisor(std::string_view id,
                                                      Tick now) {
  auto it = t_.find(std::string(id));
  if (it == t_.end() || it->second.documents != DocumentStatus::Refused)
    return std::nullopt;
  const Officer &base = o_.at(it->second.officerId);
  Officer *best = nullptr;
  double score = -1e99;
  for (auto &[_, candidate] : o_)
    if (candidate.agencyId == base.agencyId &&
        candidate.state == UnitState::Available) {
      double s = candidate.personality.experience * 10 -
                 distance(candidate.position, base.position);
      if (s > score) {
        score = s;
        best = &candidate;
      }
    }
  if (!best)
    return std::nullopt;
  best->state = UnitState::Assigned;
  it->second.supervisorRequested = true;
  it->second.updatedAt = now;
  return best->id;
}
bool Simulation::beginCustody(CustodyRecord x) {
  if (x.civilianId.empty() || c_.contains(x.civilianId) ||
      !o_.contains(x.officerId) || !i_.contains(x.incidentId))
    return false;
  c_.emplace(x.civilianId, std::move(x));
  return true;
}
bool Simulation::transitionCustody(std::string_view id, CustodyState n,
                                   Tick t) {
  auto it = c_.find(std::string(id));
  if (it == c_.end())
    return false;
  auto f = it->second.state;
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
  it->second.state = n;
  it->second.updatedAt = t;
  return true;
}
void Simulation::tick(Tick t) {
  for (auto &[_, x] : i_) {
    if (x.state == IncidentState::Reported && t > x.reportedAt + 60 &&
        x.severity < 5)
      ++x.severity;
    if (x.hasHostages)
      x.severity = 5;
  }
}
} // namespace civic_sentinel
