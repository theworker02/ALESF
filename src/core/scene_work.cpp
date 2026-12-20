#include "civic_sentinel/core/simulation.hpp"
#include <limits>
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool usable(const EntityId &v) {
  return v.size() <= 1024 && v.find_first_not_of(" \t\r\n") != v.npos &&
         v.find('\0') == v.npos;
}
SceneWork &touch(Incident &c, Tick now) {
  if (!c.work)
    c.work.emplace();
  c.work->updated = now;
  return *c.work;
}
bool aiding(const SceneWork &w) {
  return !w.aid.empty() && w.aid.back().result == AidResult::Active;
}
bool reconcile(const SceneWork &w, bool closing) {
  std::unordered_set<EntityId> inside;
  for (const auto &e : w.access) {
    if (e.entering ? !inside.insert(e.visitor).second
                   : !inside.erase(e.visitor))
      return false;
  }
  return !closing || inside.empty();
}
} // namespace
bool Simulation::canWork(const EntityId &id, const EntityId &actor,
                         Tick now) const {
  if (!onScene(id, actor, now))
    return false;
  const auto &c = i_.at(id);
  return !c.visit && !c.follow && c.state == IncidentState::Active &&
         (!c.work || c.work->updated <= now);
}
bool Simulation::workReady(const Incident &c, Tick now) const {
  if (!c.work)
    return true;
  const auto &w = *c.work;
  for (const auto &l : w.locations)
    if (l.result != SceneWork::Evacuation::Accounted)
      return false;
  for (const auto &p : w.posts)
    if (p.accessible && p.officer.empty())
      return false;
  return now >= w.updated && !aiding(w) && !w.dialogueOpen &&
         (w.restrictedPath.empty() || w.cleared) && reconcile(w, true);
}
bool Simulation::validateWork(const Incident &c, Tick now) const {
  if (c.conflictingAlarmReport &&
      (c.kind != IncidentKind::BusinessPanic || c.verifiedFalseAlarm))
    return false;
  if (!c.work)
    return true;
  const auto &w = *c.work;
  auto valid = [&](Tick t) { return t >= c.reportedAt && t <= w.updated; };
  auto assigned = [&](const EntityId &id) {
    return o_.contains(id) && o_.at(id).response &&
           o_.at(id).response->incidentId == c.id &&
           o_.at(id).response->phase == ResponsePhase::OnScene;
  };
  if (w.updated > now || w.updated < c.reportedAt || c.visit || c.follow ||
      (c.state == IncidentState::Resolved && !workReady(c, c.resolvedAt)) ||
      !reconcile(w, false))
    return false;
  Tick last = c.reportedAt;
  for (const auto &e : w.access) {
    if (!usable(e.visitor) || !o_.contains(e.recorder) || !valid(e.at) ||
        e.at < last)
      return false;
    last = e.at;
  }
  for (const auto &p : w.parties)
    if (c.kind != IncidentKind::Disturbance || !usable(p.person) ||
        !o_.contains(p.officer) || !valid(p.at) ||
        (p.injured && c.careRequestedBy.empty()))
      return false;
  for (const auto &p : w.claims)
    if (c.kind != IncidentKind::Crime || !v_.contains(p.investigation) ||
        !usable(p.claimant) || !usable(p.description) || !usable(p.item) ||
        !valid(p.at))
      return false;
  last = c.reportedAt;
  for (const auto &a : w.aid) {
    if (!o_.contains(a.responder) || a.started < last ||
        a.started > a.updated || !valid(a.updated) ||
        a.result < AidResult::Active || a.result > AidResult::Completed ||
        c.careRequestedBy.empty() ||
        (a.result == AidResult::Active &&
         (&a != &w.aid.back() || !assigned(a.responder) ||
          !c.careAcceptedBy.empty())))
      return false;
    last = a.updated;
  }
  if (w.fireLead.empty() != w.accessRoute.empty() ||
      (!w.fireLead.empty() &&
       (!c.requiresFire || !o_.contains(w.fireLead) ||
        a_.at(o_.at(w.fireLead).agencyId).service != Service::Fire)))
    return false;
  if (w.restrictedPath.empty()) {
    if (!w.authority.empty() || !w.guard.empty() || w.cleared)
      return false;
  } else if (!usable(w.restrictedPath) || !usable(w.authority) ||
             (!w.guard.empty() && !assigned(w.guard)) ||
             (w.cleared && !w.guard.empty()))
    return false;
  if ((!w.communicator.empty() &&
       (!w.dialogueOpen || !assigned(w.communicator))) ||
      (!w.draft.empty() && (w.communicator.empty() || !usable(w.draft))) ||
      (w.channel && !c.hasHostages &&
       c.kind != IncidentKind::HostageSituation) ||
      (!w.channel && (w.dialogueOpen || !w.commitments.empty())))
    return false;
  for (const auto &term : w.commitments)
    if (!usable(term))
      return false;
  return true;
}

bool Simulation::alarmCallback(const EntityId &id, const EntityId &business,
                               bool authorized, bool danger, Tick now) {
  if ((!authorized && !danger) || !i_.contains(id))
    return false;
  auto &c = i_.at(id);
  if (c.kind != IncidentKind::BusinessPanic || c.panicSource != business ||
      c.state == IncidentState::Resolved || now < c.reportedAt ||
      now < c.revisedAt)
    return false;
  if (!danger)
    return confirmFalseAlarm(id, now);
  if (c.conflictingAlarmReport)
    return false;
  c.conflictingAlarmReport = true;
  emit({SimulationEventKind::AlarmConflict, now, id, business,
        "Independent danger reported"});
  return true;
}

bool Simulation::reportProperty(const EntityId &id, const EntityId &actor,
                                PropertyClaim p) {
  if (!canWork(id, actor, p.at) || !usable(p.investigation) ||
      !usable(p.item) || !usable(p.claimant) || !usable(p.description))
    return false;
  auto &c = i_.at(id);
  if (c.kind != IncidentKind::Crime)
    return false;
  if (c.work)
    for (const auto &prev : c.work->claims) {
      if (prev.investigation != p.investigation ||
          (prev.item == p.item && prev.claimant == p.claimant))
        return false;
    }
  if (!c.work || c.work->claims.empty()) {
    Investigation investigation;
    investigation.id = p.investigation;
    investigation.agencyId = o_.at(actor).agencyId;
    investigation.offense = "Reported property loss";
    if (!openInvestigation(std::move(investigation)))
      return false;
  } else if (v_.at(p.investigation).state == IncidentState::Resolved)
    return false;
  touch(c, p.at).claims.push_back(p);
  emit({SimulationEventKind::PropertyReported, p.at, id, p.investigation,
        "Ownership unverified"});
  return true;
}
std::optional<Disposition> Simulation::assessNoise(const EntityId &id,
                                                   ConductReport r,
                                                   Tick observed, Tick now) {
  if (!canWork(id, r.officerId, now) ||
      i_.at(id).kind != IncidentKind::Disturbance || r.at != now ||
      observed > now ||
      (r.conduct != Conduct::Peaceful && r.conduct != Conduct::LoudSpeech &&
       r.conduct != Conduct::UnreasonableNoise))
    return {};
  if (observed != now)
    return Disposition::Investigate;
  return reviewConduct(id, r);
}
bool Simulation::separateParty(const EntityId &id, PartyAssessment p) {
  if (!canWork(id, p.officer, p.at) || !usable(p.person))
    return false;
  auto &c = i_.at(id);
  if (c.kind != IncidentKind::Disturbance)
    return false;
  if (c.work)
    for (const auto &prior : c.work->parties)
      if (prior.person == p.person && prior.at >= p.at)
        return false;
  if (p.injured && c.careRequestedBy.empty() &&
      !requestCare(id, p.officer, p.at))
    return false;
  touch(c, p.at).parties.push_back(p);
  emit({SimulationEventKind::PartyAssessed, p.at, id, p.officer,
        p.acceptedSeparation ? "separate contact" : "separation declined"});
  return true;
}
std::optional<std::size_t> Simulation::startAid(const EntityId &id,
                                                const EntityId &actor,
                                                bool authorized,
                                                bool accessible, Tick now) {
  if (!authorized || !accessible || !canWork(id, actor, now))
    return {};
  auto &c = i_.at(id);
  if ((c.work && aiding(*c.work)) || !c.careAcceptedBy.empty() ||
      now < c.careUpdatedAt)
    return {};
  if (c.careRequestedBy.empty() && !requestCare(id, actor, now))
    return {};
  auto &w = touch(c, now);
  w.aid.push_back({actor, now, now});
  const auto token = w.aid.size();
  emit({SimulationEventKind::AidChanged, now, id, actor, "started"});
  return token;
}
bool Simulation::finishAid(const EntityId &id, const EntityId &actor,
                           std::size_t token, bool safe, bool completed,
                           Tick now) {
  if (!canWork(id, actor, now))
    return false;
  auto &w = i_.at(id).work;
  if (!w || !aiding(*w) || token != w->aid.size() ||
      w->aid.back().responder != actor)
    return false;
  auto &a = w->aid.back();
  a.result = safe && completed ? AidResult::Completed : AidResult::Interrupted;
  a.updated = w->updated = now;
  emit({SimulationEventKind::AidChanged, now, id, actor,
        safe && completed ? "completed" : "interrupted"});
  return true;
}

bool Simulation::transferFireLead(const EntityId &id, const EntityId &actor,
                                  const EntityId &fire, EntityId route,
                                  Tick now) {
  if (!canWork(id, actor, now) || sceneLead(id) != actor ||
      !o_.contains(fire) || !usable(route))
    return false;
  auto &c = i_.at(id);
  const auto &u = o_.at(fire);
  if (!c.requiresFire || (c.work && !c.work->fireLead.empty()) ||
      a_.at(u.agencyId).service != Service::Fire || !u.response ||
      u.response->incidentId != id ||
      u.response->phase != ResponsePhase::OnScene ||
      u.response->updatedAt > now)
    return false;
  auto &w = touch(c, now);
  w.fireLead = fire;
  w.accessRoute = route;
  emit({SimulationEventKind::FireHandoff, now, id, fire, route});
  return true;
}
bool Simulation::restrictPath(const EntityId &id, const EntityId &actor,
                              EntityId path, EntityId authority, Tick now) {
  if (!canWork(id, actor, now) || !usable(path) || !usable(authority))
    return false;
  auto &c = i_.at(id);
  if (c.work && !c.work->restrictedPath.empty())
    return false;
  auto &w = touch(c, now);
  w.guard = actor;
  w.restrictedPath = path;
  w.authority = authority;
  emit({SimulationEventKind::PathRestricted, now, id, authority, path});
  return true;
}
bool Simulation::pathRestricted(const EntityId &path) const {
  if (path.empty())
    return false;
  for (const auto &[_, c] : i_)
    if (c.work && c.work->restrictedPath == path && !c.work->cleared)
      return true;
  return false;
}
bool Simulation::acceptGuard(const EntityId &id, const EntityId &actor,
                             Tick now) {
  if (!canWork(id, actor, now))
    return false;
  auto &w = i_.at(id).work;
  if (!w || w->restrictedPath.empty() || w->cleared || !w->guard.empty())
    return false;
  w->guard = actor;
  w->updated = now;
  emit({SimulationEventKind::GuardAccepted, now, id, actor, w->restrictedPath});
  return true;
}
bool Simulation::clearPath(const EntityId &id, const EntityId &authority,
                           const EntityId &path, Tick now) {
  if (!i_.contains(id))
    return false;
  auto &w = i_.at(id).work;
  if (!w || w->updated > now || w->authority != authority ||
      w->restrictedPath != path || w->cleared || !onScene(id, w->guard, now))
    return false;
  w->cleared = true;
  w->guard.clear();
  w->updated = now;
  emit({SimulationEventKind::PathCleared, now, id, authority, path});
  return true;
}
bool Simulation::logAccess(const EntityId &id, const EntityId &actor,
                           EntityId visitor, bool entering, bool authorized,
                           Tick now) {
  if (!canWork(id, actor, now) || !usable(visitor) || (entering && !authorized))
    return false;
  auto &c = i_.at(id);
  bool inside = false;
  if (c.work)
    for (auto it = c.work->access.rbegin(); it != c.work->access.rend(); ++it)
      if (it->visitor == visitor) {
        inside = it->entering;
        break;
      }
  if (inside == entering)
    return false;
  touch(c, now).access.push_back({visitor, actor, now, entering});
  emit({SimulationEventKind::AccessRecorded, now, id, actor,
        entering ? "entered" : "exited"});
  return true;
}

bool Simulation::connectNegotiator(const EntityId &id, const EntityId &actor,
                                   unsigned previous, Tick now) {
  if (!canWork(id, actor, now) ||
      previous == std::numeric_limits<unsigned>::max())
    return false;
  auto &c = i_.at(id);
  if ((!c.hasHostages && c.kind != IncidentKind::HostageSituation) ||
      previous != (c.work ? c.work->channel : 0) ||
      (previous && (!c.work->dialogueOpen || !c.work->communicator.empty())))
    return false;
  auto &w = touch(c, now);
  w.communicator = actor;
  w.dialogueOpen = true;
  ++w.channel;
  emit({SimulationEventKind::NegotiationChanged, now, id, actor, "connected"});
  return true;
}
bool Simulation::proposeCommitment(const EntityId &id, const EntityId &actor,
                                   unsigned channel, EntityId terms, Tick now) {
  if (!canWork(id, actor, now) || !usable(terms))
    return false;
  auto &w = i_.at(id).work;
  if (!w || w->communicator != actor || w->channel != channel ||
      !w->draft.empty())
    return false;
  w->updated = now;
  w->draft = std::move(terms);
  emit({SimulationEventKind::NegotiationChanged, now, id, actor, "proposal"});
  return true;
}
bool Simulation::answerCommitment(const EntityId &id, const EntityId &actor,
                                  unsigned channel, bool confirmed, Tick now) {
  if (!canWork(id, actor, now))
    return false;
  auto &w = i_.at(id).work;
  if (!w || w->communicator != actor || w->channel != channel ||
      w->draft.empty())
    return false;
  if (confirmed)
    w->commitments.push_back(w->draft);
  w->draft.clear();
  w->updated = now;
  emit({SimulationEventKind::NegotiationChanged, now, id, actor,
        confirmed ? "confirmed" : "declined"});
  return true;
}
bool Simulation::endDialogue(const EntityId &id, const EntityId &actor,
                             unsigned channel, bool resolved, Tick now) {
  if (!canWork(id, actor, now))
    return false;
  auto &w = i_.at(id).work;
  if (!w || w->communicator != actor || w->channel != channel ||
      (resolved && !w->draft.empty()))
    return false;
  w->communicator.clear();
  w->draft.clear();
  w->updated = now;
  w->dialogueOpen = !resolved;
  emit({SimulationEventKind::NegotiationChanged, now, id, actor,
        resolved ? "closed" : "disconnected"});
  return true;
}
void Simulation::interruptWork(Incident &c, const EntityId &actor, Tick now) {
  if (!c.work)
    return;
  auto &w = *c.work;
  for (auto &post : w.posts)
    if (post.officer == actor) {
      post.officer.clear();
      w.updated = now;
      emit({SimulationEventKind::PostChanged, now, c.id, {}, post.point});
    }
  if (aiding(w) && w.aid.back().responder == actor) {
    w.aid.back().result = AidResult::Interrupted;
    w.updated = w.aid.back().updated = now;
    emit({SimulationEventKind::AidChanged, now, c.id, actor, "interrupted"});
  }
  if (w.communicator == actor) {
    w.communicator.clear();
    w.draft.clear();
    w.updated = now;
    emit({SimulationEventKind::NegotiationChanged, now, c.id, actor,
          "disconnected"});
  }
  if (w.guard == actor) {
    w.guard.clear();
    w.updated = now;
    emit({SimulationEventKind::GuardRequired, now, c.id, actor,
          w.restrictedPath});
  }
}
} // namespace civic_sentinel
