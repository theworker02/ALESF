#include "civic_sentinel/simulation.hpp"
#include <iostream>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence memory;
  Simulation city(memory);
  city.subscribe([](const SimulationEvent &e) {
    std::cout << e.at << " " << e.primaryId << " " << e.secondaryId << " ";
    if (e.kind == SimulationEventKind::TrafficStopEnded)
      std::cout << "stop ended, diverted to ";
    std::cout << e.detail << '\n';
  });
  Officer patrol{"patrol", "metro", "Reyes", {1, 1}};
  patrol.personality.demeanor = Demeanor::Humorous;
  if (!city.addAgency(
          {"metro", "Metro", Service::Police, {{0, 0}, {30, 30}}}) ||
      !city.addBusiness({"diner", BusinessKind::Restaurant, {4, 3}}) ||
      !city.addOfficer(patrol) ||
      !city.startTrafficStop({"driver", "patrol", "sedan"}) ||
      !city.pressBusinessPanic("alarm", "diner", 1) ||
      city.trafficStops().at("driver").divertedTo != "alarm")
    return 1;

  Officer veteran{"supervisor", "metro", "Cole", {10, 8}};
  veteran.rank = PoliceRank::Sergeant;
  veteran.personality.experience = .95;
  if (!city.addOfficer(veteran) ||
      !city.addOfficer({"cover", "metro", "Kim", {6, 4}}) ||
      !city.updateTravel(
          {"alarm", "patrol", TravelEvent::Arrived, {4, 3}, 6}) ||
      !city.pressOfficerPanic("distress", "patrol", {4, 3}, 7) ||
      city.radioHistory().size() != 2)
    return 2;
  for (const auto &id : city.incidents().at("distress").assignedOfficerIds)
    if (!city.updateTravel({"distress", id, TravelEvent::Arrived, {4, 3}, 12}))
      return 3;

  if (!city.addIdentity({"visitor", "", "metro", "Lieutenant"}) ||
      !city.addCivilianVehicle("coupe", "visitor"))
    return 4;
  auto result = city.observeOfficerClaim(
      {"supervisor", "visitor", "coupe", 13, 1, 0, true, true});
  if (!result || !result->identityDisputed)
    return 5;
  return city.resolveIncident("distress", 14) &&
                 city.resolveIncident("alarm", 15)
             ? 0
             : 6;
}
