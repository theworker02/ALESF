#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>
namespace civic_sentinel {
namespace {
// Fixed integer mixing keeps the sample identical across standard libraries.
bool selected(const RecordingInterval &rec, const AgencyPolicy &policy) {
  std::uint64_t bits = 14695981039346656037ULL ^ policy.auditSeed;
  for (unsigned char ch : rec.recordingId)
    bits = (bits ^ ch) * 1099511628211ULL;
  bits ^= bits >> 30;
  bits *= 0xbf58476d1ce4e5b9ULL;
  bits ^= bits >> 27;
  bits *= 0x94d049bb133111ebULL;
  bits ^= bits >> 31;
  return bits % 100 < policy.auditPercent;
}
} // namespace
bool Simulation::cameraNeeded(const Officer &u) const {
  if (!u.pursuitIncident.empty())
    return true;
  for (const auto &[_, s] : t_)
    if (!s.ended && (s.officerId == u.id ||
                     (s.supervisorArrived && s.supervisorId == u.id)))
      return true;
  for (const auto &[_, h] : h_)
    if (h.officerId == u.id && h.state != ApprehensionState::Resolved)
      return true;
  for (const auto &[_, c] : c_)
    if (c.officerId == u.id && c.state != CustodyState::Released &&
        c.state != CustodyState::Booked)
      return true;
  return false;
}
void Simulation::ensureCamera(Officer &u, Tick now) {
  const auto &agency = a_.at(u.agencyId);
  if (!agency.policy.autoRecord || agency.service != Service::Police ||
      !u.recordingId.empty() || u.state == UnitState::OffDuty ||
      u.state == UnitState::OutOfService)
    return;
  auto id = "auto/" + std::to_string(recordings_.size()) + "/" + u.id;
  // A manually named clip may already own this handle.
  for (const auto &past : recordings_)
    if (past.officerId == u.id && past.end > now)
      return;
  auto attempts = recordings_.size() + o_.size() + 1;
  for (const auto &r : referrals_)
    attempts += r.clips.size();
  while (attempts--) {
    if (startBodyCamera(u.id, id, now)) {
      u.autoRecording = true;
      return;
    }
    id += "-";
  }
}
void Simulation::releaseCamera(Officer &u, Tick now) {
  if (u.autoRecording && !cameraNeeded(u))
    stopBodyCamera(u.id, now, true);
}
bool Simulation::proposePursuit(PursuitContext ctx, Tick now) {
  if (!o_.contains(ctx.officerId) || !i_.contains(ctx.incidentId)) return false;
  auto &u = o_.at(ctx.officerId);
  const auto &call = i_.at(ctx.incidentId);
  const auto &agency = a_.at(u.agencyId);
  if (!agency.policy.pursuitApprovalWindow || agency.service != Service::Police ||
      call.follow || call.state == IncidentState::Resolved || now < call.reportedAt ||
      now < call.revisedAt || !u.hasVehicle || u.restricted() || !u.distressId.empty() ||
      !u.pursuitIncident.empty() || attendingCourt(u.id) ||
      (u.state != UnitState::Available && u.state != UnitState::TrafficStop &&
       !u.response) ||
      (u.response && (u.response->incidentId != call.id || u.response->offerDeadline ||
                      u.response->updatedAt > now)) ||
      (u.proposal && (now <= u.proposal->proposedAt || now < u.proposal->reviewedAt)))
    return false;
  u.proposal = PursuitProposal{ctx, now, 0, call.revision};
  emit({SimulationEventKind::PursuitRequested,now,call.id,u.id,"review required"});
  return true;
}

bool Simulation::reviewPursuit(const EntityId &id, const EntityId &supervisor,
                               Tick proposedAt, PursuitReview decision, Tick now) {
  if (!o_.contains(id) || !o_.contains(supervisor) || id == supervisor ||
      decision < PursuitReview::Approved || decision > PursuitReview::Denied)
    return false;
  auto &u = o_.at(id);
  const auto &lead = o_.at(supervisor);
  if (!u.proposal || u.proposal->proposedAt != proposedAt || now < proposedAt ||
      now < u.proposal->reviewedAt || u.restricted() || !lead.canSupervise() ||
      lead.agencyId != u.agencyId || lead.rank <= u.rank || attendingCourt(supervisor) ||
      lead.state != UnitState::Available || !lead.distressId.empty() ||
      !lead.pursuitIncident.empty() ||
      now-proposedAt >= a_.at(u.agencyId).policy.pursuitApprovalWindow)
    return false;
  auto &p = *u.proposal;
  const auto &call = i_.at(p.context.incidentId);
  if ((p.decision != PursuitReview::Pending && p.decision != PursuitReview::Deferred) ||
      call.revision != p.revision || call.state == IncidentState::Resolved)
    return false;
  p.decision = decision;
  p.reviewer = supervisor;
  p.reviewedAt = now;
  emit({SimulationEventKind::PursuitReviewed,now,call.id,id,supervisor});
  return true;
}

std::optional<PursuitDecision>
Simulation::beginPursuit(const PursuitContext &ctx, Tick now) {
  if (!i_.contains(ctx.incidentId) || !o_.contains(ctx.officerId))
    return std::nullopt;
  auto &u = o_.at(ctx.officerId);
  const auto &call = i_.at(ctx.incidentId);
  const auto window = a_.at(u.agencyId).policy.pursuitApprovalWindow;
  if (window && !call.follow) {
    const auto &p = u.proposal;
    if (!p || p->context != ctx || p->decision != PursuitReview::Approved ||
        p->revision != call.revision || now < p->reviewedAt ||
        now-p->proposedAt >= window || !o_.at(p->reviewer).canSupervise())
      return std::nullopt;
  }
  if (call.follow && std::none_of(call.flights.begin(), call.flights.end(), [&](const auto &f) {
        return f.state == FlightState::Pursuing && f.pursuer == u.id;
      }))
    return std::nullopt;
  if (call.state == IncidentState::Resolved || call.reportedAt > now ||
      !u.pursuitIncident.empty() || attendingCourt(u.id) ||
      (u.response && u.response->offerDeadline) ||
      a_.at(u.agencyId).service != Service::Police ||
      (u.state != UnitState::Available && u.state != UnitState::TrafficStop &&
       !u.response) ||
      (u.response && (u.response->incidentId != ctx.incidentId ||
                      u.response->updatedAt > now)))
    return std::nullopt;
  pauseBeat(u);
  u.proposal.reset();
  u.pursuitIncident = call.id;
  u.pursuitStarted = now;
  ++u.pursuitGeneration;
  u.activity = DutyActivity::Patrol;
  u.resumePatrolAt = 0;
  ensureCamera(u, now);
  return planPursuit(ctx);
}
bool Simulation::endPursuit(const EntityId &id, Tick now) {
  if (!o_.contains(id))
    return false;
  auto &u = o_.at(id);
  if (u.pursuitIncident.empty() || now < u.pursuitStarted)
    return false;
  auto &call = i_.at(u.pursuitIncident);
  for (const auto &flight : call.flights)
    if (flight.state == FlightState::Pursuing && flight.pursuer == id)
      return finishFootPursuit(call.id, flight.person, FlightState::CalledOff, now);
  u.pursuitIncident.clear();
  u.pursuitStarted = 0;
  releaseCamera(u, now);
  emit({SimulationEventKind::PursuitEnded, now, call.id, id, "stand down"});
  return true;
}

void Simulation::sampleRecording(const RecordingInterval &rec) {
  const auto &policy = a_.at(o_.at(rec.officerId).agencyId).policy;
  if (!selected(rec, policy))
    return;
  CameraAudit audit;
  audit.id = "BWC/" + std::to_string(audits_.size() + 1);
  while (v_.contains(audit.id))
    audit.id += "-";
  audit.selectedAt = audit.updatedAt = rec.end;
  audit.clip = {rec.recordingId, rec.officerId, rec.start,
                CameraView::ExchangeVisible};
  audit.clip.requiresPlayback = true;
  pendingAudits_.push_back(audits_.size());
  audits_.push_back(audit);
  emit({SimulationEventKind::AuditSelected, rec.end, audit.id, rec.recordingId,
        "retain for supervisory review"});
}
void Simulation::assignAudits(Tick now) {
  for (auto n : pendingAudits_) {
    auto &audit = audits_[n];
    if (!audit.clip.frameCount || !audit.supervisorId.empty() ||
        now < audit.updatedAt)
      continue;
    const auto &wearer = o_.at(audit.clip.wearerId);
    Officer *best = nullptr;
    for (auto &[key, u] : o_) {
      if (key == wearer.id || u.agencyId != wearer.agencyId ||
          !u.canSupervise() || u.rank <= wearer.rank ||
          u.state != UnitState::Available || !u.pursuitIncident.empty() ||
          !u.distressId.empty() || u.activity == DutyActivity::NeglectingDuty ||
          cameraNeeded(u))
        continue;
      if (!best || u.rank < best->rank ||
          (u.rank == best->rank && key < best->id))
        best = &u;
    }
    if (!best)
      continue;
    best->state = UnitState::Assigned;
    best->activity = DutyActivity::Patrol;
    best->resumePatrolAt = 0;
    audit.supervisorId = best->id;
    audit.updatedAt = now;
    emit({SimulationEventKind::AuditAssigned, now, audit.id, best->id,
          "personal review required"});
  }
}
void Simulation::completeAudit(CameraAudit &audit, Misconduct reason,
                               Tick now) {
  auto &supervisor = o_.at(audit.supervisorId);
  supervisor.state = UnitState::Available;
  std::erase_if(pendingAudits_, [&](auto i) { return &audits_[i] == &audit; });
  const auto &clip = audit.clip;
  if (clip.finding == VideoFinding::Supports) {
    ConductReferral r{clip.wearerId, {}, reason, clip.startedAt};
    r.caseId = "IA/audit/" + audit.id;
    while (v_.contains(r.caseId))
      r.caseId += "-";
    r.allegation = clip.notes;
    r.supervisorId = supervisor.id;
    r.stage = ReviewStage::AwaitingInvestigator;
    r.updatedAt = now;
    // Preserve the same media, never the first reviewer's playback progress.
    BodyCameraClip copy{clip.recordingId, clip.wearerId, clip.startedAt,
                        clip.view};
    copy.frameCount = clip.frameCount;
    copy.requiresPlayback = true;
    r.clips.push_back(copy);
    openInvestigation(
        {r.caseId, supervisor.agencyId, "Supervisory camera referral"});
    recordWitness(r.caseId, {supervisor.id, clip.notes, 1., now});
    audit.referralId = r.caseId;
    pendingReviews_.push_back(referrals_.size());
    referrals_.push_back(std::move(r));
    emit({SimulationEventKind::MisconductReported, now, audit.referralId,
          supervisor.id, clip.notes});
  }
  emit({SimulationEventKind::AuditCompleted, now, audit.id, supervisor.id,
        clip.notes});
}
bool Simulation::validateAudits() {
  for (const auto &[_, a] : a_)
    if (a.policy.auditPercent > 100)
      return false;
  for (const auto &[_, u] : o_) {
    if ((u.autoRecording && u.recordingId.empty()) ||
        (u.pursuitIncident.empty()
             ? u.pursuitStarted != 0
             : !i_.contains(u.pursuitIncident) ||
                   i_.at(u.pursuitIncident).state == IncidentState::Resolved ||
                   u.pursuitStarted < i_.at(u.pursuitIncident).reportedAt))
      return false;
  }
  std::unordered_set<EntityId> ids, recordings, busy;
  for (const auto &r : referrals_)
    if (r.stage == ReviewStage::Reviewing)
      busy.insert(r.investigatorId);
  for (const auto &[_, s] : t_)
    if (!s.ended && !s.supervisorId.empty())
      busy.insert(s.supervisorId);
  for (std::size_t n = 0; n < audits_.size(); ++n) {
    const auto &a = audits_[n];
    const auto &c = a.clip;
    if (a.id.empty() || !ids.insert(a.id).second || v_.contains(a.id) ||
        !recordings.insert(c.recordingId).second ||
        c.source != VideoSource::Body || !o_.contains(c.wearerId) ||
        a.updatedAt < a.selectedAt ||
        std::none_of(
            recordings_.begin(), recordings_.end(),
            [&](const auto &rec) {
              return rec.recordingId == c.recordingId &&
                     rec.officerId == c.wearerId && rec.start == c.startedAt &&
                     rec.end == a.selectedAt;
            }))
      return false;
    if (!a.supervisorId.empty()) {
      if (!o_.contains(a.supervisorId) || a.supervisorId == c.wearerId ||
          !c.frameCount)
        return false;
      const auto &u = o_.at(a.supervisorId);
      if (u.agencyId != o_.at(c.wearerId).agencyId ||
          (!c.reviewedAt &&
           (!u.canSupervise() || u.rank <= o_.at(c.wearerId).rank ||
            u.state != UnitState::Assigned || u.response ||
            !busy.insert(u.id).second)))
        return false;
    }
    if (!c.requiresPlayback || c.notes.size() > 4096 ||
        (c.awaitingPresentation && c.reviewedAt) ||
        c.framesRead > c.frameCount ||
        (c.openedAt && (a.supervisorId.empty() || *c.openedAt < a.selectedAt ||
                        *c.openedAt > a.updatedAt)) ||
        ((c.framesRead || c.awaitingPresentation) &&
         (!c.openedAt || c.lastFrameAt < *c.openedAt ||
          c.lastFrameAt > a.updatedAt)) ||
        (c.awaitingPresentation && c.framesRead >= c.frameCount) ||
        bool(c.finding) != bool(c.reviewedAt))
      return false;
    if (!c.reviewedAt)
      pendingAudits_.push_back(n);
    else if (!c.openedAt || *c.reviewedAt != a.updatedAt ||
             *c.openedAt >= a.updatedAt || c.notes.empty() ||
             *c.finding < VideoFinding::Unavailable ||
             *c.finding > VideoFinding::Contradicts ||
             (*c.finding != VideoFinding::Unavailable &&
              (c.framesRead != c.frameCount || c.lastFrameAt >= a.updatedAt)))
      return false;
    if ((c.finding == VideoFinding::Supports) != !a.referralId.empty() ||
        (!a.referralId.empty() &&
         (!v_.contains(a.referralId) ||
          std::none_of(referrals_.begin(), referrals_.end(),
                       [&](const auto &r) {
                         return r.caseId == a.referralId &&
                                r.supervisorId == a.supervisorId &&
                                r.officerId == c.wearerId && !r.clips.empty() &&
                                r.clips.front().recordingId == c.recordingId;
                       }))))
      return false;
  }
  return true;
}
} // namespace civic_sentinel
