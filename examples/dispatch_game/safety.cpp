#include "civic_sentinel/core/simulation.hpp"
#include <iostream>

using namespace civic_sentinel;

int main() {
  InMemoryPersistence memory;
  Simulation city(memory);
  city.subscribe([&city](const SimulationEvent &e) {
    std::cout << e.at << " " << e.primaryId << " " << e.secondaryId
              << " " << e.detail;
    if (e.kind == SimulationEventKind::RadioTransmitted &&
        city.radioHistory().back().status == TransmissionStatus::Interfered)
      std::cout << " [interference, not delivered]";
    std::cout << '\n';
  });

  if (!city.addAgency({"city", "City Police", Service::Police, {{0, 0}, {20, 20}}}) ||
      !city.addOfficer({"desk", "city", "Radio", {}, {}, UnitState::OffDuty}) ||
      !city.addOfficer({"patrol", "city", "Patrol", {1, 1}}) ||
      !city.addOfficer({"cover", "city", "Cover", {10, 10}}))
    return 1;

  Incident call{"market", IncidentKind::Disturbance, {2, 2}};
  call.safety = {.interval = 10, .retryInterval = 3, .attempts = 3,
                 .radioRecipient = "desk"};
  if (!city.reportIncident(call) || city.dispatch(0).size() != 1 ||
      !city.updateTravel({"market", "patrol", TravelEvent::Arrived, {2, 2}, 1}))
    return 2;

  city.tick(11);
  if (!city.transmitRadio({.id = "check-in", .senderId = "patrol",
                           .recipientId = "desk", .message = "All clear",
                           .signalQuality = 0.1, .sentAt = 12,
                           .statusForIncident = "market"}) ||
      city.radioHistory().back().status != TransmissionStatus::Interfered)
    return 3;

  city.tick(14);
  city.tick(17);
  city.tick(20);
  if (!city.officers().at("patrol").response->check.overdue ||
      !city.updateTravel({"market", "cover", TravelEvent::Arrived, {2, 2}, 24}))
    return 4;

  // Host confirms visual contact after the second unit reaches the market.
  return city.verifyPartner("market", "cover", "patrol", 25) &&
         city.resolveIncident("market", 26) ? 0 : 5;
}
