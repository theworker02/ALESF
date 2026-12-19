#include "civic_sentinel/simulation.hpp"
#include <chrono>
#include <iostream>
using namespace civic_sentinel;

int main(int argc, char **argv) {
  const bool verify = argc == 2 && std::string_view(argv[1]) == "--verify";
  InMemoryPersistence db;
  Simulation city(db);
  const EntityId site = "Market Square";
  if (!city.addAgency(
          {"city", "Turnaquil", Service::Police, {{0, 0}, {100, 100}}}) ||
      !city.addOfficer({"patrol", "city", "Officer Rivera"}) ||
      !city.openInvestigation({"report", "city", "Missing van"}) ||
      !city.addCamera({site, "city", {20, 20}, 30, true}) ||
      !city.watchPlate({"city", "TQ-481", "report", 0, 200}))
    return 1;
  VehicleObservation van{"van", "", {19, 20}};
  if (!city.captureVehicle(site, "square-1", van, "TQ-481", .94, 1) ||
      !city.verifyPlate(site, "square-1", "patrol", "TQ-481", 2))
    return 2;
  std::cout << "TURNAQUIL / Market Square\nAn officer verified a possible "
               "sighting of the missing van.\n";
  if (verify)
    std::cout << "Scripted camera test\n";
  constexpr std::string_view pad = "ABXY";
  Tick now = 3;
  for (;;) {
    auto puzzle = city.beginCameraPuzzle(site, "player", now);
    if (!puzzle)
      return 3;
    std::cout << "Read the glyphs right to left. Enter five letters within 12 "
                 "seconds.\n";
    for (auto i = puzzle->symbols.rbegin(); i != puzzle->symbols.rend(); ++i)
      std::cout << "[ " << pad[*i] << " ] ";
    std::cout << "\n> " << std::flush;
    const auto start = std::chrono::steady_clock::now();
    std::string input;
    if (!verify && !std::getline(std::cin, input))
      return 0;
    std::vector<unsigned> symbols;
    for (char ch : input)
      symbols.push_back(static_cast<unsigned>(pad.find(ch)));
    if (verify)
      symbols = puzzle->symbols;
    now += std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::steady_clock::now() - start)
               .count();
    if (city.solveCameraPuzzle(site, "player", symbols, now))
      break;
    if (verify)
      return 4;
    std::cout << (now >= puzzle->expiresAt ? "Time expired."
                                           : "Interference reported.")
              << " Advance 15 ticks and retry? [y/N] ";
    if (!std::getline(std::cin, input) || input != "y")
      return 0;
    now += 15;
    city.tick(now);
  }
  auto feed = city.cameraFeed(site, "player", now);
  if (!feed)
    return 5;
  std::cout << "Temporary feed access / " << feed->size()
            << " retained sightings\n";
  for (const auto &hit : *feed)
    std::cout << "Tick " << hit.at << "   " << hit.clipId << "   " << hit.plate
              << "\n";
  std::cout << "Spend access to interrupt the feed for eight ticks? [y/N] ";
  std::string action;
  if (!verify && (!std::getline(std::cin, action) || action != "y"))
    return 0;
  if (!city.interruptCamera(site, "player", now) ||
      city.captureVehicle(site, "gap", van, "TQ-481", .90, now + 1))
    return 6;
  city.tick(now + 8);
  if (!city.captureVehicle(site, "square-2", van, "TQ-481", .93, now + 8) ||
      city.cameraFeed(site, "player", now + 8) ||
      city.investigations().at("report").evidence.empty())
    return 7;
  std::cout
      << "Camera restored. Prior evidence retained. Guest access ended.\n";
  return 0;
}
