#include "civic_sentinel/core/simulation.hpp"

namespace civic_sentinel {
// Match one specific, still-current observation. Unrelated claims cannot raise
// its confidence.
bool Simulation::knowsGrounds(const EntityId &officer, const EntityId &person,
                              std::string_view prefix, std::string_view fact,
                              Tick now) const {
  if (fact.size() > 128 || fact.find_first_not_of(" \t") == fact.npos ||
      fact.find_first_of("{}<>\r\n") != fact.npos ||
      fact.find('\0') != fact.npos)
    return false;
  auto claim = std::string(prefix) + std::string(fact);
  std::optional<Tick> closed;
  for (const auto &memory : memoriesFor(officer, person)) {
    if (memory.recordedAt <= now && memory.closedPedestrianGrounds == fact &&
        (!closed || *closed < memory.recordedAt))
      closed = memory.recordedAt;
  }
  for (const auto &record : knowledgeFor(officer, person, now)) {
    if ((closed && record.learnedAt <= *closed) || record.claim != claim ||
        !(record.confidence > 0 &&
          record.confidence >= policy().reasonableSuspicion))
      continue;
    if (record.source == KnowledgeSource::DirectObservation ||
        record.source == KnowledgeSource::Dispatch)
      return true;
  }
  return false;
}

bool Simulation::holdPedestrian(const EntityId &id, PedestrianHold hold,
                                Tick now) {
  auto &unit = o_.at(id);
  if (unit.state != UnitState::Available || unit.restricted() ||
      !unit.distressId.empty() || !unit.pursuitIncident.empty() ||
      attendingCourt(id) || hold.deadline <= now ||
      !knowsGrounds(id, hold.person, "offense:", hold.grounds, now))
    return false;
  pauseBeat(unit);
  unit.state = UnitState::PedestrianStop;
  unit.pedestrian = std::move(hold);
  ++unit.contactGeneration;
  emit({SimulationEventKind::PedestrianHeld, now, id, unit.pedestrian->person,
        unit.pedestrian->grounds});
  return true;
}
bool Simulation::releasePedestrian(const EntityId &id, std::uint64_t generation,
                                   Tick now) {
  auto &u = o_.at(id);
  if (!u.pedestrian || u.contactGeneration != generation ||
      now < u.pedestrian->startedAt)
    return false;
  const auto hold = *u.pedestrian;
  auto summary = "Pedestrian contact ended for " + hold.grounds;
  if (hold.checked)
    summary += " (protective check initiated)";
  if (!recordEncounter({id, hold.person, now, summary, 0, false, hold.grounds}))
    return false;
  u.pedestrian.reset();
  u.state = UnitState::Available;
  emit({SimulationEventKind::PedestrianReleased, now, id, hold.person,
        "free to leave"});
  return true;
}
void Simulation::expireContacts(Tick now) {
  std::vector<EntityId> due;
  for (const auto &[id, u] : o_) {
    if (!u.pedestrian || now < u.pedestrian->startedAt)
      continue;
    const auto &hold = *u.pedestrian;
    if (now >= hold.deadline ||
        !knowsGrounds(id, hold.person, "offense:", hold.grounds, now))
      due.push_back(id);
  }
  std::sort(due.begin(), due.end());
  for (const auto &id : due)
    releasePedestrian(id, o_.at(id).contactGeneration, now);
}
} // namespace civic_sentinel
