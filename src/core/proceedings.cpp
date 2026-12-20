#include "civic_sentinel/core/simulation.hpp"
#include <set>
namespace civic_sentinel {
namespace {
bool label(const EntityId &s) {
  return s.size() <= 1024 && s.find_first_not_of(" \t\r\n") != s.npos &&
         s.find('\0') == s.npos;
}
CaseProceedings &docket(Investigation &f) {
  if (!f.proceedings)
    f.proceedings.emplace();
  return *f.proceedings;
}
Appearance *notice(Investigation &f, const EntityId &key,
                   const EntityId &person) {
  if (f.proceedings)
    for (auto &a : f.proceedings->appearances)
      if (a.key == key && a.person == person)
        return &a;
  return nullptr;
}
} // namespace
bool Simulation::generalFile(const EntityId &id) const {
  if (!v_.contains(id))
    return false;
  for (const auto &r : referrals_)
    if (r.caseId == id)
      return false;
  for (const auto &[_, t] : trafficCases_)
    if (t.investigationId == id)
      return false;
  for (const auto &a : cameras_.watches)
    if (a.investigationId == id)
      return false;
  for (const auto &[_, c] : i_)
    if ((c.follow && c.follow->investigation == id) ||
        (c.search && c.search->report.investigation == id))
      return false;
  return true;
}
bool Simulation::canvass(const EntityId &id, EntityId address, unsigned round,
                         EntityId visit, EntityId witness, Position p,
                         Tick due) {
  if (!generalFile(id) || !label(address) || !round)
    return false;
  auto &f = v_.at(id);
  unsigned latest = 0;
  if (f.proceedings)
    for (const auto &prior : f.proceedings->visits)
      if (prior.address == address) {
        const auto &last = *i_.at(prior.visit).visit;
        if (prior.round >= round || last.outcome == VisitOutcome::Pending ||
            last.contactedAt > due)
          return false;
        latest = std::max(latest, prior.round);
      }
  if (round != latest + 1 ||
      !scheduleWitnessVisit(visit, id, witness, VisitPlace::Home, p, due))
    return false;
  docket(f).visits.push_back({address, visit, round});
  return true;
}
bool Simulation::referCase(const EntityId &id, const EntityId &actor,
                           CaseManifest m, Tick deadline) {
  if (!generalFile(id) || !label(m.question) || actor == m.recipient ||
      !eligibleHolder(v_.at(id), actor))
    return false;
  auto &f = v_.at(id);
  std::set<EntityId> unique;
  for (const auto &key : m.exhibitIds)
    if (!unique.insert(key).second ||
        std::none_of(f.exhibits.begin(), f.exhibits.end(),
                     [&](const auto &item) {
                       return item.id == key && item.collectedAt <= m.at &&
                              item.returnedTo.empty();
                     }))
      return false;
  if (!offerLead(id, {m.lead, "investigation", m.recipient, deadline}, m.at))
    return false;
  docket(f).manifests.push_back(m);
  emit({SimulationEventKind::ManifestOffered, m.at, id, m.recipient, m.lead});
  return true;
}
bool Simulation::returnExhibit(const EntityId &id, const EntityId &key,
                               const EntityId &holder, EntityId claimant,
                               EntityId receipt, bool authorized, Tick now) {
  if (!authorized || !generalFile(id) || !label(claimant) || !label(receipt) ||
      !o_.contains(holder) || o_.at(holder).restricted())
    return false;
  auto &f = v_.at(id);
  for (auto &item : f.exhibits)
    if (item.id == key) {
      if (!item.returnedTo.empty() || item.holder() != holder ||
          item.collectedAt > now ||
          (!item.transfers.empty() &&
           (!item.transfers.back().acceptedAt ||
            *item.transfers.back().acceptedAt > now)))
        return false;
      for (const auto &[_, c] : i_)
        if (c.work)
          for (const auto &p : c.work->claims)
            if (p.investigation == id && p.item == key &&
                p.claimant != claimant)
              return false;
      for (const auto &other : f.exhibits)
        if (other.receipt == receipt)
          return false;
      item.returnedTo = claimant;
      item.receipt = receipt;
      item.returnedAt = now;
      emit({SimulationEventKind::ExhibitReturned, now, id, holder, key});
      return true;
    }
  return false;
}
bool Simulation::addCount(const EntityId &id, EntityId key, EntityId person,
                          Tick now) {
  if (!generalFile(id) || !label(key) || !label(person) ||
      v_.at(id).state == IncidentState::Resolved)
    return false;
  auto &d = docket(v_.at(id));
  for (const auto &c : d.counts)
    if (c.key == key)
      return false;
  d.counts.push_back({key, person, CountDecision::Pending, now});
  return true;
}
bool Simulation::decideCount(const EntityId &id, const EntityId &key,
                             CountDecision decision, bool authorized,
                             Tick now) {
  if (!authorized || !generalFile(id) || !v_.at(id).proceedings ||
      (decision != CountDecision::Dismissed &&
       decision != CountDecision::Sustained))
    return false;
  auto &f = v_.at(id);
  auto &d = *f.proceedings;
  for (auto &c : d.counts)
    if (c.key == key) {
      if (c.at > now || c.decision != CountDecision::Pending)
        return false;
      const bool final =
          std::none_of(d.counts.begin(), d.counts.end(), [&](const auto &x) {
            return x.key != key && x.decision == CountDecision::Pending;
          });
      if (final) {
        for (const auto &[_, call] : i_)
          if (call.visit && call.visit->investigation == id &&
              call.visit->outcome == VisitOutcome::Pending)
            return false;
        for (const auto &l : f.leads)
          if (l.state != LeadState::Complete)
            return false;
        for (auto &entry : d.counts)
          if (entry.at > now)
            return false;
        f.state = IncidentState::Resolved;
      }
      c.decision = decision;
      c.at = now;
      emit({SimulationEventKind::CountDecided, now, id, c.subject, key});
      return true;
    }
  return false;
}
bool Simulation::reopenCase(const EntityId &closed, EntityId review,
                            EntityId evidence, bool authorized, Tick now) {
  if (!authorized || !generalFile(closed) || !label(review) || !label(evidence))
    return false;
  const auto &f = v_.at(closed);
  if (f.state != IncidentState::Resolved ||
      std::find(f.evidence.begin(), f.evidence.end(), evidence) !=
          f.evidence.end())
    return false;
  if (f.proceedings) {
    for (const auto &r : f.proceedings->reviews)
      if (r.evidence == evidence)
        return false;
    for (const auto &c : f.proceedings->counts)
      if (c.at > now)
        return false;
  }
  Investigation child;
  child.id = review;
  child.agencyId = f.agencyId;
  child.offense = f.offense;
  child.evidence.push_back(evidence);
  if (!openInvestigation(std::move(child)))
    return false;
  docket(v_.at(closed)).reviews.push_back({review, evidence});
  emit(
      {SimulationEventKind::CaseReopened, now, closed, review, "new evidence"});
  return true;
}
bool Simulation::issueAppearance(const EntityId &id, Appearance a) {
  if (!generalFile(id) || !label(a.key) || !label(a.person) || a.served ||
      a.attended || a.released || a.missed || !a.recall.empty() ||
      !a.reviewedRecording.empty() || a.due <= a.issued ||
      a.role < AppearanceRole::Witness || a.role > AppearanceRole::Subject ||
      (a.role == AppearanceRole::Officer && !o_.contains(a.person)) ||
      v_.at(id).state == IncidentState::Resolved)
    return false;
  auto &d = docket(v_.at(id));
  for (const auto &p : d.appearances)
    if (p.key == a.key)
      return false;
  d.appearances.push_back(a);
  return true;
}
bool Simulation::serveAppearance(const EntityId &id, const EntityId &key,
                                 const EntityId &person, Tick now) {
  if (!generalFile(id) || v_.at(id).state == IncidentState::Resolved)
    return false;
  auto *a = notice(v_.at(id), key, person);
  if (!a || a->served || now < a->issued || now >= a->due)
    return false;
  a->served = now;
  emit({SimulationEventKind::AppearanceServed, now, id, person, key});
  return true;
}
bool Simulation::attendAppearance(const EntityId &id, const EntityId &key,
                                  const EntityId &person, Tick now) {
  if (!generalFile(id) || v_.at(id).state == IncidentState::Resolved)
    return false;
  auto *a = notice(v_.at(id), key, person);
  if (!a || !a->served || a->attended || now != a->due || a->missed)
    return false;
  if (a->role == AppearanceRole::Officer &&
      (!eligibleHolder(v_.at(id), person) ||
       o_.at(person).state != UnitState::Available || attendingCourt(person)))
    return false;
  a->attended = now;
  return true;
}
bool Simulation::prepareTestimony(const EntityId &id, const EntityId &key,
                                  const EntityId &actor, EntityId recall,
                                  EntityId clip, bool playback, Tick now) {
  if (!generalFile(id) || !eligibleHolder(v_.at(id), actor) || !label(recall) ||
      clip.empty() == playback)
    return false;
  auto *a = notice(v_.at(id), key, actor);
  if (!a || a->role != AppearanceRole::Officer || !a->served ||
      *a->served > now || now > a->due || !a->recall.empty())
    return false;
  if (playback &&
      std::none_of(recordings_.begin(), recordings_.end(), [&](const auto &r) {
        return r.officerId == actor && r.recordingId == clip && r.end <= now;
      }))
    return false;
  a->recall = recall;
  a->reviewedRecording = clip;
  return true;
}
void Simulation::updateAppearances(Tick now) {
  std::set<EntityId> ids;
  for (const auto &[id, f] : v_)
    if (f.proceedings)
      ids.insert(id);
  for (const auto &id : ids) {
    auto &f = v_.at(id);
    if (f.proceedings && f.state != IncidentState::Resolved)
      for (auto &a : f.proceedings->appearances)
        if (a.attended && a.due < now)
          a.released = true;
        else if (a.served && !a.missed && !a.attended && a.due < now) {
          a.missed = true;
          emit({SimulationEventKind::AppearanceMissed, now, id, a.person,
                a.key});
        }
  }
}

bool Simulation::validateProceedings(Tick now) const {
  for (const auto &[id, f] : v_) {
    for (const auto &item : f.exhibits)
      if (item.returnedTo.empty()
              ? (!item.receipt.empty() || item.returnedAt)
              : (!label(item.receipt) || item.returnedAt > now ||
                 item.returnedAt < item.collectedAt))
        return false;
    if (!f.proceedings)
      continue;
    std::set<std::pair<EntityId, unsigned>> rounds;
    const auto &d = *f.proceedings;
    for (const auto &entry : d.visits)
      if (!i_.contains(entry.visit) || !i_.at(entry.visit).visit ||
          i_.at(entry.visit).visit->investigation != id || !entry.round ||
          !rounds.emplace(entry.address, entry.round).second)
        return false;
    std::set<EntityId> keys;
    for (const auto &c : d.counts)
      if (!keys.insert(c.key).second || !label(c.subject) || c.at > now ||
          c.decision < CountDecision::Pending ||
          c.decision > CountDecision::Sustained ||
          (c.decision == CountDecision::Pending &&
           f.state == IncidentState::Resolved))
        return false;
    keys.clear();
    for (const auto &a : d.appearances)
      if (!keys.insert(a.key).second || !label(a.person) || a.issued > now ||
          a.issued >= a.due || a.role < AppearanceRole::Witness ||
          a.role > AppearanceRole::Subject ||
          (a.role == AppearanceRole::Officer && !o_.contains(a.person)) ||
          (a.served &&
           (*a.served < a.issued || *a.served >= a.due || *a.served > now)) ||
          (a.released && (!a.attended || a.due >= now)) ||
          (a.attended && (!a.served || *a.attended != a.due || a.due > now)) ||
          (a.missed && (!a.served || a.attended || a.due >= now)))
        return false;
    keys.clear();
    for (const auto &b : d.reviews)
      if (!keys.insert(b.evidence).second || !v_.contains(b.review) ||
          b.review == id || v_.at(b.review).agencyId != f.agencyId)
        return false;
    for (const auto &m : d.manifests)
      if (!o_.contains(m.recipient) || m.at > now || !label(m.question))
        return false;
  }
  return true;
}
} // namespace civic_sentinel
