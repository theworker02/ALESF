#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool label(const EntityId &s) {
  return !s.empty() && s.size() <= 512 &&
         s.find_first_not_of(" \r\t\n") != EntityId::npos;
}
Exhibit *findItem(Investigation &file, const EntityId &id) {
  for (auto &item : file.exhibits)
    if (item.id == id) return &item;
  return nullptr;
}
} // namespace

bool Simulation::validateExhibits(const Investigation &file, Tick now) const {
  std::unordered_set<EntityId> labels;
  // Former holders may since have retired or been suspended.
  auto known = [&](const auto &id) {
    return o_.contains(id) && o_.at(id).agencyId == file.agencyId;
  };
  for (const auto &item : file.exhibits) {
    if (!label(item.id) || !labels.insert(item.id).second || !label(item.origin) ||
        item.collectedAt > now || !known(item.collector))
      return false;
    auto holder = item.collector;
    Tick since = item.collectedAt;
    bool pending = false;
    for (const auto &step : item.transfers) {
      if (pending || step.from != holder || !known(step.to) || step.to == holder ||
          step.offeredAt < since || step.offeredAt > now)
        return false;
      pending = !step.acceptedAt;
      if (!pending) {
        since = *step.acceptedAt;
        if (since < step.offeredAt || since > now) return false;
        holder = step.to;
      }
    }
  }
  return true;
}

bool Simulation::eligibleHolder(const Investigation &file, const EntityId &id) const {
  auto it = o_.find(id);
  if (it == o_.end() || file.state == IncidentState::Resolved) return false;
  const auto &unit = it->second;
  return unit.agencyId == file.agencyId && !unit.restricted() &&
         unit.state != UnitState::OffDuty && unit.state != UnitState::OutOfService;
}

bool Simulation::collectExhibit(const EntityId &id, Exhibit item) {
  auto it = v_.find(id);
  if (it == v_.end() || !label(item.id) || !label(item.origin) ||
      !item.returnedTo.empty() || !item.receipt.empty() || item.returnedAt ||
      !item.transfers.empty() || !eligibleHolder(it->second, item.collector) ||
      findItem(it->second, item.id))
    return false;
  it->second.exhibits.push_back(item);
  emit({SimulationEventKind::ExhibitCollected, item.collectedAt, id, item.id, item.collector});
  return true;
}

bool Simulation::offerExhibit(const EntityId &id, const EntityId &key,
                              const EntityId &from, const EntityId &to, Tick now) {
  auto it = v_.find(id);
  if (it == v_.end() || from == to || !eligibleHolder(it->second, from) ||
      !eligibleHolder(it->second, to)) return false;
  auto *item = findItem(it->second, key);
  if (!item || !item->returnedTo.empty() || item->holder() != from || now < item->collectedAt) return false;
  if (!item->transfers.empty()) {
    const auto &last = item->transfers.back();
    if (!last.acceptedAt || now < *last.acceptedAt || now <= last.offeredAt)
      return false;
  }
  item->transfers.push_back({from, to, now});
  emit({SimulationEventKind::TransferOffered, now, id, key, to});
  return true;
}

bool Simulation::acceptExhibit(const EntityId &id, const EntityId &key,
                               const EntityId &recipient, Tick offeredAt, Tick now) {
  auto it = v_.find(id);
  if (it == v_.end() || !eligibleHolder(it->second, recipient)) return false;
  auto *item = findItem(it->second, key);
  if (!item || item->transfers.empty()) return false;
  auto &last = item->transfers.back();
  if (last.acceptedAt || last.to != recipient || last.offeredAt != offeredAt ||
      now < offeredAt) return false;
  last.acceptedAt = now;
  emit({SimulationEventKind::TransferAccepted, now, id, key, recipient});
  return true;
}
} // namespace civic_sentinel
