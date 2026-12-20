#include "civic_sentinel/core/simulation.hpp"
#include <algorithm>
#include <unordered_set>
namespace civic_sentinel {
namespace {
bool named(const EntityId &s) {
  return s.size() <= 512 && s.find_first_not_of(" \n\r\t") != s.npos &&
         s.find('\0') == s.npos;
}
bool pending(const SafeCallback &c) {
  return c.state == CallbackState::Pending || c.state == CallbackState::Ready;
}
} // namespace
bool Simulation::validateFollowUp(const Investigation &f, Tick now) const {
  std::unordered_set<EntityId> people, keys;
  for (const auto &c : f.callbacks) {
    if (!named(c.person) || !named(c.medium) || c.latest < c.earliest ||
        c.updated > now || c.state < CallbackState::Pending ||
        c.state > CallbackState::Delivered ||
        (pending(c) && !people.insert(c.person).second) ||
        ((c.state == CallbackState::Ready ||
          c.state == CallbackState::Delivered) &&
         (c.updated < c.earliest || c.updated > c.latest)))
      return false;
  }
  for (const auto &l : f.leads) {
    if (!named(l.key) || !named(l.skill) || !keys.insert(l.key).second ||
        l.updated > now || l.state < LeadState::Offered ||
        l.state > LeadState::Complete ||
        (l.state == LeadState::Queued
             ? !l.investigator.empty()
             : (!o_.contains(l.investigator) || l.updated >= l.deadline)))
      return false;
  }
  for (std::size_t n = 0; n < f.witnesses.size(); ++n) {
    const auto &w = f.witnesses[n];
    if ((w.previous && (*w.previous >= n ||
                        f.witnesses[*w.previous].witnessId != w.witnessId ||
                        f.witnesses[*w.previous].recordedAt > w.recordedAt)) ||
        (w.observedAt && *w.observedAt > w.recordedAt) ||
        w.readback < Readback::Pending || w.readback > Readback::Declined ||
        (w.readback == Readback::Pending
             ? w.confirmedAt != 0
             : (w.confirmedAt < w.recordedAt || w.confirmedAt > now)))
      return false;
  }
  return true;
}
bool Simulation::scheduleCallback(const EntityId &id, SafeCallback c,
                                  Tick now) {
  if (!v_.contains(id) || !named(c.person) || !named(c.medium) ||
      c.earliest < now || c.latest < c.earliest ||
      c.state != CallbackState::Pending)
    return false;
  auto &f = v_.at(id);
  if (f.state == IncidentState::Resolved)
    return false;
  for (const auto &old : f.callbacks)
    if (old.person == c.person && pending(old))
      return false;
  c.updated = now;
  f.callbacks.push_back(c);
  return true;
}
bool Simulation::answerCallback(const EntityId &id, std::size_t index,
                                bool delivered, Tick now) {
  if (!v_.contains(id) || index >= v_.at(id).callbacks.size())
    return false;
  auto &f = v_.at(id);
  auto &c = f.callbacks[index];
  if (!pending(c) || c.updated > now ||
      (delivered && (c.state != CallbackState::Ready || now > c.latest ||
                     f.state == IncidentState::Resolved)))
    return false;
  c.state = delivered ? CallbackState::Delivered : CallbackState::Withdrawn;
  c.updated = now;
  if (!delivered)
    emit({SimulationEventKind::CallbackWithdrawn,
          now,
          id,
          {},
          std::to_string(index)});
  return true;
}
bool Simulation::requestClarification(const EntityId &id, std::size_t version) {
  if (!i_.contains(id) || !i_.at(id).visit)
    return false;
  auto &v = *i_.at(id).visit;
  const auto &accounts = v_.at(v.investigation).witnesses;
  if (v.outcome != VisitOutcome::Pending || v.clarification ||
      version >= accounts.size() || accounts[version].witnessId != v.witness)
    return false;
  for (auto n = version + 1; n < accounts.size(); ++n)
    if (accounts[n].witnessId == v.witness)
      return false;
  v.clarification = version;
  return true;
}
bool Simulation::changeInterviewRole(const EntityId &id, const EntityId &actor,
                                     InterviewRole role, Tick now) {
  if (!onScene(id, actor, now) || !i_.at(id).visit)
    return false;
  auto &v = *i_.at(id).visit;
  if (v.outcome != VisitOutcome::Pending || now < v.roleAt ||
      v.role == InterviewRole::Refused ||
      (v.support && v.support->requestedAt > now))
    return false;
  if (role == InterviewRole::Refused) {
    if (!cancelWitnessVisit(id, now))
      return false;
  } else if (role == InterviewRole::PermissionPending) {
    if (v.role == role)
      return false;
  } else if (role != InterviewRole::Subject ||
             v.role != InterviewRole::PermissionPending)
    return false;
  v.role = role;
  v.roleAt = now;
  if (role == InterviewRole::PermissionPending)
    emit({SimulationEventKind::InterviewPaused, now, id, actor,
          "check permissions"});
  return true;
}
bool Simulation::confirmAccount(const EntityId &id, std::size_t n,
                                const EntityId &person, Readback mode,
                                Tick now) {
  if (!v_.contains(id) || mode <= Readback::Pending ||
      mode > Readback::Declined)
    return false;
  auto &accounts = v_.at(id).witnesses;
  if (n >= accounts.size())
    return false;
  auto &w = accounts[n];
  if (w.witnessId != person || w.readback != Readback::Pending ||
      w.recordedAt > now)
    return false;
  for (auto k = n + 1; k < accounts.size(); ++k)
    if (accounts[k].witnessId == person)
      return false;
  w.readback = mode;
  w.confirmedAt = now;
  return true;
}
bool Simulation::disputedTimeline(const EntityId &id) const {
  if (!v_.contains(id))
    return false;
  const auto &accounts = v_.at(id).witnesses;
  std::unordered_set<EntityId> people, sources;
  std::optional<Tick> seen;
  for (auto w = accounts.rbegin(); w != accounts.rend(); ++w) {
    if (!people.insert(w->witnessId).second || !w->observedAt ||
        !sources
             .insert(w->originalSource.empty() ? w->witnessId
                                               : w->originalSource)
             .second)
      continue;
    if (seen && seen != w->observedAt)
      return true;
    seen = w->observedAt;
  }
  return false;
}
bool Simulation::qualifiedFor(const Investigation &f, const EntityId &actor,
                              const EntityId &skill) const {
  if (!o_.contains(actor))
    return false;
  const auto &u = o_.at(actor);
  return u.agencyId == f.agencyId &&
         a_.at(u.agencyId).service == Service::Police && !u.restricted() &&
         u.state != UnitState::OffDuty && u.state != UnitState::OutOfService &&
         std::find(u.qualifications.begin(), u.qualifications.end(), skill) !=
             u.qualifications.end();
}
bool Simulation::offerLead(const EntityId &id, CaseLead l, Tick now) {
  if (!v_.contains(id) || !named(l.key) || !named(l.skill) ||
      l.deadline <= now || l.state != LeadState::Offered)
    return false;
  auto &f = v_.at(id);
  if (f.state == IncidentState::Resolved ||
      !qualifiedFor(f, l.investigator, l.skill) ||
      o_.at(l.investigator).state != UnitState::Available)
    return false;
  auto it = std::find_if(f.leads.begin(), f.leads.end(),
                         [&](const auto &entry) { return entry.key == l.key; });
  l.updated = now;
  if (it == f.leads.end())
    f.leads.push_back(l);
  else {
    if (it->state != LeadState::Queued || it->skill != l.skill ||
        it->updated > now)
      return false;
    *it = l;
  }
  emit({SimulationEventKind::LeadOffered, now, id, l.investigator, l.key});
  return true;
}
bool Simulation::advanceLead(const EntityId &id, const EntityId &key,
                             const EntityId &actor, LeadState state, Tick now) {
  if (!v_.contains(id) || v_.at(id).state == IncidentState::Resolved)
    return false;
  auto &f = v_.at(id);
  for (auto &l : f.leads)
    if (l.key == key) {
      if (!qualifiedFor(f, actor, l.skill) || actor != l.investigator ||
          now < l.updated || now >= l.deadline ||
          !((state == LeadState::Accepted && l.state == LeadState::Offered) ||
            (state == LeadState::Complete && l.state == LeadState::Accepted)))
        return false;
      l.state = state;
      l.updated = now;
      emit({state == LeadState::Accepted ? SimulationEventKind::LeadAccepted
                                         : SimulationEventKind::LeadClosed,
            now, id, actor, key});
      return true;
    }
  return false;
}
void Simulation::updateFollowUp(Tick now) {
  std::vector<EntityId> ids;
  for (const auto &[id, f] : v_)
    if (!f.callbacks.empty() || !f.leads.empty())
      ids.push_back(id);
  std::sort(ids.begin(), ids.end());
  for (const auto &id : ids) {
    auto &f = v_.at(id);
    for (std::size_t n = 0; n < f.callbacks.size(); ++n) {
      auto &c = f.callbacks[n];
      if (!pending(c) || now < c.updated)
        continue;
      if (now > c.latest || f.state == IncidentState::Resolved) {
        c.state = CallbackState::Expired;
        c.updated = now;
        emit({SimulationEventKind::CallbackWithdrawn,
              now,
              id,
              {},
              std::to_string(n)});
      } else if (now >= c.earliest && c.state == CallbackState::Pending) {
        c.state = CallbackState::Ready;
        c.updated = now;
        emit({SimulationEventKind::CallbackReady,
              now,
              id,
              {},
              std::to_string(n)});
      }
    }
    for (auto &l : f.leads)
      if ((l.state == LeadState::Offered || l.state == LeadState::Accepted) &&
          l.updated <= now &&
          (now >= l.deadline || !qualifiedFor(f, l.investigator, l.skill))) {
        l.state = LeadState::Queued;
        l.updated = now;
        l.investigator.clear();
        emit({SimulationEventKind::LeadRequeued, now, id, {}, l.key});
      }
  }
}
} // namespace civic_sentinel
