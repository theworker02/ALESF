#include "civic_sentinel/core/simulation.hpp"

namespace civic_sentinel {
namespace {
bool label(const EntityId &s) {
  return s.size() <= 128 && s.find_first_not_of(" \t\r\n") != s.npos &&
         s.find('\0') == s.npos;
}
bool valid(const DocumentChecks &c) {
  for (auto item : {c.license, c.registration, c.insurance})
    if (item < DocumentCheck::Unknown || item > DocumentCheck::NotRequired)
      return false;
  return true;
}
bool valid(const PullOver &p) {
  return std::isfinite(p.position.x) && std::isfinite(p.position.y);
}
bool active(const TrafficStop &stop, const EntityId &unit, Tick now) {
  return !stop.ended && stop.officerId == unit && !stop.supervisorRequested &&
         stop.updatedAt <= now;
}
} // namespace

bool ViolationSource::validAt(Tick now) const {
  return label(source) && label(rule) && observedAt <= now &&
         now - observedAt <= maxAge && minimumConfidence >= 0 &&
         minimumConfidence <= confidence && confidence > 0 && confidence <= 1 &&
         std::isfinite(speedKph) && speedKph >= 0 && std::isfinite(limitKph) &&
         limitKph >= 0;
}
bool DocumentChecks::cleared() const {
  for (auto item : {license, registration, insurance})
    if (item != DocumentCheck::Valid && item != DocumentCheck::NotRequired)
      return false;
  return true;
}
bool DocumentChecks::mismatch() const {
  return license == DocumentCheck::Invalid ||
         registration == DocumentCheck::Invalid ||
         insurance == DocumentCheck::Invalid;
}

bool Simulation::updatePullOver(const EntityId &driver, const EntityId &officer,
                                PullOver report, Tick now) {
  auto it = t_.find(driver);
  if (it == t_.end() || !active(it->second, officer, now) || !valid(report) ||
      it->second.documents != DocumentStatus::NotRequested)
    return false;
  auto &s = it->second;
  if (s.roadside.pullOver && s.roadside.pullOver->acknowledged)
    report.acknowledged = true;
  s.roadside.pullOver = report;
  s.updatedAt = now;
  emit({SimulationEventKind::PullOverUpdated, now, driver, officer,
        report.safeSite && report.stopped ? "stationary"
        : report.acknowledged             ? "seeking safe site"
                                          : "awaiting acknowledgment"});
  return true;
}

bool Simulation::checkDocuments(const EntityId &driver, const EntityId &officer,
                                DocumentChecks checks, Tick now) {
  auto it = t_.find(driver);
  if (it == t_.end() || !active(it->second, officer, now) || !valid(checks) ||
      it->second.documents != DocumentStatus::Presented)
    return false;
  it->second.roadside.checks = checks;
  it->second.updatedAt = now;
  emit({SimulationEventKind::DocumentsChecked, now, driver, officer,
        checks.mismatch()  ? "mismatch"
        : checks.cleared() ? "verified"
                           : "pending"});
  return true;
}

bool Simulation::deliverWarning(const EntityId &driver, const EntityId &officer,
                                Tick now) {
  auto it = t_.find(driver);
  if (it == t_.end() || !active(it->second, officer, now))
    return false;
  auto &s = it->second;
  if (s.roadside.warningAt || s.statedReason.empty() ||
      !s.trafficCaseIds.empty() || s.documents != DocumentStatus::Presented ||
      (s.roadside.checks && !s.roadside.checks->cleared()))
    return false;
  s.roadside.warningAt = now;
  s.updatedAt = now;
  emit({SimulationEventKind::WarningDelivered, now, driver, officer,
        s.statedReason});
  return true;
}

bool Simulation::deliverTicket(const EntityId &id, const EntityId &driver,
                               Tick now) {
  auto it = trafficCases_.find(id);
  if (it == trafficCases_.end())
    return false;
  auto &c = it->second;
  if (!c.awaitingDelivery || c.driverId != driver ||
      c.state != TrafficCaseState::Recorded || now < c.issuedAt ||
      (c.court && (now < c.court->updatedAt || now >= c.court->dueAt())))
    return false;
  c.awaitingDelivery = false;
  c.deliveredAt = now;
  if (c.court)
    c.court->updatedAt = now;
  emit({SimulationEventKind::TicketDelivered, now, id, driver, c.officerId});
  if (c.court && c.court->terms.mandatory)
    emit({SimulationEventKind::CourtSummonsServed, now, id, driver,
          c.court->terms.venue});
  return true;
}

bool Simulation::validateRoadside(const SimulationSnapshot &x) const {
  for (const auto &[_, call] : i_)
    if (call.road && (x.version < 23 || !validateRoadScene(call, x.capturedAt)))
      return false;
  auto validate = [&](const RoadsideRecord &r, Tick start, Tick end) {
    if (x.version < 23 && (r.source || r.pullOver || r.checks || r.warningAt))
      return false;
    return (!r.source || r.source->validAt(start)) &&
           (!r.pullOver || valid(*r.pullOver)) &&
           (!r.checks || valid(*r.checks)) &&
           (!r.warningAt || (*r.warningAt >= start && *r.warningAt <= end));
  };
  for (const auto &[_, s] : t_)
    if (!validate(s.roadside, s.startedAt, s.updatedAt))
      return false;
  for (const auto &s : history_)
    if (!validate(s.roadside, s.startedAt, s.endedAt))
      return false;
  for (const auto &[_, c] : trafficCases_) {
    if (x.version < 23 && (c.awaitingDelivery || c.deliveredAt ||
                           (c.court && !c.court->corrections.empty())))
      return false;
    if ((c.awaitingDelivery || c.deliveredAt) &&
        c.action != TrafficAction::Citation)
      return false;
    if (c.awaitingDelivery &&
        (c.deliveredAt || !c.payments.empty() ||
         (c.court && (c.court->remindedAt || c.court->overdueAt ||
                      c.court->decidedAt || !c.court->corrections.empty()))))
      return false;
    if (c.deliveredAt &&
        (*c.deliveredAt < c.issuedAt || *c.deliveredAt > x.capturedAt ||
         (c.court && *c.deliveredAt > c.court->updatedAt)))
      return false;
  }
  return true;
}
} // namespace civic_sentinel
