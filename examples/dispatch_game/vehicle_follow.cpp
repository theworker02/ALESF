#include "civic_sentinel/simulation.hpp"
#include <iostream>
#include <string_view>
using namespace civic_sentinel;

int main(int argc, char **argv) {
  const bool runner = argc == 2 && std::string_view(argv[1]) == "--runner";
  InMemoryPersistence db;
  Simulation city(db);
  std::vector<EntityId> orders;
  city.subscribe([&](const SimulationEvent &e) {
    switch (e.kind) {
    case SimulationEventKind::OccupantFled:
      std::cout << e.secondaryId << " fled on foot\n";
      break;
    case SimulationEventKind::FootPursuitStarted:
      std::cout << e.secondaryId << " pursuing " << e.detail << " on foot\n";
      break;
    case SimulationEventKind::FootPursuitEnded:
      std::cout << e.secondaryId << " ended pursuit of " << e.detail << "\n";
      break;
    case SimulationEventKind::VehicleFollowStarted:
      std::cout << e.secondaryId << " following " << e.detail << "\n";
      break;
    case SimulationEventKind::CoverAssigned:
    case SimulationEventKind::ResponseArrived:
    case SimulationEventKind::OfficerDialogue:
      std::cout << e.secondaryId << " | " << e.detail << "\n";
      break;
    case SimulationEventKind::OccupantExitOrdered:
      orders.push_back(e.secondaryId);
      break;
    case SimulationEventKind::OccupantSecured:
      std::cout << e.secondaryId << " secured\n";
      break;
    case SimulationEventKind::VehicleCleared:
      std::cout << e.detail << " clear\n";
      break;
    default:
      break;
    }
  });
  PlateWatch watch{"pd", "TQ-481", "theft", 0, 200};
  watch.stolen = StolenVehicle{{"Danton", "Courier", "blue"}, 100, 25};
  if (!city.addAgency(
          {"pd", "Central", Service::Police, {{0, 0}, {500, 500}}}) ||
      !city.addOfficer({"unit-7", "pd", "Patrol", {10, 0}}) ||
      !city.addOfficer({"unit-9", "pd", "Patrol", {150, 0}}) ||
      !city.openInvestigation({"theft", "pd", "Stolen vehicle"}) ||
      !city.addCamera({"Market", "pd", {}, 20, true}) ||
      !city.watchPlate(watch) ||
      !city.captureVehicle("Market", "clip", {"van", "", {3, 0}}, "TQ-481", .96,
                           2))
    return 1;

  auto alerts = city.stolenAlertsFor("unit-7", 3);
  if (alerts.empty())
    return 2;
  const auto id = alerts.front().id;
  VehicleObservation car{"van", "driver", {14, 0}, 30, 50};
  if (!city.beginStolenVehicleFollow(id, "unit-7", car, "TQ-481",
                                     {"Danton", "Courier", "blue"}, 3) ||
      !city.requestCover(id, "unit-7", 4) || !city.trafficStops().empty())
    return 3;

  // The host supplies travel, line of sight and an observed safety concern.
  car.position = {110, 0};
  if (!city.trackVehicle(id, {100, 0}, car, 16) ||
      !city.updateTravel({id, "unit-9", TravelEvent::Arrived, {98, 0}, 16}) ||
      !city.signalHighRiskStop(id, StopRisk::ViolentThreat, true, 16))
    return 4;
  car.speedKph = 0;
  if (runner && !city.addOfficer({"unit-12", "pd", "Relief", {180, 0}}))
    return 10;
  const std::vector<EntityId> people{"driver", "front passenger",
                                     "rear passenger"};
  if (!city.orderVehicleExits(id, car, people, 18))
    return 5;
  Tick now = 19;
  std::optional<EntityId> chaser;
  if (runner) {
    if (!city.reportOccupantFlight(id, people.back(), {115, 0}, now++) ||
        !city.updateTravel({id, "unit-12", TravelEvent::Arrived, {120, 0}, 24}))
      return 11;
    now = 25;
    chaser = city.beginFootPursuit(id, people.back(), {147, 0}, true, now++);
    if (!chaser ||
        !city.updateFootPursuit(id, *chaser, {152, 0}, {164, 0}, now++))
      return 12;
  }
  for (std::size_t n = 0; n < people.size(); ++n) {
    if (runner && n == people.size() - 1)
      break;
    if (orders.size() != n + 1 || orders[n] != people[n])
      return 6;
    if (!city.reportOccupantExited(id, people[n], now++))
      return 7;
    if (!city.confirmOccupantSecured(id, people[n], now++))
      return 8;
  }
  if (runner) {
    if (orders.size() != 2 ||
        !city.finishFootPursuit(id, people.back(), FlightState::Surrendered,
                                now++) ||
        !city.updateTravel(
            {id, *chaser, TravelEvent::Arrived, {116, 0}, now + 8}))
      return 13;
    now += 9;
  }
  if (!city.resolveIncident(id, now++) ||
      !city.endTrafficStop("driver", now++) ||
      !city.clearPlateWatch("theft", "TQ-481", now))
    return 9;
  return 0;
}
