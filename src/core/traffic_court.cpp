#include "civic_sentinel/core/simulation.hpp"
#include <algorithm>

namespace civic_sentinel {
namespace {
bool textValid(const std::string &s) {
  return s.size() <= 128 && s.find_first_not_of(" \t") != s.npos &&
         s.find_first_of("\r\n{}<>") == s.npos && s.find('\0') == s.npos;
}
bool pending(const TrafficCase &c) {
  return !c.awaitingDelivery && c.court && c.state == TrafficCaseState::Recorded &&
         !c.court->decidedAt &&
         (c.court->terms.mandatory || c.outstanding() > 0);
}
bool present(const Hearing &h) {
  return h.driverAt && (!h.officerRequired || h.officerAt);
}
} // namespace
bool Simulation::reservesOfficer(const TrafficCase &c) {
  return pending(c) && !c.court->overdueAt && !c.court->hearings.empty() &&
         c.court->hearings.back().officerAt;
}
bool Simulation::attendingCourt(const EntityId &officer) const {
  for(const auto &[_,f]:v_)if(f.proceedings&&f.state!=IncidentState::Resolved)
    for(const auto &a:f.proceedings->appearances)
      if(a.role==AppearanceRole::Officer&&a.person==officer&&a.attended&&!a.released)return true;
  return std::any_of(trafficCases_.begin(), trafficCases_.end(), [&](const auto &entry) {
    const auto &c = entry.second;
    return c.officerId == officer && reservesOfficer(c);
  });
}
std::vector<EntityId> Simulation::courtCalendar(const EntityId &person) const {
  std::vector<EntityId> ids;
  for (const auto &[id, c] : trafficCases_) {
    if (!pending(c))
      continue;
    auto &hearings = c.court->hearings;
    if (c.driverId == person ||
        (!hearings.empty() && hearings.back().officerRequired &&
         c.officerId == person))
      ids.push_back(id);
  }
  std::sort(ids.begin(), ids.end(), [&](const auto &a, const auto &b) {
    auto x = trafficCases_.at(a).court->dueAt(),
         y = trafficCases_.at(b).court->dueAt();
    return x == y ? a < b : x < y;
  });
  return ids;
}

bool Simulation::correctVenue(const EntityId &id, std::size_t revision, EntityId venue, Tick now) {
  auto it = trafficCases_.find(id);
  if (it == trafficCases_.end() || !pending(it->second) || !textValid(venue)) return false;
  auto &c = it->second;
  auto &d = *c.court;
  if (d.hearings.empty() || d.corrections.size() != revision || d.terms.venue == venue ||
      now < d.updatedAt || now >= d.dueAt() || d.overdueAt) return false;
  d.corrections.push_back({d.terms.venue, now});
  d.terms.venue = venue;
  d.updatedAt = now;
  d.remindedAt = 0;
  for (auto person : {c.driverId,c.officerId})
    emit({SimulationEventKind::VenueCorrected, now, id, person, venue, revision+1});
  return true;
}

bool Simulation::contestTicket(const EntityId &id, const EntityId &driver,
                               Tick now, Tick date) {
  auto it = trafficCases_.find(id);
  if (it == trafficCases_.end() || it->second.driverId != driver ||
      !pending(it->second))
    return false;
  auto &docket = *it->second.court;
  if (!docket.hearings.empty() || now > docket.terms.dueAt ||
      now < docket.updatedAt || date <= now)
    return false;
  docket.hearings.push_back({now, date, false, 0, 0, "Contested"});
  docket.updatedAt = now;
  docket.remindedAt = 0;
  emit({SimulationEventKind::HearingScheduled, now, id, driver,
        docket.terms.venue});
  return true;
}

// Trusted court command. Retain prior dates and attendance on continuance.
bool Simulation::rescheduleHearing(const EntityId &id, Tick now, Tick date,
                                   std::string reason, bool summonOfficer) {
  auto it = trafficCases_.find(id);
  if (it == trafficCases_.end() || !pending(it->second) || !textValid(reason))
    return false;
  auto &c = it->second;
  auto &d = *c.court;
  if (now < d.updatedAt || date <= now || date == d.dueAt() ||
      (d.hearings.empty() && now <= d.dueAt()))
    return false;
  d.hearings.push_back({now, date, summonOfficer, 0, 0, std::move(reason)});
  d.updatedAt = now;
  d.remindedAt = d.overdueAt = 0;
  emit({SimulationEventKind::HearingScheduled, now, id, c.driverId,
        d.terms.venue});
  if (summonOfficer)
    emit({SimulationEventKind::OfficerSummoned, now, id, c.officerId,
          d.terms.venue});
  return true;
}

bool Simulation::checkInCourt(const EntityId &id, const EntityId &person,
                              Tick now) {
  auto it = trafficCases_.find(id);
  if (it == trafficCases_.end() || !pending(it->second))
    return false;
  auto &c = it->second;
  auto &d = *c.court;
  if (d.hearings.empty() || d.overdueAt || now < d.updatedAt ||
      now < d.dueAt() || now - d.dueAt() > d.terms.checkInWindow)
    return false;
  auto &h = d.hearings.back();
  if (person == c.driverId && !h.driverAt)
    h.driverAt = now;
  else if (person == c.officerId && h.officerRequired && !h.officerAt) {
    const auto &officer = o_.at(person);
    if (officer.state != UnitState::Available || officer.restricted() || attendingCourt(person) ||
        officer.response || !officer.distressId.empty() ||
        !officer.pursuitIncident.empty() || cameraNeeded(officer))
      return false;
    pauseBeat(o_.at(person));
    h.officerAt = now;
  } else
    return false;
  d.updatedAt = now;
  emit({SimulationEventKind::CourtCheckIn, now, id, person, d.terms.venue});
  return true;
}

bool Simulation::giveTestimony(const EntityId &id, const EntityId &person,
                               std::string account, Tick now) {
  auto it = trafficCases_.find(id);
  if (it == trafficCases_.end() || !pending(it->second) || !textValid(account))
    return false;
  auto &c = it->second;
  auto &d = *c.court;
  if (d.hearings.empty() || d.overdueAt || now < d.updatedAt)
    return false;
  auto &h = d.hearings.back();
  bool driver = person == c.driverId;
  if (driver ? !h.driverAt : (person != c.officerId || !h.officerAt))
    return false;
  auto &line = driver ? h.driverStatement : h.officerStatement;
  if (!line.empty())
    return false;
  line = std::move(account);
  d.updatedAt = now;
  v_.at(c.investigationId).evidence.push_back(person + " testified: " + line);
  emit({SimulationEventKind::TestimonyRecorded, now, id, person, line});
  return true;
}

bool Simulation::decideTicket(const EntityId &id, TrafficCaseState decision,
                              std::string ruling, Tick now) {
  auto it = trafficCases_.find(id);
  if (it == trafficCases_.end() || !pending(it->second) || !textValid(ruling) ||
      (decision != TrafficCaseState::Dismissed &&
       decision != TrafficCaseState::Upheld))
    return false;
  auto &c = it->second;
  auto &d = *c.court;
  if (d.hearings.empty() || d.overdueAt || now < d.updatedAt ||
      !present(d.hearings.back()))
    return false;
  d.ruling = std::move(ruling);
  d.decidedAt = d.updatedAt = now;
  d.dismissed = decision == TrafficCaseState::Dismissed;
  v_.at(c.investigationId).evidence.push_back(d.ruling);
  // Keep a sustained citation eligible for a later, independent IA review.
  if (d.dismissed) {
    c.state = decision;
    c.ruling = d.ruling;
    c.decidedAt = now;
    notifyTrafficDecision(c, now);
  }
  emit({SimulationEventKind::CourtRuling, now, id, c.driverId, d.ruling});
  return true;
}

void Simulation::processCourtDeadlines(Tick now, Tick window) {
  std::vector<EntityId> ids;
  for (const auto &[id, c] : trafficCases_)
    if (pending(c))
      ids.push_back(id);
  std::sort(ids.begin(), ids.end());
  std::vector<SimulationEvent> events;
  for (auto &id : ids) {
    auto &c = trafficCases_.at(id);
    auto &d = *c.court;
    if (now < d.updatedAt || d.overdueAt)
      continue;
    auto *h = d.hearings.empty() ? nullptr : &d.hearings.back();
    if (h && present(*h))
      continue;
    bool late = now > d.dueAt();
    if (late && h && now - d.dueAt() <= d.terms.checkInWindow)
      continue;
    if (!late && (d.remindedAt || d.dueAt() - now > window || !now))
      continue;
    (late ? d.overdueAt : d.remindedAt) = d.updatedAt = now;
    auto kind = !late ? SimulationEventKind::CourtReminder
                : h   ? SimulationEventKind::AppearanceMissed
                      : SimulationEventKind::TicketOverdue;
    if (!h || !h->driverAt)
      events.push_back({kind, now, id, c.driverId, d.terms.venue, d.corrections.size()});
    if (h && h->officerRequired && !h->officerAt)
      events.push_back({kind, now, id, c.officerId, d.terms.venue, d.corrections.size()});
  }
  for (auto &event : events)
    emit(event);
}

bool Simulation::validateCourt(const TrafficCase &c) const {
  if (!c.court)
    return true;
  const auto &d = *c.court;
  auto &t = d.terms;
  if (c.action != TrafficAction::Citation || !textValid(t.venue) ||
      !textValid(t.offenseCode) || t.dueAt <= c.issuedAt ||
      d.updatedAt < c.issuedAt || (!t.mandatory && !c.fine) ||
      (t.mandatory && d.hearings.empty()))
    return false;
  Tick last = c.issuedAt;
  for (const auto &correction : d.corrections) {
    if (d.hearings.empty() || !textValid(correction.previousVenue) ||
        correction.at < last || correction.at > d.updatedAt) return false;
    last = correction.at;
  }
  last = c.issuedAt;
  for (const auto &h : d.hearings) {
    if (h.scheduledAt < last || h.date <= h.scheduledAt ||
        !textValid(h.reason) ||
        (h.officerAt && (!h.officerRequired || h.officerAt < h.date)) ||
        (h.driverAt && h.driverAt < h.date) ||
        (h.driverAt && h.driverAt - h.date > t.checkInWindow) ||
        (h.officerAt && h.officerAt - h.date > t.checkInWindow) ||
        (!h.driverStatement.empty() &&
         (!h.driverAt || !textValid(h.driverStatement))) ||
        (!h.officerStatement.empty() &&
         (!h.officerAt || !textValid(h.officerStatement))))
      return false;
    last = std::max({h.scheduledAt, h.driverAt, h.officerAt});
  }
  if (t.mandatory && (d.hearings.front().scheduledAt != c.issuedAt ||
                      d.hearings.front().date != t.dueAt))
    return false;
  if (last > d.updatedAt ||
      (d.remindedAt &&
       (d.remindedAt > d.updatedAt || d.remindedAt > d.dueAt() ||
        d.remindedAt < (d.hearings.empty() ? c.issuedAt
                                           : d.hearings.back().scheduledAt))) ||
      (d.overdueAt &&
       (d.overdueAt <= d.dueAt() || d.overdueAt > d.updatedAt ||
        (!d.hearings.empty() && (present(d.hearings.back()) ||
                                 d.overdueAt - d.dueAt() <= t.checkInWindow)))))
    return false;
  if (d.decidedAt) {
    if (d.hearings.empty() || !present(d.hearings.back()) ||
        d.decidedAt < last || d.decidedAt > d.updatedAt ||
        !textValid(d.ruling) || d.overdueAt)
      return false;
  } else if (!d.ruling.empty() || d.dismissed)
    return false;
  for (auto &p : c.payments) {
    if (c.state == TrafficCaseState::Upheld && p.at >= c.decidedAt)
      continue;
    if (p.at > d.updatedAt ||
        (!d.hearings.empty() && p.at > d.hearings.front().scheduledAt &&
         (d.dismissed || !d.decidedAt || p.at < d.decidedAt)))
      return false;
  }
  if (d.dismissed)
    return c.state == TrafficCaseState::Dismissed && c.ruling == d.ruling &&
           c.decidedAt == d.decidedAt && c.patternId.empty() &&
           c.investigatorId.empty() && !c.reopenedAt &&
           c.reviewReason.empty() && c.reviewerId.empty();
  return c.state == TrafficCaseState::Recorded || c.reopenedAt >= d.updatedAt;
}
} // namespace civic_sentinel
