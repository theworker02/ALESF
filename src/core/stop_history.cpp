#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool written(const std::string &s) {
  return s.size() <= 4096 &&
         s.find_first_not_of(" \r\t\n") != std::string::npos;
}
const ConductReferral *trigger(const std::vector<ConductReferral> &referrals,
                               const EntityId &id, const EntityId &actor,
                               Tick now) {
  for (const auto &r : referrals)
    if (r.caseId == id && r.stopSource && r.reason == Misconduct::FalseReport &&
        r.stage == ReviewStage::Corroborated && !r.clips.empty() &&
        r.updatedAt <= now && r.investigatorId == actor)
      return &r;
  return nullptr;
}
bool earlier(const ArchivedStop &s, const ConductReferral &r) {
  const auto start = r.clips.front().startedAt;
  return s.officerId == r.officerId && s.startedAt < start &&
         s.endedAt <= start;
}
bool authorized(const Officer &u) {
  return u.state == UnitState::Assigned && u.internalAffairs &&
         !u.restricted() && u.distressId.empty() && !u.response &&
         u.pursuitIncident.empty();
}
bool validProgress(const BodyCameraClip &c, Tick start, Tick now) {
  if (!c.requiresPlayback || c.source != VideoSource::Body ||
      c.framesRead > c.frameCount ||
      (c.openedAt &&
       (!c.frameCount || *c.openedAt < start || *c.openedAt > now)) ||
      ((c.framesRead || c.awaitingPresentation) &&
       (!c.openedAt || c.lastFrameAt < *c.openedAt || c.lastFrameAt > now)) ||
      (c.awaitingPresentation &&
       (c.framesRead >= c.frameCount || c.reviewedAt)) ||
      bool(c.finding) != bool(c.reviewedAt))
    return false;
  if (!c.finding)
    return true;
  return c.openedAt && *c.reviewedAt > *c.openedAt && *c.reviewedAt <= now &&
         *c.finding >= VideoFinding::Unavailable &&
         *c.finding <= VideoFinding::Contradicts && written(c.notes) &&
         (*c.finding == VideoFinding::Unavailable ||
          (c.framesRead == c.frameCount && *c.reviewedAt > c.lastFrameAt));
}
} // namespace

PatternSummary StopPatternReview::summary() const {
  PatternSummary result;
  for (const auto &s : stops) {
    if (!s.missingReason.empty())
      ++result.unavailable;
    else if (!s.clip.finding)
      ++result.pending;
    else
      switch (*s.clip.finding) {
      case VideoFinding::Supports:
        ++result.supporting;
        break;
      case VideoFinding::Contradicts:
        ++result.contradicting;
        break;
      case VideoFinding::Unclear:
        ++result.unclear;
        break;
      case VideoFinding::Unavailable:
        ++result.unavailable;
        break;
      }
  }
  return result;
}

void Simulation::archiveStop(const TrafficStop &s) {
  ArchivedStop a;
  a.id = "archive/" + std::to_string(history_.size() + 1);
  a.mediaKey = a.id;
  a.officerId = s.review ? s.review->originalOfficer : s.officerId;
  a.driverId = s.civilianId;
  a.vehicleId = s.vehicleId;
  a.recordingId = s.initialRecording;
  a.startedAt = s.startedAt;
  a.endedAt = s.updatedAt;
  a.statedReason = s.statedReason;
  a.documents = s.documents;
  a.roadside = s.roadside;
  a.trafficCaseIds = s.trafficCaseIds;
  if (s.review) {
    a.driver = s.review->driver;
    a.officer = s.review->officer;
    if (s.review->clip.frameCount) {
      a.mediaKey = s.review->id;
      a.frameCount = s.review->clip.frameCount;
    }
  }
  history_.push_back(std::move(a));
  const auto &record = history_.back();
  emit({SimulationEventKind::StopArchived, record.endedAt, record.id,
        record.officerId, record.mediaKey});
}

bool Simulation::beginPatternReview(const EntityId &id, const EntityId &actor,
                                    Tick now) {
  const auto *r = trigger(referrals_, id, actor, now);
  if (!r || !o_.contains(actor) ||
      std::any_of(patterns_.begin(), patterns_.end(),
                  [&](const auto &p) { return p.caseId == id; }))
    return false;
  auto &u = o_.at(actor);
  if (!u.internalAffairs || u.restricted() || u.state != UnitState::Available ||
      !u.distressId.empty() || u.response || cameraNeeded(u) ||
      u.activity == DutyActivity::NeglectingDuty)
    return false;
  StopPatternReview p;
  p.caseId = id;
  p.investigatorId = actor;
  p.officerId = r->officerId;
  p.startedAt = p.updatedAt = now;
  for (std::size_t i = 0; i < history_.size(); ++i) {
    const auto &s = history_[i];
    if (!earlier(s, *r))
      continue;
    HistoricalReview item;
    item.id = "lookback/" + id + "/" + s.id;
    item.archiveIndex = i;
    item.clip = {s.recordingId, s.officerId, s.startedAt,
                 CameraView::ExchangeVisible};
    item.clip.requiresPlayback = true;
    item.clip.frameCount = s.frameCount;
    if (s.recordingId.empty())
      item.missingReason = "No recording at stop start";
    p.stops.push_back(std::move(item));
  }
  if (p.stops.empty())
    return false;
  patterns_.push_back(std::move(p));
  u.state = UnitState::Assigned;
  u.activity = DutyActivity::Patrol;
  u.resumePatrolAt = 0;
  emit({SimulationEventKind::PatternReviewStarted, now, id, actor,
        r->officerId});
  return true;
}

HistoricalReview *Simulation::historyItem(const EntityId &id,
                                          const EntityId &actor, Tick now,
                                          StopPatternReview *&pattern) {
  if (!id.starts_with("lookback/"))
    return nullptr;
  for (auto &p : patterns_) {
    if (p.completedAt || p.updatedAt > now ||
        (!actor.empty() && p.investigatorId != actor) ||
        !authorized(o_.at(p.investigatorId)))
      continue;
    for (auto &item : p.stops)
      if (item.id == id) {
        pattern = &p;
        return &item;
      }
  }
  return nullptr;
}

bool Simulation::noteMissingHistory(const EntityId &id, const EntityId &actor,
                                    std::string reason, Tick now) {
  StopPatternReview *p = nullptr;
  auto *item = historyItem(id, actor, now, p);
  if (actor.empty() || !item || !written(reason) ||
      !item->missingReason.empty() || item->clip.frameCount)
    return false;
  item->missingReason = std::move(reason);
  p->updatedAt = now;
  emit({SimulationEventKind::StopFootageMissing, now, id, actor,
        item->missingReason});
  return true;
}

bool Simulation::finishPatternReview(const EntityId &id, const EntityId &actor,
                                     std::string notes, Tick now) {
  for (auto &p : patterns_) {
    if (p.caseId != id || p.investigatorId != actor || p.completedAt ||
        now < p.updatedAt || !authorized(o_.at(actor)) || !written(notes))
      continue;
    const auto result = p.summary();
    if (result.pending)
      return false;
    p.completedAt = p.updatedAt = now;
    p.notes = std::move(notes);
    o_.at(actor).state = UnitState::Available;
    emit({SimulationEventKind::PatternReviewCompleted, now, id, actor,
          result.repeated() ? "Repeated concerns documented"
                            : "No repeated concern established"});
    return true;
  }
  return false;
}

bool Simulation::validateHistory() const {
  std::unordered_map<EntityId, const RecordingInterval *> ended;
  for (const auto &rec : recordings_)
    ended.emplace(rec.recordingId, &rec);
  for (std::size_t i = 0; i < history_.size(); ++i) {
    const auto &s = history_[i];
    if (s.id != "archive/" + std::to_string(i + 1) ||
        !o_.contains(s.officerId) || s.startedAt > s.endedAt ||
        s.driverId.empty() || s.vehicleId.empty() ||
        s.statedReason.size() > 4096 ||
        s.documents < DocumentStatus::NotRequested ||
        s.documents > DocumentStatus::Invalid ||
        (s.frameCount ? (s.recordingId.empty() ||
                         !s.mediaKey.starts_with("stop-review/") ||
                         !s.mediaKey.ends_with("/" + s.driverId))
                      : s.mediaKey != s.id))
      return false;
    for (const auto *a : {&s.driver, &s.officer})
      if (*a &&
          (!written((*a)->statement) || (*a)->at < s.startedAt ||
           (*a)->at > s.endedAt || (*a)->grounds < StopGrounds::Supports ||
           (*a)->grounds > StopGrounds::Declined))
        return false;
    if (s.recordingId.empty())
      continue;
    const auto &u = o_.at(s.officerId);
    if (u.recordingId == s.recordingId && u.recordingSince <= s.startedAt)
      continue;
    auto it = ended.find(s.recordingId);
    if (it == ended.end() || it->second->officerId != s.officerId ||
        it->second->start > s.startedAt || it->second->end < s.startedAt)
      return false;
  }
  std::unordered_set<EntityId> cases, busy;
  for (const auto &r : referrals_)
    if (r.stage == ReviewStage::Reviewing)
      busy.insert(r.investigatorId);
  for (const auto &a : audits_)
    if (!a.clip.reviewedAt)
      busy.insert(a.supervisorId);
  for (const auto &[_, s] : t_)
    if (!s.ended)
      busy.insert(s.supervisorId);
  for (const auto &p : patterns_) {
    auto *r = trigger(referrals_, p.caseId, p.investigatorId, p.startedAt);
    if (!r || p.officerId != r->officerId || p.stops.empty() ||
        !cases.insert(p.caseId).second || p.updatedAt < p.startedAt ||
        !o_.contains(p.investigatorId))
      return false;
    if (p.completedAt) {
      if (*p.completedAt != p.updatedAt || !written(p.notes) ||
          p.summary().pending)
        return false;
    } else {
      const auto &u = o_.at(p.investigatorId);
      if (!u.internalAffairs || u.state != UnitState::Assigned || u.response ||
          !busy.insert(u.id).second)
        return false;
    }
    std::size_t n = 0;
    for (std::size_t i = 0; i < history_.size(); ++i) {
      const auto &s = history_[i];
      if (!earlier(s, *r))
        continue;
      if (n >= p.stops.size())
        return false;
      const auto &item = p.stops[n++];
      const auto &c = item.clip;
      if (item.archiveIndex != i ||
          item.id != "lookback/" + p.caseId + "/" + s.id ||
          c.wearerId != s.officerId || c.recordingId != s.recordingId ||
          c.startedAt != s.startedAt ||
          (s.frameCount && c.frameCount != s.frameCount) ||
          (s.recordingId.empty() && item.missingReason.empty()) ||
          (!item.missingReason.empty() &&
           (c.frameCount || !written(item.missingReason))) ||
          !validProgress(c, p.startedAt, p.updatedAt))
        return false;
    }
    if (n != p.stops.size())
      return false;
  }
  return true;
}
} // namespace civic_sentinel
