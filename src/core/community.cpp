#include "civic_sentinel/core/simulation.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool text(const EntityId &s) {
  return s.size() <= 1024 && s.find_first_not_of(" \t\r\n") != s.npos &&
         s.find('\0') == s.npos;
}
bool usable(const MissingReport &r, Tick reportedAt) {
  return text(r.reporter) && text(r.person) && r.reporter != r.person &&
         text(r.description) && r.lastSeen <= reportedAt;
}
} // namespace

bool Simulation::onScene(const EntityId &id, const EntityId &actor,
                         Tick now) const {
  auto it = o_.find(actor);
  if (it == o_.end())
    return false;
  const auto &u = it->second;
  return u.response && u.response->incidentId == id &&
         u.response->phase == ResponsePhase::OnScene &&
         !u.response->check.overdue && u.response->updatedAt <= now &&
         u.response->check.since <= now && !u.restricted() &&
         u.distressId.empty() && u.pursuitIncident.empty() &&
         a_.at(u.agencyId).service == Service::Police;
}

bool Simulation::communityReady(const Incident &c, Tick now) const {
  if (c.mediation && (now < c.mediation->updatedAt ||
                      c.mediation->result < MediationResult::Agreed))
    return false;
  if (c.kind == IncidentKind::WelfareCheck)
    return !c.welfare.empty() && c.welfare.back().at <= now &&
           c.welfare.back().result != WelfareResult::NoAnswer;
  return !c.search || (c.search->closed && now >= c.search->updatedAt);
}

bool Simulation::validateCommunity(const Incident &c, Tick now) const {
  if (c.state == IncidentState::Resolved && !communityReady(c, c.resolvedAt))
    return false;
  if (c.mediation) {
    const auto &m = *c.mediation;
    if (c.kind != IncidentKind::Disturbance || !text(m.first) ||
        !text(m.second) || m.first == m.second || !text(m.firstAccount) ||
        m.updatedAt < c.reportedAt || m.updatedAt > now ||
        m.result < MediationResult::Gathering ||
        m.result > MediationResult::Withdrawn ||
        ((m.result == MediationResult::Agreed) !=
         (m.firstAgreed && m.secondAgreed)) ||
        (m.result == MediationResult::Gathering &&
         (!m.proposal.empty() || m.firstAgreed || m.secondAgreed)) ||
        ((m.result == MediationResult::Offered ||
          m.result == MediationResult::Agreed) &&
         (!text(m.proposal) || !text(m.secondAccount))))
      return false;
  }
  Tick last = c.reportedAt;
  for (const auto &a : c.welfare) {
    if (c.kind != IncidentKind::WelfareCheck || !o_.contains(a.officer) ||
        !text(a.person) || a.person != c.welfare.front().person ||
        a.at < last || a.at > now || a.result < WelfareResult::NoAnswer ||
        a.result > WelfareResult::NeedsMedical ||
        (a.result == WelfareResult::NeedsMedical && c.careRequestedBy.empty()))
      return false;
    last = a.at;
  }
  if (!c.search)
    return c.kind != IncidentKind::MissingPerson;
  const auto &s = *c.search;
  if (c.kind != IncidentKind::MissingPerson ||
      !usable(s.report, c.reportedAt) || !v_.contains(s.report.investigation) ||
      s.updatedAt < c.reportedAt || s.updatedAt > now ||
      (!s.located.empty() && s.located != s.report.person) ||
      (!s.closed && !s.recipient.empty()) ||
      (!s.located.empty() && s.areas.empty()) ||
      (s.closed && (s.located.empty() ||
                    (s.report.child &&
                     (!text(s.recipient) || s.recipient == s.report.person)))))
    return false;
  std::unordered_set<EntityId> areas;
  for (const auto &a : s.areas)
    if (!text(a.area) || !areas.insert(a.area).second ||
        !o_.contains(a.officer) || a.assignedAt < c.reportedAt ||
        a.assignedAt > s.updatedAt)
      return false;
  return true;
}

bool Simulation::hearNeighbor(const EntityId &id, const EntityId &actor,
                              const EntityId &speaker, const EntityId &other,
                              std::string account, Tick now) {
  if (!onScene(id, actor, now) || !text(speaker) || !text(other) ||
      speaker == other || !text(account))
    return false;
  auto &call = i_.at(id);
  if (call.kind != IncidentKind::Disturbance)
    return false;
  if (!call.mediation)
    call.mediation = Mediation{speaker, other, std::move(account)};
  else {
    auto &m = *call.mediation;
    if (m.result != MediationResult::Gathering || m.second != speaker ||
        m.first != other || !m.secondAccount.empty() || m.updatedAt > now)
      return false;
    m.secondAccount = std::move(account);
  }
  call.mediation->updatedAt = now;
  emit({SimulationEventKind::MediationUpdated, now, id, speaker,
        "private account recorded"});
  return true;
}

bool Simulation::offerMediation(const EntityId &id, const EntityId &actor,
                                std::string proposal, Tick now) {
  if (!onScene(id, actor, now) || !i_.at(id).mediation || !text(proposal))
    return false;
  auto &m = *i_.at(id).mediation;
  if (m.result != MediationResult::Gathering || m.secondAccount.empty() ||
      now < m.updatedAt)
    return false;
  m.proposal = std::move(proposal);
  m.updatedAt = now;
  m.result = MediationResult::Offered;
  emit({SimulationEventKind::MediationUpdated, now, id, actor,
        "agreement proposed"});
  return true;
}

bool Simulation::answerMediation(const EntityId &id, const EntityId &party,
                                 bool accepts, Tick now) {
  if (!i_.contains(id) || !i_.at(id).mediation ||
      !onScene(id, sceneLead(id), now))
    return false;
  auto &m = *i_.at(id).mediation;
  if (now < m.updatedAt || (party != m.first && party != m.second) ||
      m.result >= MediationResult::Agreed)
    return false;
  bool &answer = party == m.first ? m.firstAgreed : m.secondAgreed;
  if (accepts && (m.result != MediationResult::Offered || answer))
    return false;
  answer = accepts;
  m.updatedAt = now;
  if (!accepts)
    m.result = MediationResult::Withdrawn;
  else if (m.firstAgreed && m.secondAgreed)
    m.result = MediationResult::Agreed;
  emit({SimulationEventKind::MediationUpdated, now, id, party,
        accepts ? "accepted" : "withdrawn"});
  return true;
}

bool Simulation::checkWelfare(const EntityId &id, const EntityId &actor,
                              const EntityId &person, WelfareResult result,
                              Tick now) {
  if (!onScene(id, actor, now) || !text(person) ||
      result < WelfareResult::NoAnswer || result > WelfareResult::NeedsMedical)
    return false;
  auto &c = i_.at(id);
  if (c.kind != IncidentKind::WelfareCheck ||
      (!c.welfare.empty() &&
       (person != c.welfare.front().person || now <= c.welfare.back().at ||
        c.welfare.back().result != WelfareResult::NoAnswer)))
    return false;
  if (result == WelfareResult::NeedsMedical && c.careRequestedBy.empty() &&
      !requestCare(id, actor, now))
    return false;
  c.welfare.push_back({actor, person, result, now});
  if (result != WelfareResult::NoAnswer)
    recordEncounter({actor, person, now, "Welfare contact"});
  emit({SimulationEventKind::WelfareUpdated, now, id, actor,
        result == WelfareResult::NoAnswer ? "unresolved" : "contact verified"});
  return true;
}

bool Simulation::reportMissing(const EntityId &id, MissingReport report,
                               Position p, Tick now) {
  if (!text(id) || i_.contains(id) || !usable(report, now) ||
      !v_.contains(report.investigation) ||
      v_.at(report.investigation).state == IncidentState::Resolved ||
      !std::isfinite(p.x) || !std::isfinite(p.y))
    return false;
  for (const auto &[_, other] : i_)
    if (other.search && !other.search->closed &&
        (other.search->report.person == report.person ||
         other.search->report.investigation == report.investigation))
      return false;
  Incident c{id, IncidentKind::MissingPerson, p, report.child ? 4u : 2u, now};
  c.coverRequested = report.child;
  c.search.emplace().report = report;
  c.search->updatedAt = now;
  i_.emplace(id, std::move(c));
  emit({SimulationEventKind::IncidentReported, now, id, {}, "missing person"});
  emit({SimulationEventKind::SearchOpened, now, id, report.investigation,
        "assigned responders only"});
  return true;
}

std::optional<MissingReport>
Simulation::searchBrief(const EntityId &id, const EntityId &actor) const {
  auto it = i_.find(id);
  if (it == i_.end() || !it->second.search || it->second.search->closed ||
      !o_.contains(actor))
    return std::nullopt;
  const auto &u = o_.at(actor);
  if (!u.response || u.response->incidentId != id || u.restricted() ||
      a_.at(u.agencyId).service != Service::Police)
    return std::nullopt;
  return it->second.search->report;
}

bool Simulation::assignSearchArea(const EntityId &id, const EntityId &lead,
                                  const EntityId &actor, EntityId area,
                                  Tick now) {
  if (!onScene(id, lead, now) || sceneLead(id) != lead ||
      !onScene(id, actor, now) || !text(area) || !i_.at(id).search)
    return false;
  auto &s = *i_.at(id).search;
  if (s.closed || !s.located.empty() || s.updatedAt > now ||
      (s.report.child && lead == actor))
    return false;
  for (const auto &a : s.areas)
    if (a.area == area)
      return false;
  s.areas.push_back({area, actor, now});
  s.updatedAt = now;
  emit({SimulationEventKind::SearchAreaAssigned, now, id, actor, area});
  return true;
}

bool Simulation::locatePerson(const EntityId &id, const EntityId &actor,
                              EntityId person, bool verified, Tick now) {
  if (!verified || !onScene(id, actor, now) || !i_.at(id).search)
    return false;
  auto &s = *i_.at(id).search;
  if (s.updatedAt > now || person != s.report.person || !s.located.empty() ||
      std::none_of(s.areas.begin(), s.areas.end(),
                   [&](const auto &a) { return a.officer == actor; }))
    return false;
  s.located = person;
  s.updatedAt = now;
  recordEncounter({actor, person, now, "Identity verified during search"});
  emit({SimulationEventKind::PersonLocated, now, id, actor,
        "identity verified"});
  return true;
}

bool Simulation::closeSearch(const EntityId &id, const EntityId &actor,
                             EntityId recipient, bool authorized, Tick now) {
  if (!authorized || !onScene(id, actor, now) || !i_.at(id).search)
    return false;
  auto &s = *i_.at(id).search;
  if (s.updatedAt > now || s.located.empty() || s.closed ||
      (s.report.child && (!text(recipient) || recipient == s.report.person)))
    return false;
  s.recipient = std::move(recipient);
  s.closed = true;
  s.updatedAt = now;
  emit({SimulationEventKind::SearchClosed, now, id, {}, "alert withdrawn"});
  return true;
}
} // namespace civic_sentinel
