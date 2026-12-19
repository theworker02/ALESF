#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool onDuty(const Officer &u) {
  return u.state != UnitState::OffDuty && u.state != UnitState::OutOfService;
}
bool involved(const ConductReferral &r, const EntityId &id) {
  return id == r.officerId || (r.stopSource && id == r.civilianId) ||
         std::any_of(r.witnesses.begin(), r.witnesses.end(),
                     [&](const auto &w) { return w.officerId == id; });
}
bool pending(ReviewStage s) {
  return s == ReviewStage::AwaitingSupervisor ||
         s == ReviewStage::AwaitingInvestigator || s == ReviewStage::Reviewing;
}
bool supported(const ConductReferral &r) {
  return r.recordSupports || std::any_of(r.clips.begin(), r.clips.end(), [](const auto &c) {
    return c.reviewedAt && c.reviewedView == CameraView::ExchangeVisible;
  });
}
} // namespace

bool Simulation::startBodyCamera(const EntityId &id, EntityId recording,
                                 Tick now) {
  auto it = o_.find(id);
  if (it == o_.end() || !onDuty(it->second) ||
      a_.at(it->second.agencyId).service != Service::Police ||
      recording.empty() || !it->second.recordingId.empty())
    return false;
  for (const auto &[_, u] : o_)
    if (u.recordingId == recording)
      return false;
  for (const auto &past : recordings_)
    if (past.recordingId == recording || (past.officerId==id && past.end>now))
      return false;
  for (const auto &r : referrals_)
    for (const auto &clip : r.clips)
      if (clip.recordingId == recording)
        return false;
  it->second.recordingId = std::move(recording);
  it->second.recordingSince = now;
  emit({SimulationEventKind::BodyCameraStarted, now, id, it->second.recordingId,
        "recording started"});
  return true;
}

bool Simulation::stopBodyCamera(const EntityId &id, Tick now) {
  return stopBodyCamera(id, now, false);
}
bool Simulation::stopBodyCamera(const EntityId &id, Tick now, bool authorized) {
  auto it = o_.find(id);
  if (it == o_.end() || it->second.recordingId.empty() ||
      now < it->second.recordingSince)
    return false;
  for (const auto &r : referrals_)
    if (r.at > now)
      for (const auto &c : r.clips)
        if (c.recordingId == it->second.recordingId)
          return false;
  auto recording = std::exchange(it->second.recordingId, {});
  it->second.autoRecording=false;
  recordings_.push_back({recording,id,it->second.recordingSince,now});
  it->second.recordingSince = 0;
  emit({SimulationEventKind::BodyCameraStopped, now, id, recording,
        "recording stopped"});
  sampleRecording(recordings_.back());
  if(!authorized && (it->second.response || cameraNeeded(it->second))){
    ConductReferral r{id,{},Misconduct::CameraDeactivation,now};
    r.allegation="Camera stopped during active duty contact";
    if(it->second.response)r.incidentId=it->second.response->incidentId;
    r.record="Camera stop log: "+recording;
    r.recordSupports=true;
    queueComplaint(std::move(r));
  }
  return true;
}

bool Simulation::captureBribe(
    const Officer &subject, const EntityId &civilian, Tick now,
    const std::vector<BribeObservation> &observations) {
  ConductReferral r{subject.id, civilian, Misconduct::BribeAccepted, now};
  std::unordered_set<EntityId> seen;
  for (const auto &x : observations) {
    auto it = o_.find(x.officerId);
    if (it == o_.end() || !seen.insert(x.officerId).second ||
        !onDuty(it->second) ||
        a_.at(it->second.agencyId).service != Service::Police ||
        !std::isfinite(x.witnessConfidence) || x.witnessConfidence < 0 ||
        x.witnessConfidence > 1 || x.view < CameraView::None ||
        x.view > CameraView::ExchangeVisible ||
        (x.officerId == subject.id && x.witnessConfidence > 0))
      return false;
    const auto &u = it->second;
    if (x.witnessConfidence > 0)
      r.witnesses.push_back({u.id, x.witnessConfidence});
    if (x.view != CameraView::None && !u.recordingId.empty() &&
        u.recordingSince <= now)
      r.clips.push_back({u.recordingId,
                         u.id,
                         u.recordingSince,
                         x.view,
                         {},
                         CameraView::None,
                         bool(footageReviewer_)});
  }
  if (!r.witnesses.empty()) {
    r.stage = ReviewStage::AwaitingSupervisor;
    r.updatedAt = now;
    pendingReviews_.push_back(referrals_.size());
  }
  referrals_.push_back(std::move(r));
  const auto &entry = referrals_.back();
  for (const auto &c : entry.clips)
    emit({SimulationEventKind::FootagePreserved, now, c.recordingId, c.wearerId,
          "preserve event at this tick"});
  for (const auto &w : entry.witnesses) {
    recordEncounter({w.officerId, subject.id, now,
                     "observed suspected improper payment", 0, false});
    emit({SimulationEventKind::MisconductWitnessed, now, w.officerId,
          subject.id, "report pending"});
  }
  return true;
}

void Simulation::advanceReviews(Tick now) {
  // Each tick advances at most one step per referral, including after a time
  // jump.
  for (auto index : pendingReviews_) {
    auto &r = referrals_[index];
    if (now <= r.updatedAt)
      continue;
    const auto &agency = o_.at(r.officerId).agencyId;
    if (r.stage != ReviewStage::Reviewing) {
      const bool intake = r.stage == ReviewStage::AwaitingSupervisor;
      Officer *chosen = nullptr;
      for (auto &[id, u] : o_) {
        if (u.agencyId != agency || u.state != UnitState::Available ||
            !u.distressId.empty() || !u.pursuitIncident.empty() ||
            u.activity == DutyActivity::NeglectingDuty || involved(r, id) ||
            id == r.supervisorId ||
            !(intake ? u.canSupervise() : u.internalAffairs))
          continue;
        if (!chosen || id < chosen->id)
          chosen = &u;
      }
      if (!chosen)
        continue;
      if (intake) {
        EntityId key = "IA/" + std::to_string(index + 1);
        while (v_.contains(key))
          key += "-";
        if (!openInvestigation({key, agency, r.allegation.empty()?"Alleged improper payment":r.allegation}))
          continue;
        r.caseId = key;
        r.supervisorId = chosen->id;
        r.stage = ReviewStage::AwaitingInvestigator;
        r.updatedAt = now;
        if(!r.allegation.empty() && !r.civilianId.empty())
          recordWitness(key,{r.civilianId,r.allegation,.5,now});
        if(!r.record.empty())addEvidence(key,r.record,0.);
        for (const auto &w : r.witnesses)
          recordWitness(key, {w.officerId, r.allegation.empty() ?
                              "Reported an exchange involving " + r.officerId +
                                  " and " + r.civilianId : r.allegation,
                              w.witnessConfidence, now});
        emit({SimulationEventKind::MisconductReported, now, key, r.supervisorId,
              "supervisor forwarded witness statements"});
      } else {
        r.investigatorId = chosen->id;
        chosen->state = UnitState::Assigned;
        chosen->activity = DutyActivity::Patrol;
        chosen->resumePatrolAt = 0;
        r.updatedAt = now;
        r.stage = ReviewStage::Reviewing;
        v_.at(r.caseId).state = IncidentState::Active;
        emit({SimulationEventKind::InternalAffairsAssigned, now, r.caseId,
              chosen->id, "review opened"});
      }
      continue;
    }
    auto &investigator = o_.at(r.investigatorId);
    if (!r.allegation.empty() || !a_.at(agency).policy.simulateBribeReview ||
        std::any_of(r.clips.begin(),r.clips.end(),[](const auto &c){return c.frameCount!=0;}))
      continue;
    if (!investigator.distressId.empty())
      continue;
    auto clip = std::find_if(r.clips.begin(), r.clips.end(),
                             [](const auto &c) { return !c.reviewedAt; });
    r.updatedAt = now;
    if (clip != r.clips.end()) {
      if (clip->requiresPlayback && !footageReviewer_)
        continue;
      clip->requiresPlayback = bool(footageReviewer_);
      auto result =
          footageReviewer_
              ? footageReviewer_(r.caseId, r.investigatorId, *clip, r.at)
              : std::optional{clip->view};
      if (!result)
        continue;
      clip->reviewedView =
          *result >= CameraView::None && *result <= CameraView::ExchangeVisible
              ? std::min(*result, clip->view)
              : CameraView::None;
      const bool clear = clip->reviewedView == CameraView::ExchangeVisible;
      const bool missing = clip->reviewedView == CameraView::None;
      auto description = clip->recordingId + " at " + std::to_string(r.at) +
                         (missing ? " unavailable"
                          : clear ? " exchange visible"
                                  : " view obstructed");
      if (!missing)
        addEvidence(r.caseId, description, clear ? .9 : 0.);
      clip->reviewedAt = now;
      emit({SimulationEventKind::FootageReviewed, now, r.caseId,
            r.investigatorId, description});
      continue;
    }
    // The simulation's true corruption flag and the audit referral are
    // deliberately excluded from the evidentiary decision.
    r.stage =
        supported(r) ? ReviewStage::Corroborated : ReviewStage::Inconclusive;
    investigator.state = UnitState::Available;
    v_.at(r.caseId).state = IncidentState::Resolved;
    emit({SimulationEventKind::InternalAffairsFinding, now, r.caseId,
          r.investigatorId,
          supported(r) ? "reported exchange corroborated"
                       : "insufficient camera corroboration"});
  }
  std::erase_if(pendingReviews_,
                [&](auto index) { return !pending(referrals_[index].stage); });
}

bool Simulation::validateReviews() {
  std::unordered_set<EntityId> cases, assigned, active;
  for (const auto &[_, u] : o_) {
    if (u.recordingId.empty()) {
      if (u.recordingSince)
        return false;
    } else if (a_.at(u.agencyId).service != Service::Police ||
               !active.insert(u.recordingId).second)
      return false;
  }
  for (std::size_t n = 0; n < referrals_.size(); ++n) {
    const auto &r = referrals_[n];
    const auto &agency = o_.at(r.officerId).agencyId;
    const bool reported = r.stage >= ReviewStage::AwaitingInvestigator;
    const bool assignedIA = r.stage >= ReviewStage::Reviewing;
    const bool done = r.stage >= ReviewStage::Corroborated;
    if (!validStopReferral(r) || r.stage < ReviewStage::AuditOnly ||
        r.stage > ReviewStage::Inconclusive ||
        (r.stage == ReviewStage::AuditOnly) != (r.witnesses.empty() && r.allegation.empty()) ||
        (r.stage!=ReviewStage::AuditOnly && r.updatedAt<r.at) ||
        reported != !r.caseId.empty() || reported != !r.supervisorId.empty() ||
        assignedIA != !r.investigatorId.empty())
      return false;
    std::unordered_set<EntityId> witnesses, wearers;
    for (const auto &w : r.witnesses)
      if (!o_.contains(w.officerId) || w.officerId == r.officerId ||
          !witnesses.insert(w.officerId).second ||
          !(w.witnessConfidence > 0 && w.witnessConfidence <= 1) ||
          a_.at(o_.at(w.officerId).agencyId).service != Service::Police)
        return false;
    for (const auto &c : r.clips)
      if ((c.source==VideoSource::Body && !o_.contains(c.wearerId)) || !wearers.insert(c.recordingId).second ||
          c.recordingId.empty() || c.startedAt > r.at ||
          (c.view != CameraView::ExchangeVisible &&
           c.view != CameraView::Obstructed) ||
          c.reviewedView < CameraView::None || c.reviewedView > c.view ||
          (!c.reviewedAt && c.reviewedView != CameraView::None) ||
          (c.reviewedAt && (!assignedIA || *c.reviewedAt <= r.at ||
                            *c.reviewedAt > r.updatedAt)) ||
          (done && !c.reviewedAt))
        return false;
    if (reported &&
        (!v_.contains(r.caseId) || !cases.insert(r.caseId).second ||
         v_.at(r.caseId).agencyId != agency || !o_.contains(r.supervisorId) ||
         // A later demotion or dismissal does not invalidate past intake.
         (!o_.at(r.supervisorId).canSupervise() &&
          o_.at(r.supervisorId).discipline.empty() && !o_.at(r.supervisorId).inCustody) ||
         involved(r, r.supervisorId) ||
         o_.at(r.supervisorId).agencyId != agency))
      return false;
    if (assignedIA &&
        (!o_.contains(r.investigatorId) ||
         !o_.at(r.investigatorId).internalAffairs ||
         o_.at(r.investigatorId).agencyId != agency ||
         involved(r, r.investigatorId) || r.investigatorId == r.supervisorId))
      return false;
    if (r.stage == ReviewStage::Reviewing) {
      const auto &u = o_.at(r.investigatorId);
      if (u.state != UnitState::Assigned || u.response ||
          !assigned.insert(u.id).second)
        return false;
    }
    if (done && r.stage == ReviewStage::Corroborated && !supported(r))
      return false;
    if (pending(r.stage))
      pendingReviews_.push_back(n);
  }
  return true;
}
} // namespace civic_sentinel
