#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool identifier(const EntityId &id) {
  return id.size() <= 256 &&
         id.find_first_not_of(" \t\r\n") != std::string::npos;
}
} // namespace
Credits TrafficCase::paid() const {
  Credits amount = 0;
  for (const auto &payment : payments)
    amount += payment.amount;
  return amount;
}
Credits TrafficCase::outstanding() const {
  return awaitingDelivery || state == TrafficCaseState::Dismissed ? 0 : fine - paid();
}
Credits TrafficCase::refunded() const {
  return state == TrafficCaseState::Dismissed ? paid() : 0;
}
bool Simulation::openFineAccount(const EntityId &driver, Credits amount) {
  return identifier(driver) && balances_.emplace(driver, amount).second;
}
// Derive the credit from the disposition. Replaying events or restoring a
// snapshot cannot apply the same refund twice.
std::optional<Credits> Simulation::fineBalance(const EntityId &driver) const {
  auto it = balances_.find(driver);
  if (it == balances_.end())
    return std::nullopt;
  auto balance = it->second;
  for (const auto &[_, c] : trafficCases_)
    if (c.driverId == driver && c.state != TrafficCaseState::Dismissed)
      balance -= c.paid();
  return balance;
}
bool Simulation::payFine(const EntityId &driver, const EntityId &id,
                         EntityId receipt, Credits amount, Tick now) {
  auto it = trafficCases_.find(id);
  if (it == trafficCases_.end() || !amount || !identifier(receipt))
    return false;
  auto &c = it->second;
  if(c.court&&c.state==TrafficCaseState::Recorded){
    const auto& court=*c.court;
    if(now<court.updatedAt||(!court.hearings.empty()&&!court.decidedAt))
      return false;
  }
  if (c.driverId != driver ||
      (c.state != TrafficCaseState::Recorded &&
       c.state != TrafficCaseState::Upheld) ||
      now < c.issuedAt || now < c.decidedAt ||
      (!c.payments.empty() && now < c.payments.back().at) ||
      amount > c.outstanding() || amount > fineBalance(driver).value_or(0))
    return false;
  for (const auto &[_, other] : trafficCases_)
    for (const auto &p : other.payments)
      if (p.receipt == receipt)
        return false;
  c.payments.push_back({receipt, amount, now});
  if(c.court&&c.state==TrafficCaseState::Recorded)c.court->updatedAt=now;
  emit({SimulationEventKind::FinePaid, now, id, driver, receipt});
  return true;
}
std::vector<EntityId> Simulation::trafficRecord(const EntityId &driver) const {
  std::vector<EntityId> ids;
  for (const auto &[id, c] : trafficCases_)
    if (c.driverId == driver && c.state != TrafficCaseState::Dismissed)
      ids.push_back(id);
  std::sort(ids.begin(), ids.end());
  return ids;
}
std::vector<DismissalNotice>
Simulation::dismissalNotices(const EntityId &driver) const {
  std::vector<DismissalNotice> notices;
  for (const auto &[id, c] : trafficCases_)
    if (c.driverId == driver && c.state == TrafficCaseState::Dismissed)
      notices.push_back(
          {id, c.action, c.decidedAt, c.refunded(), c.noticeRead, c.ruling});
  std::sort(notices.begin(), notices.end(), [](const auto &a, const auto &b) {
    return a.at == b.at ? a.caseId < b.caseId : a.at > b.at;
  });
  return notices;
}
bool Simulation::acknowledgeDismissal(const EntityId &driver,
                                      const EntityId &id) {
  auto it = trafficCases_.find(id);
  if (it == trafficCases_.end() || it->second.driverId != driver ||
      it->second.state != TrafficCaseState::Dismissed || it->second.noticeRead)
    return false;
  it->second.noticeRead = true;
  return true;
}
bool Simulation::validatePayments() const {
  auto available = balances_;
  for (const auto &[id, _] : available)
    if (!identifier(id))
      return false;
  std::unordered_set<EntityId> receipts;
  for (const auto &[_, c] : trafficCases_) {
    if (c.noticeRead && c.state != TrafficCaseState::Dismissed)
      return false;
    Credits remaining = c.fine;
    Tick previous = c.issuedAt;
    for (const auto &p : c.payments) {
      if (!identifier(p.receipt) || !receipts.insert(p.receipt).second ||
          !p.amount || p.amount > remaining ||
          !available.contains(c.driverId) || p.at < previous ||
          (c.state != TrafficCaseState::Recorded && !(c.court&&c.court->dismissed) && p.at > c.reopenedAt &&
           (c.state != TrafficCaseState::Upheld || p.at < c.decidedAt)))
        return false;
      remaining -= p.amount;
      previous = p.at;
      if (c.state != TrafficCaseState::Dismissed) {
        auto &balance = available.at(c.driverId);
        if (p.amount > balance)
          return false;
        balance -= p.amount;
      }
    }
  }
  return true;
}
} // namespace civic_sentinel
