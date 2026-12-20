#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>
namespace civic_sentinel {
namespace {
BodyCameraClip *getClip(ConductReferral *r, const EntityId &id) {
  if (r)
    for (auto &c : r->clips)
      if (c.recordingId == id)
        return &c;
  return nullptr;
}
bool supports(const ConductReferral &r) {
  return r.recordSupports ||
         std::any_of(r.clips.begin(), r.clips.end(), [](const auto &c) {
           return c.finding == VideoFinding::Supports;
         });
}
} // namespace
ConductReferral *Simulation::reviewFor(const EntityId &id,
                                       const EntityId &actor, Tick now) {
  for (auto n : pendingReviews_) {
    auto &r = referrals_[n];
    if (r.caseId == id && r.stage == ReviewStage::Reviewing &&
        r.investigatorId == actor && now >= r.updatedAt &&
        o_.at(actor).distressId.empty())
      return &r;
  }
  return nullptr;
}

Simulation::Playback Simulation::playbackFor(const EntityId &id,
                                             const EntityId &actor,
                                             const EntityId &recording,
                                             Tick now) {
  StopPatternReview *pattern = nullptr;
  if (auto *item = historyItem(id, actor, now, pattern)) {
    if (actor.empty() || !item->clip.frameCount ||
        item->clip.recordingId != recording)
      return {};
    return {&item->clip, &pattern->updatedAt, nullptr,
            &history_[item->archiveIndex].mediaKey};
  }
  if (auto *s = stopForReview(id)) {
    if (!reviewingStop(*s, actor, now) || s->review->takeoverAt ||
        s->review->clip.recordingId != recording || !s->review->clip.frameCount)
      return {};
    auto &stop = t_.at(s->civilianId);
    return {&stop.review->clip, &stop.updatedAt, nullptr};
  }
  if (auto *r = reviewFor(id, actor, now)) {
    auto *clip = getClip(r, recording);
    // Authorize with the IA case, decode using the original frozen segment.
    const auto *key = r->stopSource && clip && clip == &r->clips.front()
                          ? &r->stopSource->reviewId
                          : nullptr;
    return {clip, &r->updatedAt, nullptr, key};
  }
  for (auto n : pendingAudits_) {
    auto &a = audits_[n];
    if (a.id == id && !actor.empty() && a.supervisorId == actor &&
        a.clip.recordingId == recording && a.updatedAt <= now &&
        o_.at(actor).distressId.empty())
      return {&a.clip, &a.updatedAt, &a};
  }
  return {};
}

bool Simulation::requestPreservation(const EntityId &id,const EntityId &recording,Tick now) {
  if (recording.size()>512 || recording.find_first_not_of(" \t\r\n")==recording.npos) return false;
  for (auto n:pendingReviews_) {
    auto &r=referrals_[n];
    if (id.empty() || r.caseId!=id || now<r.updatedAt) continue;
    for (const auto &h:r.holds) if(h.recording==recording)return false;
    auto *clip=getClip(&r,recording);
    if(clip && (clip->frameCount||clip->reviewedAt)) return false;
    r.holds.push_back({recording,{},now});
    r.updatedAt=now;
    emit({SimulationEventKind::HoldRequested,now,id,recording,"request retention"});
    return true;
  }
  return false;
}
bool Simulation::unavailableFootage(const EntityId &id,const EntityId &recording,EntityId reason,Tick now) {
  if (reason.size()>1024 || reason.find_first_not_of(" \t\r\n")==reason.npos) return false;
  for(auto n:pendingReviews_) {
    auto &r=referrals_[n];
    if(r.caseId!=id || now<r.updatedAt)continue;
    for(auto &h:r.holds)if(h.recording==recording && !h.retained && h.unavailableReason.empty()){
      h.unavailableReason=std::move(reason);
      r.updatedAt=h.answered=now;
      emit({SimulationEventKind::HoldUnavailable,now,id,recording,"unavailable"});
      return true;
    }
  }
  return false;
}
bool Simulation::attachFootage(const EntityId &id, VideoSource source,
                               EntityId recording, EntityId owner,
                               std::size_t frames, Tick now) {
  if (id.empty() || recording.empty() || owner.empty() || !frames ||
      source < VideoSource::Body || source > VideoSource::Civilian)
    return false;
  StopPatternReview *pattern = nullptr;
  if (auto *item = historyItem(id, {}, now, pattern)) {
    auto &c = item->clip;
    if (source != VideoSource::Body || c.wearerId != owner ||
        c.recordingId != recording || c.frameCount ||
        !item->missingReason.empty())
      return false;
    c.frameCount = frames;
    pattern->updatedAt = now;
    emit({SimulationEventKind::FootagePreserved, now, recording, owner, id});
    return true;
  }
  if (auto *s = stopForReview(id)) {
    const auto &r = *s->review;
    if (!reviewingStop(*s, s->supervisorId, now) || r.takeoverAt ||
        !r.missingReason.empty() || r.clip.frameCount ||
        source != VideoSource::Body || owner != r.originalOfficer ||
        recording != r.clip.recordingId)
      return false;
    auto &stop = t_.at(s->civilianId);
    stop.review->clip.frameCount = frames;
    stop.updatedAt = now;
    emit({SimulationEventKind::FootagePreserved, now, recording, owner, id});
    return true;
  }
  for (auto n : pendingAudits_) {
    auto &a = audits_[n];
    if (a.id != id)
      continue;
    if (source != VideoSource::Body || a.clip.recordingId != recording ||
        a.clip.wearerId != owner || a.updatedAt > now || a.clip.frameCount)
      return false;
    a.clip.frameCount = frames;
    a.updatedAt = now;
    return true;
  }
  for (auto n : pendingReviews_) {
    auto &r = referrals_[n];
    if (r.caseId != id || r.updatedAt > now)
      continue;
    for (const auto &h:r.holds)
      if (h.recording==recording && !h.unavailableReason.empty()) return false;
    Tick start = r.at;
    if (source == VideoSource::Body) {
      auto it = std::find_if(
          recordings_.begin(), recordings_.end(), [&](const auto &rec) {
            return rec.recordingId == recording && rec.officerId == owner &&
                   rec.start <= r.at && rec.end >= r.at && rec.end <= now;
          });
      if (it == recordings_.end())
        return false;
      start = it->start;
    }
    auto *c = getClip(&r, recording);
    if (c) {
      if (c->frameCount || c->openedAt || c->reviewedAt ||
          c->wearerId != owner || c->source != source)
        return false;
    } else {
      r.clips.push_back({recording, owner, start, CameraView::ExchangeVisible});
      c = &r.clips.back();
    }
    c->frameCount = frames;
    c->source = source;
    c->requiresPlayback = true;
    for (auto &h:r.holds) if (h.recording==recording) {
      h.retained=true;
      h.answered=now;
    }
    r.updatedAt = now;
    emit({SimulationEventKind::FootagePreserved, now, recording, owner, id});
    return true;
  }
  return false;
}

bool Simulation::openFootage(const EntityId &id, const EntityId &actor,
                             const EntityId &recording, Tick now) {
  auto [c, updated, audit, key] = playbackFor(id, actor, recording, now);
  if (!c || c->openedAt || c->reviewedAt)
    return false;
  c->openedAt = now;
  c->requiresPlayback = true;
  *updated = now;
  emit({SimulationEventKind::FootageOpened, now, id, actor, recording});
  return true;
}

std::optional<VideoFrame>
Simulation::readFootageFrame(const EntityId &id, const EntityId &actor,
                             const EntityId &recording, Tick now) {
  auto [c, updated, audit, key] = playbackFor(id, actor, recording, now);
  if (!c || !frameReader_ || !c->openedAt || c->reviewedAt ||
      c->framesRead >= c->frameCount ||
      (c->framesRead && c->lastFrameAt >= now))
    return std::nullopt;
  auto frame = frameReader_(key ? *key : id, recording, c->framesRead);
  if (!frame || !frame->width || !frame->height || frame->width > 8192 ||
      frame->height > 8192 ||
      frame->rgba.size() != std::size_t(frame->width) * frame->height * 4)
    return std::nullopt;
  c->awaitingPresentation = true;
  c->lastFrameAt = *updated = now;
  return frame;
}

bool Simulation::confirmFramePresented(const EntityId &id,
                                       const EntityId &actor,
                                       const EntityId &recording,
                                       std::size_t frameIndex, Tick now) {
  auto [c, updated, audit, key] = playbackFor(id, actor, recording, now);
  if (!c || !c->awaitingPresentation || c->reviewedAt ||
      c->framesRead != frameIndex || c->framesRead >= c->frameCount)
    return false;
  c->awaitingPresentation = false;
  ++c->framesRead;
  c->lastFrameAt = *updated = now;
  return true;
}

bool Simulation::recordVideoFinding(const EntityId &id, const EntityId &actor,
                                    const EntityId &recording,
                                    VideoFinding finding, std::string notes,
                                    Tick now, Misconduct suspected) {
  auto [c, updated, audit, key] = playbackFor(id, actor, recording, now);
  if (audit && (suspected < Misconduct::DutyNeglect ||
                suspected > Misconduct::SupervisorObservation))
    return false;
  if (!c || !c->openedAt || c->reviewedAt ||
      notes.find_first_not_of(" \r\t\n") == std::string::npos ||
      notes.size() > 4096 || finding < VideoFinding::Unavailable ||
      finding > VideoFinding::Contradicts || now <= *c->openedAt ||
      (finding != VideoFinding::Unavailable &&
       (!c->frameCount || c->framesRead != c->frameCount ||
        now <= c->lastFrameAt)) ||
      (c->view == CameraView::Obstructed &&
       (finding == VideoFinding::Supports ||
        finding == VideoFinding::Contradicts)))
    return false;
  c->finding = finding;
  c->awaitingPresentation = false;
  c->notes = std::move(notes);
  c->reviewedAt = *updated = now;
  c->reviewedView =
      finding == VideoFinding::Supports      ? CameraView::SupportsAllegation
      : finding == VideoFinding::Unavailable ? CameraView::None
                                             : CameraView::Obstructed;
  if (!audit && !stopForReview(id) && !id.starts_with("lookback/") &&
      finding != VideoFinding::Unavailable)
    addEvidence(id, recording + " " + c->notes,
                finding == VideoFinding::Supports ? .9 : 0.);
  emit({SimulationEventKind::FootageReviewed, now, id, actor, recording});
  if (audit)
    completeAudit(*audit, suspected, now);
  return true;
}

bool Simulation::finishInquiry(const EntityId &id, const EntityId &actor,
                               bool corroborated, std::string notes, Tick now) {
  auto *r = reviewFor(id, actor, now);
  if (!r || notes.empty() || notes.size() > 4096 || now <= r->updatedAt ||
      (corroborated && !supports(*r)))
    return false;
  if (corroborated && r->stopSource &&
      r->clips.front().finding == VideoFinding::Unavailable)
    return false;
  for (const auto &h:r->holds)
    if (!h.retained && h.unavailableReason.empty()) return false;
  for (const auto &c : r->clips)
    if (!c.reviewedAt)
      return false;
  r->stage =
      corroborated ? ReviewStage::Corroborated : ReviewStage::Inconclusive;
  r->updatedAt = now;
  r->findingNotes = std::move(notes);
  o_.at(actor).state = UnitState::Available;
  v_.at(id).state = IncidentState::Resolved;
  std::erase_if(pendingReviews_, [&](auto n) { return &referrals_[n] == r; });
  emit({SimulationEventKind::InternalAffairsFinding, now, id, actor,
        r->findingNotes});
  if (corroborated && r->stopSource &&
      std::any_of(history_.begin(), history_.end(), [&](const auto &s) {
        return s.officerId == r->officerId &&
               s.endedAt <= r->clips.front().startedAt &&
               s.startedAt < r->clips.front().startedAt;
      }))
    emit({SimulationEventKind::PatternReviewAvailable, now, id, actor,
          r->officerId});
  return true;
}

bool Simulation::validateMedia() const {
  std::unordered_set<EntityId> ids;
  for (const auto &rec : recordings_)
    if (rec.recordingId.empty() || !ids.insert(rec.recordingId).second ||
        rec.start > rec.end || !o_.contains(rec.officerId) ||
        a_.at(o_.at(rec.officerId).agencyId).service != Service::Police)
      return false;
  for (const auto &[_, u] : o_)
    if (ids.contains(u.recordingId))
      return false;
  for (const auto &[_, call] : i_)
    for (const auto &id : call.abandonedBy)
      if (!o_.contains(id) || std::find(call.assignedOfficerIds.begin(),
                                        call.assignedOfficerIds.end(),
                                        id) != call.assignedOfficerIds.end())
        return false;
  for (const auto &r : referrals_) {
    std::unordered_set<EntityId> requested;
    for(const auto &h:r.holds){
      if(h.recording.empty() || !requested.insert(h.recording).second ||
         h.requested<r.at || h.requested>r.updatedAt ||
         (h.retained && !h.unavailableReason.empty()) ||
         ((h.retained || !h.unavailableReason.empty()) ?
           (h.answered<h.requested || h.answered>r.updatedAt) : h.answered!=0)) return false;
      if(h.retained && std::none_of(r.clips.begin(),r.clips.end(),[&](const auto &clip){
        return clip.recordingId==h.recording && clip.frameCount;
      })) return false;
    }
    if ((!r.incidentId.empty() && !i_.contains(r.incidentId)) ||
        (r.recordSupports &&
         (r.record.empty() || (r.reason != Misconduct::FalseReport &&
                               r.reason != Misconduct::DutyNeglect &&
                               r.reason != Misconduct::CameraDeactivation))))
      return false;
    for (const auto &c : r.clips) {
      if (c.source < VideoSource::Body || c.source > VideoSource::Civilian ||
          c.framesRead > c.frameCount ||
          (c.openedAt && (*c.openedAt < r.at || *c.openedAt > r.updatedAt ||
                          r.investigatorId.empty())) ||
          (c.awaitingPresentation &&
           (c.framesRead >= c.frameCount || c.reviewedAt)) ||
          ((c.framesRead || c.awaitingPresentation) &&
           (!c.openedAt || c.lastFrameAt < *c.openedAt ||
            c.lastFrameAt > r.updatedAt)) ||
          (c.frameCount && c.reviewedAt && !c.finding))
        return false;
      if (c.finding &&
          (!c.openedAt || !c.reviewedAt || *c.reviewedAt <= *c.openedAt ||
           c.notes.empty() || *c.finding < VideoFinding::Unavailable ||
           *c.finding > VideoFinding::Contradicts ||
           ((*c.finding == VideoFinding::Supports) !=
            (c.reviewedView == CameraView::SupportsAllegation)) ||
           (*c.finding != VideoFinding::Unavailable &&
            (!c.frameCount || c.framesRead != c.frameCount ||
             c.lastFrameAt >= *c.reviewedAt))))
        return false;
    }
  }
  return true;
}
} // namespace civic_sentinel
