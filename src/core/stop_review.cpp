#include "civic_sentinel/core/simulation.hpp"

namespace civic_sentinel {
namespace {
bool written(const std::string &text) {
  return text.size() <= 4096 &&
         text.find_first_not_of(" \r\n\t") != std::string::npos;
}
bool validAccount(const StopAccount &a, Tick arrived, Tick now) {
  return a.at >= arrived && a.at <= now && a.grounds >= StopGrounds::Supports &&
         a.grounds <= StopGrounds::Declined && written(a.statement);
}
bool ready(const StopReview &r) {
  return r.driver && r.officer && (r.clip.finding || !r.missingReason.empty());
}
} // namespace
const TrafficStop *Simulation::stopForReview(const EntityId &id) const {
  constexpr std::string_view prefix = "stop-review/";
  if (!id.starts_with(prefix))
    return nullptr;
  auto separator = id.find('/', prefix.size());
  if (separator == EntityId::npos)
    return nullptr;
  auto it = t_.find(id.substr(separator + 1));
  return it != t_.end() && it->second.review && it->second.review->id == id
             ? &it->second
             : nullptr;
}
bool Simulation::reviewingStop(const TrafficStop &s, const EntityId &actor,
                               Tick now) const {
  if (s.ended || !s.review || !s.supervisorArrived || actor != s.supervisorId ||
      now < s.updatedAt)
    return false;
  const auto &u = o_.at(actor);
  return u.canSupervise() && u.distressId.empty() &&
         u.pursuitIncident.empty() &&
         u.state == (s.review->takeoverAt ? UnitState::TrafficStop
                                          : UnitState::Assigned) &&
         (s.review->takeoverAt || u.rank > o_.at(s.officerId).rank);
}
bool Simulation::hearStopAccount(const EntityId &driver, const EntityId &actor,
                                 const EntityId &speaker, StopGrounds grounds,
                                 std::string statement, Tick now) {
  auto it = t_.find(driver);
  if (it == t_.end() || !reviewingStop(it->second, actor, now))
    return false;
  auto &s = it->second;
  auto &r = *s.review;
  if (r.takeoverAt || (speaker != driver && speaker != r.originalOfficer))
    return false;
  auto &slot = speaker == driver ? r.driver : r.officer;
  StopAccount account{grounds, std::move(statement), now};
  if (slot || !validAccount(account, r.arrivedAt, now))
    return false;
  slot = std::move(account);
  s.updatedAt = now;
  emit({SimulationEventKind::StopAccountHeard, now, r.id, speaker, actor});
  emit({SimulationEventKind::OfficerDialogue, now, actor,
        r.driver && !r.officer ? r.originalOfficer : driver,
        !r.driver    ? "Please tell me what happened."
        : !r.officer ? "What did you observe before this stop?"
                     : "Thank you. I'll consider both accounts."});
  return true;
}
bool Simulation::noteMissingStopFootage(const EntityId &driver,
                                        const EntityId &actor,
                                        std::string reason, Tick now) {
  auto it = t_.find(driver);
  if (it == t_.end() || !reviewingStop(it->second, actor, now) ||
      !written(reason))
    return false;
  auto &r = *it->second.review;
  if (r.takeoverAt || r.clip.frameCount || !r.missingReason.empty())
    return false;
  r.missingReason = std::move(reason);
  it->second.updatedAt = now;
  emit({SimulationEventKind::StopFootageMissing, now, r.id, actor,
        r.missingReason});
  return true;
}
bool Simulation::releaseAllowed(const TrafficStop &s, Tick now) const {
  if (!s.safeToRelease || s.documents == DocumentStatus::Invalid)
    return false;
  const auto &r = *s.review;
  const auto &lead = o_.at(r.originalOfficer);
  if (!r.takeoverAt &&
      (!lead.pursuitIncident.empty() || !lead.distressId.empty()))
    return false;
  for (const auto &[_, c] : c_)
    if (c.civilianId == s.civilianId && c.state != CustodyState::Released)
      return false;
  for (const auto &[_, h] : h_)
    if (h.subjectId == s.civilianId && h.state != ApprehensionState::Resolved)
      return false;
  if (r.linkedIncident.empty())
    return true;
  const auto &call = i_.at(r.linkedIncident);
  if (call.state == IncidentState::Resolved)
    return call.resolvedAt <= now;
  // Only close the original, single-unit traffic call. Never clear other
  // services.
  return call.kind == IncidentKind::TrafficViolation &&
         call.state == IncidentState::Active &&
         call.assignedOfficerIds.size() == 1 && lead.response &&
         lead.response->incidentId == call.id &&
         lead.response->phase == ResponsePhase::OnScene &&
         lead.response->updatedAt <= now && !call.requiresFire &&
         !call.requiresMedical && !call.requiresTow && !call.hasHostages &&
         !call.coverRequested && !call.safety.requirePair &&
         lead.pursuitIncident.empty() && lead.distressId.empty();
}
std::optional<StopDecision> Simulation::assessStop(const EntityId &driver,
                                                   const EntityId &actor,
                                                   Tick now) const {
  auto it = t_.find(driver);
  if (it == t_.end() || !reviewingStop(it->second, actor, now))
    return std::nullopt;
  const auto &s = it->second;
  const auto &r = *s.review;
  if (!ready(r) || r.takeoverAt)
    return std::nullopt;
  // Findings concern the stated basis for the stop. Silence has no evidentiary
  // weight.
  bool withdrawn = r.officer->grounds == StopGrounds::Disputes;
  bool disputed = r.driver->grounds == StopGrounds::Disputes;
  bool admitted = r.driver->grounds == StopGrounds::Supports;
  bool refuted = r.clip.finding == VideoFinding::Contradicts;
  if (releaseAllowed(s, now) && !admitted &&
      (refuted ||
       (withdrawn && disputed && r.clip.finding != VideoFinding::Supports)))
    return StopDecision::Release;
  return StopDecision::TakeOver;
}
bool Simulation::decideStop(const EntityId &driver, const EntityId &actor,
                            StopDecision choice, std::string reason, Tick now) {
  auto it = t_.find(driver);
  if (it == t_.end() || !reviewingStop(it->second, actor, now) ||
      !written(reason))
    return false;
  auto &s = it->second;
  auto &r = *s.review;
  if (!ready(r))
    return false;
  auto &lead = o_.at(r.originalOfficer);
  if (lead.response && i_.at(lead.response->incidentId).follow)
    return false;
  if (choice == StopDecision::TakeOver) {
    if (r.takeoverAt || !lead.distressId.empty() ||
        !lead.pursuitIncident.empty())
      return false;
    r.takeoverAt = s.updatedAt = now;
    r.takeoverReason = std::move(reason);
    s.officerId = actor;
    o_.at(actor).state = UnitState::TrafficStop;
    if (lead.state == UnitState::TrafficStop)
      lead.state = UnitState::Available;
    releaseCamera(lead, now);
    emit({SimulationEventKind::StopTakenOver, now, driver, actor,
          r.takeoverReason});
    emit({SimulationEventKind::OfficerDialogue, now, actor, driver,
          "I'll handle the rest of this stop."});
    return true;
  }
  if (choice != StopDecision::Release || !releaseAllowed(s, now))
    return false;
  if (!r.linkedIncident.empty() &&
      i_.at(r.linkedIncident).state != IncidentState::Resolved &&
      !resolveIncident(r.linkedIncident, now))
    return false;
  r.releasedAt = now;
  r.releaseReason = std::move(reason);
  finishStop(s, now, {});
  emit({SimulationEventKind::DriverReleased, now, driver, actor,
        r.releaseReason});
  emit({SimulationEventKind::OfficerDialogue, now, actor, driver,
        "You're free to go. Drive safely."});
  return true;
}
std::optional<EntityId> Simulation::releaseAndReferFalseStop(
    const EntityId &driver, const EntityId &actor, std::string releaseReason,
    std::string basisForIntent, Tick now) {
  auto it = t_.find(driver);
  if (it == t_.end() || !reviewingStop(it->second, actor, now) ||
      !written(basisForIntent))
    return std::nullopt;
  auto &review = *it->second.review;
  const auto &clip = review.clip;
  if (!ready(review) || review.officer->grounds != StopGrounds::Supports ||
      review.driver->grounds == StopGrounds::Declined ||
      clip.finding != VideoFinding::Contradicts || !written(clip.notes) ||
      !review.referralId.empty())
    return std::nullopt;

  // Use the normal release gate, including property return, custody and
  // dispatch.
  if (!decideStop(driver, actor, StopDecision::Release,
                  std::move(releaseReason), now))
    return std::nullopt;

  ConductReferral r{review.originalOfficer, driver, Misconduct::FalseReport,
                    review.officer->at};
  r.caseId = "IA/stop/" + std::to_string(referrals_.size() + 1);
  while (v_.contains(r.caseId))
    r.caseId += "-";
  r.supervisorId = actor;
  r.incidentId = review.linkedIncident;
  r.allegation = std::move(basisForIntent);
  r.stage = ReviewStage::AwaitingInvestigator;
  r.updatedAt = now;
  r.stopSource = StopReferralSource{review.id, *clip.reviewedAt, now,
                                    clip.notes, review.releaseReason};
  // The supervisor evaluated grounds. IA evaluates dishonesty independently.
  BodyCameraClip evidence{clip.recordingId, clip.wearerId, clip.startedAt,
                          clip.view};
  evidence.requiresPlayback = true;
  evidence.frameCount = clip.frameCount;
  r.clips.push_back(std::move(evidence));
  const auto id = r.caseId;
  openInvestigation(
      {id, o_.at(actor).agencyId, "Suspected false grounds for traffic stop"});
  recordWitness(id, {driver, review.driver->statement, .5, review.driver->at});
  recordWitness(
      id, {r.officerId, review.officer->statement, .5, review.officer->at});
  review.referralId = id;
  pendingReviews_.push_back(referrals_.size());
  referrals_.push_back(std::move(r));
  emit({SimulationEventKind::FootagePreserved, now, clip.recordingId,
        review.originalOfficer, id});
  emit({SimulationEventKind::MisconductReported, now, id, actor, review.id});
  return id;
}

bool Simulation::validStopReferral(const ConductReferral &r) const {
  if (!r.stopSource)
    return !r.caseId.starts_with("IA/stop/");
  const auto &source = *r.stopSource;
  if (r.reason != Misconduct::FalseReport || r.recordSupports ||
      !r.caseId.starts_with("IA/stop/") || !v_.contains(r.caseId) ||
      !source.reviewId.starts_with("stop-review/") ||
      !source.reviewId.ends_with("/" + r.civilianId) ||
      !written(r.allegation) || !written(source.footageNotes) ||
      !written(source.releaseReason) || source.reviewedAt > source.referredAt ||
      source.referredAt > r.updatedAt || r.at > source.referredAt ||
      r.clips.empty() || r.civilianId.empty())
    return false;
  const auto &c = r.clips.front();
  const auto &accounts = v_.at(r.caseId).witnesses;
  if ((r.stage == ReviewStage::Corroborated &&
       c.finding == VideoFinding::Unavailable) ||
      c.source != VideoSource::Body || c.wearerId != r.officerId ||
      !c.frameCount || !c.requiresPlayback || c.startedAt > source.reviewedAt ||
      (c.openedAt && *c.openedAt < source.referredAt) || accounts.size() < 2 ||
      accounts[0].witnessId != r.civilianId ||
      accounts[1].witnessId != r.officerId || accounts[1].recordedAt != r.at ||
      accounts[0].recordedAt > source.referredAt ||
      !written(accounts[0].account) || !written(accounts[1].account))
    return false;
  const auto &u = o_.at(r.officerId);
  return (u.recordingId == c.recordingId && u.recordingSince <= c.startedAt) ||
         std::any_of(
             recordings_.begin(), recordings_.end(), [&](const auto &rec) {
               return rec.recordingId == c.recordingId &&
                      rec.officerId == u.id && rec.start <= c.startedAt &&
                      rec.end >= c.startedAt;
             });
}

bool Simulation::validateStopReview(const TrafficStop &s) const {
  if (s.startedAt > s.updatedAt)
    return false;
  if (!s.review)
    return !s.supervisorArrived || s.ended;
  const auto &r = *s.review;
  const auto &c = r.clip;
  if (!r.referralId.empty()) {
    const auto it = std::find_if(
        referrals_.begin(), referrals_.end(),
        [&](const auto &entry) { return entry.caseId == r.referralId; });
    if (it == referrals_.end() || !it->stopSource || it->clips.empty() ||
        !r.releasedAt || !r.driver || !r.officer ||
        it->stopSource->reviewId != r.id ||
        it->stopSource->footageNotes != c.notes ||
        it->stopSource->reviewedAt != c.reviewedAt ||
        it->stopSource->releaseReason != r.releaseReason ||
        r.driver->grounds == StopGrounds::Declined ||
        r.officer->grounds != StopGrounds::Supports ||
        it->stopSource->referredAt != *r.releasedAt ||
        it->officerId != r.originalOfficer ||
        it->supervisorId != s.supervisorId || it->civilianId != s.civilianId ||
        c.finding != VideoFinding::Contradicts ||
        it->clips.front().recordingId != c.recordingId ||
        it->clips.front().frameCount != c.frameCount ||
        !v_.contains(it->caseId))
      return false;
    const auto &accounts = v_.at(it->caseId).witnesses;
    if (accounts.size() < 2 || accounts[0].account != r.driver->statement ||
        accounts[1].account != r.officer->statement)
      return false;
  }
  if (!s.supervisorArrived || !o_.contains(s.supervisorId) ||
      !o_.contains(r.originalOfficer) || r.originalOfficer == s.supervisorId ||
      r.id !=
          "stop-review/" + std::to_string(r.arrivedAt) + "/" + s.civilianId ||
      o_.at(s.supervisorId).agencyId != o_.at(r.originalOfficer).agencyId ||
      (!r.linkedIncident.empty() && !i_.contains(r.linkedIncident)) ||
      s.officerId != (r.takeoverAt ? s.supervisorId : r.originalOfficer) ||
      r.arrivedAt < s.startedAt || r.arrivedAt > s.updatedAt ||
      (r.driver && !validAccount(*r.driver, r.arrivedAt, s.updatedAt)) ||
      (r.officer && !validAccount(*r.officer, r.arrivedAt, s.updatedAt)))
    return false;
  const auto &original = o_.at(r.originalOfficer);
  if (!c.recordingId.empty() &&
      !(original.recordingId == c.recordingId &&
        original.recordingSince <= s.startedAt) &&
      std::none_of(recordings_.begin(), recordings_.end(),
                   [&](const auto &rec) {
                     return rec.recordingId == c.recordingId &&
                            rec.officerId == original.id &&
                            rec.start <= s.startedAt && rec.end >= s.startedAt;
                   }))
    return false;
  if (c.source != VideoSource::Body || c.wearerId != r.originalOfficer ||
      c.recordingId != s.initialRecording || c.startedAt != s.startedAt ||
      (c.frameCount && c.recordingId.empty()) ||
      (!r.missingReason.empty() &&
       (c.frameCount || !written(r.missingReason))) ||
      c.framesRead > c.frameCount ||
      (c.openedAt && (!c.frameCount || *c.openedAt < r.arrivedAt ||
                      *c.openedAt > s.updatedAt)) ||
      ((c.framesRead || c.awaitingPresentation) &&
       (!c.openedAt || c.lastFrameAt < *c.openedAt ||
        c.lastFrameAt > s.updatedAt)) ||
      (c.awaitingPresentation &&
       (c.reviewedAt || c.framesRead == c.frameCount)) ||
      bool(c.reviewedAt) != bool(c.finding))
    return false;
  if (c.finding &&
      (!c.openedAt || *c.reviewedAt <= *c.openedAt ||
       *c.reviewedAt > s.updatedAt || *c.finding < VideoFinding::Unavailable ||
       *c.finding > VideoFinding::Contradicts || c.notes.empty() ||
       (*c.finding != VideoFinding::Unavailable &&
        (c.framesRead != c.frameCount || c.lastFrameAt >= *c.reviewedAt))))
    return false;
  if ((r.takeoverAt || r.releasedAt) && !ready(r))
    return false;
  if (r.takeoverAt &&
      (!written(r.takeoverReason) || *r.takeoverAt < r.driver->at ||
       *r.takeoverAt < r.officer->at ||
       *r.takeoverAt < c.reviewedAt.value_or(0) || *r.takeoverAt > s.updatedAt))
    return false;
  return !r.releasedAt ||
         (s.ended && written(r.releaseReason) && *r.releasedAt == s.updatedAt);
}
} // namespace civic_sentinel
