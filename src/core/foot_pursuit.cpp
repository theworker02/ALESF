#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool finitePoint(Position p) {
  return std::isfinite(p.x) && std::isfinite(p.y);
}

bool pending(FlightState state) {
  return state == FlightState::Reported || state == FlightState::Pursuing;
}

OccupantFlight *findFlight(Incident &call, const EntityId &person) {
  for (auto &flight : call.flights)
    if (flight.person == person)
      return &flight;
  return nullptr;
}
} // namespace

bool Simulation::reportOccupantFlight(const EntityId &id,
                                      const EntityId &person, Position lastSeen,
                                      Tick now) {
  auto *call = activeFollow(id, now, false);
  if (!call || !finitePoint(lastSeen) || findFlight(*call, person))
    return false;
  auto &f = *call->follow;
  if (f.phase != FollowPhase::ExitOrdered && f.phase != FollowPhase::Exited)
    return false;
  const auto first = f.occupants.begin() + f.current;
  const auto seat = std::find(first, f.occupants.end(), person);
  if (seat == f.occupants.end())
    return false;
  if (seat == first && !endApprehension(f.encounter, now))
    return false;
  call->flights.push_back({person, {}, lastSeen, now, now});
  f.updatedAt = now;
  emit({SimulationEventKind::OccupantFled, now, id, person,
        "Last known location reported"});
  if (seat == first)
    advanceExit(*call, now);
  // Dispatch may place the request in the queue. Assignment is not arrival.
  dispatch(now);
  return true;
}

std::optional<EntityId> Simulation::beginFootPursuit(const EntityId &id,
                                                     const EntityId &person,
                                                     Position seen, bool safe,
                                                     Tick now) {
  auto *call = activeFollow(id, now, true);
  if (!call || !safe || !finitePoint(seen))
    return std::nullopt;
  auto *flight = findFlight(*call, person);
  if (!flight || flight->state != FlightState::Reported ||
      std::any_of(
          call->flights.begin(), call->flights.end(),
          [](const auto &x) { return x.state == FlightState::Pursuing; }))
    return std::nullopt;
  auto &f = *call->follow;
  std::vector<std::pair<double, EntityId>> candidates;
  for (const auto &unit : call->assignedOfficerIds) {
    const auto &u = o_.at(unit);
    if (unit != f.lead && u.response->phase == ResponsePhase::OnScene &&
        !u.restricted() && u.distressId.empty() && u.pursuitIncident.empty() &&
        distance(u.position, call->position) <= f.range)
      candidates.emplace_back(distance(u.position, seen), unit);
  }
  if (candidates.size() < 2)
    return std::nullopt;
  const auto chosen =
      std::min_element(candidates.begin(), candidates.end())->second;
  flight->pursuer = chosen;
  flight->state = FlightState::Pursuing;
  if (!beginPursuit({id, chosen}, now)) {
    flight->state = FlightState::Reported;
    flight->pursuer.clear();
    return std::nullopt;
  }
  flight->lastSeen = seen;
  flight->seenAt = flight->updatedAt = f.updatedAt = now;
  emit({SimulationEventKind::FootPursuitStarted, now, id, chosen, person});
  return chosen;
}

bool Simulation::updateFootPursuit(const EntityId &id, const EntityId &officer,
                                   Position position, Position seen, Tick now) {
  auto *call = activeFollow(id, now, false);
  if (!call || !finitePoint(position) || !finitePoint(seen))
    return false;
  for (auto &flight : call->flights) {
    if (flight.state != FlightState::Pursuing || flight.pursuer != officer)
      continue;
    auto &u = o_.at(officer);
    if (!u.distressId.empty() || u.restricted())
      return false;
    u.position = position;
    u.response->updatedAt = now;
    flight.lastSeen = seen;
    flight.seenAt = flight.updatedAt = call->follow->updatedAt = now;
    return true;
  }
  return false;
}

bool Simulation::finishFootPursuit(const EntityId &id, const EntityId &person,
                                   FlightState outcome, Tick now) {
  auto it = i_.find(id);
  if (it == i_.end() || !it->second.follow ||
      outcome < FlightState::LostSight || outcome > FlightState::CalledOff)
    return false;
  auto &call = it->second;
  auto *flight = findFlight(call, person);
  auto &f = *call.follow;
  if (!flight || !pending(flight->state) || now < f.updatedAt ||
      (outcome == FlightState::Surrendered &&
       flight->state != FlightState::Pursuing))
    return false;
  for (const auto &unit : call.assignedOfficerIds)
    if (o_.at(unit).response->updatedAt > now)
      return false;
  const auto previous = flight->state;
  flight->state = outcome;
  if (previous == FlightState::Pursuing) {
    auto &u = o_.at(flight->pursuer);
    if (!endPursuit(u.id, now)) {
      flight->state = previous;
      return false;
    }
    // An officer away from the vehicle has to travel back before counting as
    // cover.
    if (distance(u.position, call.position) > f.range)
      u.response = ResponseProgress{id, ResponsePhase::EnRoute, now};
  }
  flight->updatedAt = f.updatedAt = now;
  if (call.assignedOfficerIds.size() >= 2 &&
      std::none_of(call.flights.begin(), call.flights.end(),
                   [](const auto &x) { return pending(x.state); }))
    call.waitingForCover = false;
  emit({SimulationEventKind::FootPursuitEnded, now, id, flight->pursuer,
        person});
  return true;
}

void Simulation::closeFlights(Incident &call, Tick now) {
  for (const auto &flight : call.flights)
    if (pending(flight.state))
      finishFootPursuit(call.id, flight.person, FlightState::CalledOff, now);
}

bool Simulation::validateFlights(const Incident &call) const {
  std::unordered_set<EntityId> people;
  bool chasing = false;
  for (const auto &flight : call.flights) {
    if (!people.insert(flight.person).second || flight.person.empty() ||
        !finitePoint(flight.lastSeen) || flight.seenAt < call.reportedAt ||
        flight.updatedAt < flight.seenAt ||
        flight.state < FlightState::Reported ||
        flight.state > FlightState::CalledOff ||
        (!flight.pursuer.empty() && !o_.contains(flight.pursuer)) ||
        (flight.state == FlightState::Reported && !flight.pursuer.empty()) ||
        (flight.state == FlightState::Surrendered && flight.pursuer.empty()))
      return false;
    if (!call.follow) {
      if (call.state != IncidentState::Resolved || pending(flight.state))
        return false;
      continue;
    }
    const auto &f = *call.follow;
    const auto seat =
        std::find(f.occupants.begin(), f.occupants.end(), flight.person);
    if (seat == f.occupants.end() ||
        static_cast<std::size_t>(seat - f.occupants.begin()) == f.current ||
        flight.updatedAt > f.updatedAt || flight.pursuer == f.lead)
      return false;
    if (flight.state != FlightState::Pursuing)
      continue;
    if (chasing || flight.pursuer.empty())
      return false;
    const auto &u = o_.at(flight.pursuer);
    if (!u.response || u.response->incidentId != call.id ||
        u.response->phase != ResponsePhase::OnScene ||
        u.pursuitIncident != call.id || u.pursuitStarted > flight.updatedAt)
      return false;
    chasing = true;
  }
  if (call.follow) {
    for (const auto &unit : call.assignedOfficerIds) {
      const auto &u = o_.at(unit);
      if (!u.pursuitIncident.empty() &&
          std::none_of(call.flights.begin(), call.flights.end(),
                       [&](const auto &flight) {
                         return flight.state == FlightState::Pursuing &&
                                flight.pursuer == unit;
                       }))
        return false;
    }
  }
  return true;
}
} // namespace civic_sentinel
