#include <civic_sentinel/simulation.hpp>
#include <iostream>

using namespace civic_sentinel;

int main() {
  InMemoryPersistence memory;
  Simulation city(memory);
  const Jurisdiction district{{0, 0}, {100, 100}};
  city.addAgency({"police", "Metro Police", Service::Police, district});
  city.addAgency({"road", "Roadside Recovery", Service::Towing, district});
  city.addOfficer({"unit-7", "police", "Lee", {10, 20}});
  city.addOfficer({"unit-9", "police", "Morgan", {50, 40}});
  city.addOfficer({"tow-1", "road", "Taylor", {60, 20}});
  city.addVehicle({"car-7", "police", "unit-7"});
  city.subscribe([](const SimulationEvent &event) {
    std::cout << event.at << "  " << event.primaryId << "  "
              << event.secondaryId << "  " << event.detail << '\n';
  });

  city.reportIncident({"bank", IncidentKind::Crime, {20, 20}, 5, 1});
  auto sent = city.dispatch(1);
  if (sent.size() != 1 || sent.front().officerId != "unit-7")
    return 1;

  // In a game, the vehicle controller reports this after a disabling impact.
  const auto reassigned = city.updateTravel({.incidentId = "bank",
                                             .officerId = "unit-7",
                                             .event = TravelEvent::Collision,
                                             .position = {14, 20},
                                             .at = 4,
                                             .recoveryId = "tree-42",
                                             .vehicleId = "car-7"});
  if (!reassigned || reassigned->size() != 2)
    return 2;
  for (const auto &task : *reassigned) {
    const auto destination = city.incidents().at(task.incidentId).position;
    std::cout << "Route " << task.officerId << " to " << destination.x << ", "
              << destination.y << '\n';
  }
  if (!city.updateTravel(
          {"bank", "unit-9", TravelEvent::Arrived, {20, 20}, 9}) ||
      !city.updateTravel(
          {"tree-42", "tow-1", TravelEvent::Arrived, {14, 20}, 12}))
    return 3;
  if (!city.resolveIncident("tree-42", 16) || !city.resolveIncident("bank", 18))
    return 4;
  // The repair shop and duty system have cleared the unit.
  return city.returnToService("unit-7", {5, 5}, 30) ? 0 : 5;
}
