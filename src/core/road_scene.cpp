#include "civic_sentinel/core/simulation.hpp"
#include <unordered_set>

namespace civic_sentinel {
namespace {
bool name(const EntityId &s) {
  return s.size() <= 128 && s.find_first_not_of(" \r\t\n") != s.npos &&
         s.find('\0') == s.npos;
}
bool roadCall(const Incident &c) {
  return !c.follow && c.parentIncidentId.empty() &&
         (c.kind == IncidentKind::Collision ||
          c.kind == IncidentKind::Breakdown ||
          c.kind == IncidentKind::TrafficViolation);
}
bool valid(const RoadParty &party) {
  return name(party.vehicle) && (party.driver.empty() || name(party.driver)) &&
         party.towing >= TowChoice::Pending &&
         party.towing <= TowChoice::NotNeeded;
}
bool valid(const DrivingInquiry &r) {
  return name(r.driver) && r.choice >= AssessmentChoice::Offered &&
         r.choice <= AssessmentChoice::Unable;
}
RoadScene &scene(Incident &c, Tick now) {
  if (!c.road)
    c.road.emplace();
  c.road->updatedAt = now;
  return *c.road;
}
} // namespace

bool Simulation::directingScene(const EntityId &id, const EntityId &actor,
                                Tick now) const {
  if (actor.empty() || sceneLead(id) != actor)
    return false;
  const auto &c = i_.at(id);
  const auto &u = o_.at(actor);
  return roadCall(c) && c.state == IncidentState::Active &&
         c.revisedAt <= now && (!c.road || now >= c.road->updatedAt) &&
         now >= c.careUpdatedAt && now >= u.response->updatedAt &&
         now >= u.response->check.since && u.distressId.empty() &&
         u.pursuitIncident.empty();
}

bool Simulation::validateRoadScene(const Incident &call, Tick now) const {
  const auto &r = *call.road;
  if (!roadCall(call) || r.updatedAt < call.reportedAt || r.updatedAt > now ||
      (!r.closedLane.empty() &&
       (!name(r.closedLane) || call.state == IncidentState::Resolved)) ||
      (!r.authorizedFlow.empty() &&
       (r.closedLane.empty() || !name(r.authorizedFlow) ||
        r.authorizedFlow == r.closedLane)))
    return false;
  std::unordered_set<EntityId> vehicles;
  for (const auto &p : r.parties)
    if (!valid(p) || !vehicles.insert(p.vehicle).second ||
        (p.injuryReported && !call.requiresMedical) ||
        (p.towing == TowChoice::Requested && !call.requiresTow) ||
        (p.towing == TowChoice::Pending &&
         call.state == IncidentState::Resolved))
      return false;
  return !r.inquiry ||
         (valid(*r.inquiry) && (!r.inquiry->symptoms || call.requiresMedical));
}

bool Simulation::assessRoadParty(const EntityId &id, const EntityId &actor,
                                 RoadParty party, Tick now) {
  if (!directingScene(id, actor, now) || !valid(party))
    return false;
  auto &call = i_.at(id);
  if (!call.road)
    call.road.emplace();
  auto &r = *call.road;
  auto it =
      std::find_if(r.parties.begin(), r.parties.end(),
                   [&](const auto &p) { return p.vehicle == party.vehicle; });
  if (it != r.parties.end()) {
    if ((!it->driver.empty() && it->driver != party.driver) ||
        (it->towing != TowChoice::Pending && it->towing != party.towing) ||
        (it->injuryReported && !party.injuryReported) ||
        (it->driver == party.driver && it->towing == party.towing &&
         it->injuryReported == party.injuryReported))
      return false;
    *it = party;
  } else
    r.parties.push_back(party);
  r.updatedAt = now;
  call.requiresTow |= party.towing == TowChoice::Requested;
  call.requiresMedical |= party.injuryReported;
  emit({SimulationEventKind::VehicleAssessed, now, id, party.vehicle, actor});
  return true;
}

bool Simulation::directTraffic(const EntityId &id, const EntityId &actor,
                               EntityId lane, EntityId flow, bool conflict,
                               bool cleared, Tick now) {
  if (!directingScene(id, actor, now) || !name(lane) ||
      (!flow.empty() && (!name(flow) || flow == lane)))
    return false;
  auto &call = i_.at(id);
  if (call.road && !call.road->closedLane.empty() &&
      call.road->closedLane != lane)
    return false;
  for (const auto &[key, other] : i_)
    if (key != id && other.road && other.road->closedLane == lane)
      return false;
  if (cleared && (conflict || !flow.empty() || !call.road ||
                  call.road->closedLane != lane))
    return false;
  auto &r = scene(call, now);
  r.closedLane = cleared ? EntityId{} : lane;
  // A conflict or a requested direction change first revokes the old flow.
  if (conflict || (!r.authorizedFlow.empty() && flow != r.authorizedFlow))
    flow.clear();
  r.authorizedFlow = flow;
  emit({SimulationEventKind::TrafficDirected, now, id, lane,
        cleared        ? "reopened"
        : flow.empty() ? "hold"
                       : "allow " + flow});
  return true;
}

std::optional<AssessmentOutcome>
Simulation::assessDriving(const EntityId &id, const EntityId &actor,
                          DrivingInquiry input, Tick now) {
  if (!directingScene(id, actor, now) || !valid(input))
    return {};
  auto &call = i_.at(id);
  if (call.road && call.road->inquiry) {
    const auto &prior = *call.road->inquiry;
    if (prior.driver != input.driver)
      return {};
    input.symptoms |= prior.symptoms;
    input.drivingObserved |= prior.drivingObserved;
    if (prior.choice == AssessmentChoice::Declined && !input.symptoms)
      return {};
  } else if (input.choice != AssessmentChoice::Offered && !input.symptoms)
    return {};
  using enum AssessmentOutcome;
  const auto outcome =
      input.symptoms                                        ? Medical
      : input.communicationBarrier || input.mobilityBarrier ? Adapt
      : input.choice == AssessmentChoice::Offered           ? Explain
      : input.choice == AssessmentChoice::Declined          ? Declined
      : input.choice == AssessmentChoice::Unable || !input.drivingObserved
          ? Deferred
          : PolicyReview;
  scene(call, now).inquiry = input;
  if (outcome == Medical && call.careRequestedBy.empty())
    requestCare(id, actor, now);
  emit({SimulationEventKind::DrivingAssessment, now, id, input.driver,
        outcome == Medical    ? "medical assessment"
        : outcome == Adapt    ? "adapt assessment"
        : outcome == Explain  ? "explain optional assessment"
        : outcome == Declined ? "declined"
        : outcome == Deferred ? "deferred"
                              : "policy review"});
  return outcome;
}
} // namespace civic_sentinel
