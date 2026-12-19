#include "civic_sentinel/simulation.hpp"
#include <iostream>
#include <string_view>
using namespace civic_sentinel;

int main(int argc, char **argv) {
  InMemoryPersistence db;
  Simulation city(db);
  PlateWatch watch{"pd", "TQ-481", "theft", 0, 200};
  watch.stolen = StolenVehicle{{"Danton", "Courier", "blue"}, 100, 25};
  if (!city.addAgency(
          {"pd", "Central", Service::Police, {{0, 0}, {500, 500}}}) ||
      !city.addOfficer({"unit-7", "pd", "Patrol", {10, 0}}) ||
      !city.addOfficer({"unit-9", "pd", "Patrol", {150, 0}}) ||
      !city.openInvestigation({"theft", "pd", "Stolen vehicle"}) ||
      !city.addCamera({"Market", "pd", {}, 20, true}) ||
      !city.watchPlate(watch) ||
      !city.captureVehicle("Market", "clip-1", {"van", "", {3, 0}}, "TQ-481",
                           .96, 2))
    return 1;
  auto alerts = city.stolenAlertsFor("unit-7", 2);
  if (alerts.size() != 1 || !city.stolenAlertsFor("unit-9", 2).empty())
    return 2;
  auto &lead = alerts.front();
  std::cout << lead.recipientId << " | " << lead.message << '\n';
  VehicleObservation seen{"local-car", "driver", {14, 0}};
  auto observe = [&](Tick now, const std::string &plate,
                     const VehicleDescription &vehicle) {
    bool opened = city.startStolenVehicleStop(lead.id, "unit-7", seen, plate,
                                              vehicle, now);
    std::cout << plate << " / " << vehicle.color << " " << vehicle.make << " "
              << vehicle.model << " | "
              << (opened ? "Verified. Traffic stop started." : "No stop.")
              << '\n';
    return opened;
  };
  if (argc == 2 && std::string_view(argv[1]) == "--verify") {
    if (observe(3, "TQ-481", {"Danton", "Courier", "red"}) ||
        !city.trafficStops().empty())
      return 3;
    if (!observe(4, "TQ-481", {"Danton", "Courier", "blue"}) ||
        !city.trafficStops().contains("driver") ||
        !city.stolenAlertsFor("unit-7", 4).empty())
      return 4;
    return 0;
  }
  for (Tick now = 3; now < watch.expiresAt; ++now) {
    std::string plate;
    VehicleDescription vehicle;
    std::cout << "Observed plate, make, model and color (space-separated, q to "
                 "quit)> ";
    if (!(std::cin >> plate) || plate == "q")
      return 0;
    if (!(std::cin >> vehicle.make >> vehicle.model >> vehicle.color))
      return 5;
    if (observe(now, plate, vehicle))
      return 0;
  }
  std::cout << "Report expired.\n";
}
