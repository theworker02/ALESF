#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool documented(const std::string &s) {
  return s.size() <= 4096 &&
         s.find_first_not_of(" \t\r\n") != std::string::npos;
}
bool available(const Officer &u) {
  return u.state == UnitState::Available && !u.restricted() && !u.response &&
         u.distressId.empty() && u.pursuitIncident.empty() &&
         u.activity != DutyActivity::NeglectingDuty;
}
const HistoricalReview *linkedReview(const StopPatternReview &p,
                                     const std::vector<ArchivedStop> &history,
                                     const TrafficCase &c) {
  if (p.officerId != c.officerId)
    return nullptr;
  for (const auto &item : p.stops) {
    const auto &ids = history[item.archiveIndex].trafficCaseIds;
    if (std::find(ids.begin(), ids.end(), c.id) != ids.end())
      return &item;
  }
  return nullptr;
}
bool independent(const TrafficCase &c, const Officer &reviewer,
                 const Officer &subject) {
  return reviewer.trafficReviewAuthority &&
         reviewer.agencyId == subject.agencyId && reviewer.id != c.driverId &&
         reviewer.id != c.officerId && reviewer.id != c.investigatorId;
}
bool linkedCustody(const TrafficCase &c, const CustodyRecord &record) {
  return record.civilianId == c.driverId && record.officerId == c.officerId &&
         record.incidentId == c.custodyIncident &&
         record.trafficArrestId == c.id && record.warrantId.empty() &&
         record.reviewCaseId.empty() &&
         record.state >= CustodyState::Detained &&
         record.state <= CustodyState::Released;
}
} // namespace
const StopPatternReview *Simulation::completedPattern(const EntityId &id,
                                                      Tick now) const {
  for (const auto &p : patterns_)
    if (p.caseId == id && p.completedAt && *p.completedAt <= now &&
        p.summary().repeated())
      return &p;
  return nullptr;
}
bool Simulation::suspendForPattern(const EntityId &id, const EntityId &actor,
                                   std::string reason, Tick now) {
  if (!documented(reason) || !completedPattern(id, now) ||
      !o_.contains(actor) || !o_.at(actor).internalAffairs ||
      !available(o_.at(actor)) || cameraNeeded(o_.at(actor)))
    return false;
  return applyDiscipline(id, actor, true, now, std::move(reason)) ==
         DisciplineAction::Suspension;
}

bool Simulation::recordTrafficAction(const EntityId &id, const EntityId &driver,
                                     const EntityId &actor,
                                     TrafficAction action, std::string grounds,
                                     Tick now, Credits fine, std::optional<TicketTerms> terms) {
  auto it = t_.find(driver);
  if (!documented(id) || !documented(grounds) || trafficCases_.contains(id) ||
      it == t_.end() || it->second.ended || it->second.updatedAt > now ||
      it->second.officerId != actor ||
      (action != TrafficAction::Citation && action != TrafficAction::Arrest))
    return false;
  auto &s = it->second;
  const auto &unit = o_.at(actor);
  if (unit.restricted() || !unit.distressId.empty() ||
      !unit.pursuitIncident.empty())
    return false;
  TrafficCase c;
  c.id = id;
  c.investigationId = "traffic/" + id;
  c.driverId = driver;
  c.officerId = actor;
  c.action = action;
  c.awaitingDelivery = action == TrafficAction::Citation &&
                       a_.at(unit.agencyId).policy.confirmTicketDelivery;
  c.grounds = std::move(grounds);
  c.issuedAt = now;
  c.fine = fine;
  if (terms) {
    auto& docket=c.court.emplace();
    docket.terms=*terms;
    docket.updatedAt=now;
    if(terms->mandatory)
      docket.hearings.push_back({now,terms->dueAt,false,0,0,"Appearance required"});
    if(!validateCourt(c))return false;
  }
  if (action == TrafficAction::Arrest) {
    auto held = c_.find(driver);
    if (held == c_.end())
      return false;
    const auto &record = held->second;
    const auto &incident = i_.at(record.incidentId);
    if (record.officerId != actor || record.state != CustodyState::Detained ||
        !record.trafficArrestId.empty() || !record.warrantId.empty() ||
        !record.reviewCaseId.empty() || record.updatedAt < s.startedAt ||
        record.updatedAt > now ||
        incident.kind != IncidentKind::TrafficViolation ||
        !incident.warrantId.empty() || incident.reportedAt > now ||
        incident.state == IncidentState::Resolved ||
        (unit.response && unit.response->incidentId != record.incidentId))
      return false;
    c.custodyIncident = record.incidentId;
  }
  if (!openInvestigation({c.investigationId, unit.agencyId, c.grounds,
                          IncidentState::Resolved}))
    return false;
  if (action == TrafficAction::Arrest)
    c_.at(driver).trafficArrestId = id;
  s.updatedAt = now;
  s.trafficCaseIds.push_back(id);
  trafficCases_.emplace(id, std::move(c));
  emit({action == TrafficAction::Citation
            ? SimulationEventKind::CitationIssued
            : SimulationEventKind::TrafficArrestRecorded,
        now, id, driver, actor});
  if (trafficCases_.at(id).awaitingDelivery)
    emit({SimulationEventKind::TicketAwaitingDelivery,now,id,driver,actor});
  else if(terms&&terms->mandatory)
    emit({SimulationEventKind::CourtSummonsServed,now,id,driver,terms->venue});
  return true;
}

bool Simulation::reopenTrafficCase(const EntityId &pattern,
                                   const EntityId &actor, const EntityId &id,
                                   std::string reason, Tick now) {
  const auto *p = completedPattern(pattern, now);
  if (!p || p->investigatorId != actor || !documented(reason) ||
      !trafficCases_.contains(id) || !available(o_.at(actor)) ||
      cameraNeeded(o_.at(actor)))
    return false;
  auto &c = trafficCases_.at(id);
  if (c.state != TrafficCaseState::Recorded || c.driverId == actor ||
      (c.court&&c.court->updatedAt>now) ||
      (!c.payments.empty() && c.payments.back().at > now))
    return false;
  const auto *item = linkedReview(*p, history_, c);
  if (!item)
    return false;
  c.state = TrafficCaseState::Reopened;
  c.patternId = pattern;
  c.investigatorId = actor;
  c.reopenedAt = now;
  c.reviewReason = std::move(reason);
  auto &file = v_.at(c.investigationId);
  file.state = IncidentState::Active;
  file.evidence.push_back(item->id + " " + c.reviewReason);
  emit({SimulationEventKind::TrafficCaseReopened, now, id, actor, pattern});
  return true;
}

bool Simulation::resolveTrafficCase(const EntityId &id, const EntityId &actor,
                                    TrafficCaseState decision,
                                    std::string ruling, Tick now) {
  if (!trafficCases_.contains(id) || !o_.contains(actor) ||
      !documented(ruling) ||
      (decision != TrafficCaseState::Upheld &&
       decision != TrafficCaseState::Dismissed))
    return false;
  auto &c = trafficCases_.at(id);
  const auto &reviewer = o_.at(actor);
  if (c.state != TrafficCaseState::Reopened || now < c.reopenedAt ||
      !independent(c, reviewer, o_.at(c.officerId)) || !available(reviewer) ||
      cameraNeeded(reviewer))
    return false;
  const bool dismiss = decision == TrafficCaseState::Dismissed;
  if (dismiss) {
    const auto *p = completedPattern(c.patternId, now);
    const auto *item = p ? linkedReview(*p, history_, c) : nullptr;
    // A pattern justifies scrutiny. Relief requires evidence from this stop.
    if (!item || item->clip.finding != VideoFinding::Supports)
      return false;
  }
  bool release = false;
  if (dismiss && c.action == TrafficAction::Arrest && !c.archivedCustody) {
    auto held = c_.find(c.driverId);
    if (held == c_.end() || !linkedCustody(c, held->second) ||
        held->second.updatedAt > now)
      return false;
    auto &record = held->second;
    if (record.state != CustodyState::Released) {
      record.state = CustodyState::Released;
      record.updatedAt = now;
      reconcileRelease(record,now);
      release = true;
    }
  }
  c.state = decision;
  c.reviewerId = actor;
  c.decidedAt = now;
  c.ruling = std::move(ruling);
  auto &file = v_.at(c.investigationId);
  file.state = IncidentState::Resolved;
  file.evidence.push_back(c.ruling);
  if (release) {
    releaseCamera(o_.at(c.officerId), now);
    emit({SimulationEventKind::CustodyChanged, now, c.driverId, c.officerId,
          "Traffic arrest invalidated"});
  }
  notifyTrafficDecision(c,now);
  return true;
}
void Simulation::notifyTrafficDecision(const TrafficCase& c, Tick now){
  const auto id=c.id;
  const bool dismiss=c.state==TrafficCaseState::Dismissed;
  const auto event = !dismiss ? SimulationEventKind::TrafficCaseUpheld
                     : c.action == TrafficAction::Citation
                         ? SimulationEventKind::CitationDismissed
                         : SimulationEventKind::ArrestInvalidated;
  emit({event, now, id, c.driverId, c.ruling});
  if (dismiss) {
    if (const auto amount = c.refunded())
      emit({SimulationEventKind::FineRefunded, now, id, c.driverId, std::to_string(amount)});
    emit({SimulationEventKind::RecordCleared, now, id, c.driverId, {}});
    emit({SimulationEventKind::DismissalNotified, now, id, c.driverId, c.ruling});
  }
}

bool Simulation::validateRemedies() const {
  std::unordered_set<EntityId> linked;
  auto check = [&](const auto &ids, const auto &driver, Tick start, Tick end) {
    for (const auto &id : ids) {
      auto it = trafficCases_.find(id);
      if (it == trafficCases_.end() || !linked.insert(id).second ||
          it->second.driverId != driver || it->second.issuedAt < start ||
          it->second.issuedAt > end)
        return false;
    }
    return true;
  };
  for (const auto &s : history_)
    if (!check(s.trafficCaseIds, s.driverId, s.startedAt, s.endedAt))
      return false;
  for (const auto &[_, s] : t_)
    if (!s.ended &&
        !check(s.trafficCaseIds, s.civilianId, s.startedAt, s.updatedAt))
      return false;
  if (linked.size() != trafficCases_.size())
    return false;
  for (const auto &[_, record] : c_)
    if (!record.trafficArrestId.empty()) {
      auto it = trafficCases_.find(record.trafficArrestId);
      if (it == trafficCases_.end() || it->second.archivedCustody ||
          it->second.action != TrafficAction::Arrest ||
          !linkedCustody(it->second, record))
        return false;
    }
  for (const auto &[id, c] : trafficCases_) {
    if(!validateCourt(c))return false;
    if (!documented(id) || c.id != id || !documented(c.grounds) ||
        !o_.contains(c.officerId) || c.investigationId != "traffic/" + id ||
        !v_.contains(c.investigationId) ||
        c.state < TrafficCaseState::Recorded ||
        c.state > TrafficCaseState::Dismissed)
      return false;
    const auto &file = v_.at(c.investigationId);
    const auto &unit = o_.at(c.officerId);
    if (file.agencyId != unit.agencyId || file.offense != c.grounds ||
        file.state != (c.state == TrafficCaseState::Reopened
                           ? IncidentState::Active
                           : IncidentState::Resolved))
      return false;
    if (c.action == TrafficAction::Arrest) {
      if (!c_.contains(c.driverId) || !i_.contains(c.custodyIncident) ||
          i_.at(c.custodyIncident).kind != IncidentKind::TrafficViolation)
        return false;
      const auto &record =
          c.archivedCustody ? *c.archivedCustody : c_.at(c.driverId);
      if (!linkedCustody(c, record) ||
          ((c.archivedCustody || c.state == TrafficCaseState::Dismissed) &&
           record.state != CustodyState::Released) ||
          (c.archivedCustody &&
           (record.updatedAt > c_.at(c.driverId).updatedAt ||
            record.incidentId == c_.at(c.driverId).incidentId)))
        return false;
    } else if (c.action != TrafficAction::Citation ||
               !c.custodyIncident.empty() || c.archivedCustody)
      return false;
    if(c.court&&c.court->dismissed)continue; // Court rulings have no IA pattern.
    if (c.state == TrafficCaseState::Recorded) {
      if (!c.patternId.empty() || !c.investigatorId.empty() || c.reopenedAt ||
          !c.reviewReason.empty())
        return false;
    } else {
      const auto *p = completedPattern(c.patternId, c.reopenedAt);
      if (!p || p->investigatorId != c.investigatorId ||
          c.driverId == c.investigatorId || !documented(c.reviewReason))
        return false;
      const auto *item = linkedReview(*p, history_, c);
      if (!item || (c.state == TrafficCaseState::Dismissed &&
                    item->clip.finding != VideoFinding::Supports))
        return false;
    }
    if (c.state == TrafficCaseState::Recorded ||
        c.state == TrafficCaseState::Reopened) {
      if (!c.reviewerId.empty() || c.decidedAt || !c.ruling.empty())
        return false;
    } else if (!o_.contains(c.reviewerId) ||
               !independent(c, o_.at(c.reviewerId), unit) ||
               !documented(c.ruling) || c.decidedAt < c.reopenedAt)
      return false;
  }
  return true;
}
} // namespace civic_sentinel
