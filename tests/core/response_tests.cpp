#include "civic_sentinel/simulation.hpp"
#include <cassert>
#include <limits>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence memory;
  Simulation sim(memory);
  const Jurisdiction area{{0, 0}, {100, 100}};
  assert(sim.addAgency({"pd", "Patrol", Service::Police, area}));
  assert(sim.addAgency({"med", "Ambulance", Service::Medical, area}));
  assert(sim.addAgency({"tow", "Recovery", Service::Towing, area}));
  assert(sim.addOfficer({"bravo", "pd", "Ben", {5, 5}}));
  assert(sim.addOfficer({"alpha", "pd", "Ana", {5, 5}}));
  assert(sim.addOfficer({"medic", "med", "Dee", {1, 1}}));
  assert(sim.addVehicle({"car", "pd", "alpha"}));
  assert(sim.reportIncident({"bank", IncidentKind::Crime, {9, 9}, 5, 1}));
  assert(sim.reportIncident({"future", IncidentKind::Crime, {1, 1}, 5, 100}));
  auto first = sim.dispatch(1);
  assert(first.size() == 1 && first.front().officerId == "alpha");
  assert(!sim.updateTravel(
      {"bank", "alpha", TravelEvent::Congestion, {6, 6}, 0, 3}));
  assert(!sim.updateTravel({"bank",
                            "alpha",
                            TravelEvent::RoadClosure,
                            {6, 6},
                            2,
                            std::numeric_limits<Tick>::max()}));
  assert(sim.updateTravel(
      {"bank", "alpha", TravelEvent::RoadClosure, {6, 6}, 2, 4}));
  assert(!sim.updateTravel({"bank", "alpha", TravelEvent::Arrived, {9, 9}, 4}));
  assert(sim.dispatch(4).empty());
  sim.tick(6);
  assert(sim.officers().at("alpha").response->phase == ResponsePhase::EnRoute);
  TravelUpdate crash{"bank", "alpha", TravelEvent::Collision,
                     {7, 8}, 7,       0,
                     "tree", "wrong", true};
  assert(!sim.updateTravel(crash));
  assert(!sim.incidents().contains("tree"));
  crash.vehicleId = "car";
  std::vector<SimulationEventKind> events;
  sim.subscribe([&](const SimulationEvent &e) { events.push_back(e.kind); });
  auto replacements = sim.updateTravel(crash);
  assert(replacements && replacements->size() == 2);
  assert(events.front() == SimulationEventKind::ResponseInterrupted);
  assert(events.back() == SimulationEventKind::DispatchAssigned);
  assert(!sim.updateTravel(crash));
  assert(sim.officers().at("alpha").state == UnitState::OutOfService);
  assert(sim.officers().at("bravo").response->incidentId == "bank");
  assert(sim.officers().at("medic").response->incidentId == "tree");
  assert(sim.incidents().at("tree").parentIncidentId == "bank");
  assert(sim.incidents().at("tree").position.y == 8);
  assert(sim.vehicles().at("car").immobilized);
  assert(!sim.returnToService("alpha", {0, 0}, 8));
  assert(sim.updateTravel({"tree", "medic", TravelEvent::Arrived, {7, 8}, 8}));
  assert(!sim.resolveIncident("tree", 8)); // tow still unavailable
  auto save = sim.snapshot(8);
  Simulation loaded(memory);
  assert(loaded.restore(save));
  auto broken = save;
  broken.vehicles.front().assignedActorId = "bravo";
  assert(!loaded.restore(broken));
  broken = save;
  broken.vehicles.push_back(broken.vehicles.front());
  assert(!loaded.restore(broken));
  assert(loaded.vehicles().at("car").immobilized);
  save.incidents.front().assignedOfficerIds.push_back("unknown");
  assert(!loaded.restore(save));
  assert(loaded.addOfficer({"truck", "tow", "Sam", {0, 0}}));
  auto tow = loaded.dispatch(9);
  assert(tow.size() == 1 && tow.front().incidentId == "tree");
  assert(
      loaded.updateTravel({"tree", "truck", TravelEvent::Arrived, {7, 8}, 10}));
  assert(loaded.resolveIncident("tree", 11));
  assert(!loaded.returnToService("alpha", {}, 10));
  assert(loaded.returnToService("alpha", {}, 12));
  assert(!loaded.vehicles().at("car").immobilized);
  assert(!loaded.returnToService("alpha", {}, 12));
  assert(
      loaded.updateTravel({"bank", "bravo", TravelEvent::Arrived, {9, 9}, 13}));
  assert(!loaded.updateTravel(
      {"bank", "bravo", TravelEvent::Arrived, {9, 9}, 14}));
  assert(loaded.resolveIncident("bank", 14));
  assert(loaded.dispatch(15).empty());

  Simulation scarce(memory);
  assert(scarce.addAgency({"pd", "Patrol", Service::Police, area}));
  assert(scarce.addOfficer({"only", "pd", "Lee", {1, 1}}));
  assert(scarce.reportIncident({"low", IncidentKind::Disturbance, {1, 1}, 1}));
  assert(scarce.reportIncident({"high", IncidentKind::Crime, {90, 90}, 5}));
  assert(scarce.dispatch(0).at(0).incidentId == "high");
  auto old = scarce.snapshot(1);
  old.version = 2;
  old.officers.front().response.reset();
  assert(scarce.restore(old));
  auto noBackup = scarce.updateTravel(
      {"high", "only", TravelEvent::Breakdown, {2, 2}, 2, 0, "tow1"});
  assert(noBackup && noBackup->empty());
  assert(scarce.incidents().at("high").state == IncidentState::Reported);
  assert(scarce.addOfficer({"backup", "pd", "Kim", {10, 10}}));
  assert(scarce.dispatch(3).at(0).incidentId == "high");
  assert(scarce.updateTravel(
      {"high", "backup", TravelEvent::Breakdown, {5, 6}, 4, 0, "tow2"}));
  assert(scarce.incidents().at("high").assignedOfficerIds.empty());
  assert(scarce.incidents().at("tow2").requiresTow);

  Simulation detour(memory);
  assert(detour.addAgency({"pd", "City", Service::Police, area}));
  assert(detour.addAgency(
      {"aid", "County", Service::Police, {{110, 0}, {180, 100}}}));
  assert(detour.addOfficer({"near", "pd", "Alex", {2, 2}}));
  assert(detour.addOfficer({"far", "aid", "River", {110, 2}}));
  assert(detour.reportIncident({"flood", IncidentKind::Disturbance, {2, 3}}));
  detour.setRouteCost([](const Officer &officer, const Incident &,
                         Tick now) -> std::optional<double> {
    if (officer.id == "near")
      return std::nullopt;
    return now < 10 ? std::numeric_limits<double>::infinity() : 17.;
  });
  assert(detour.dispatch(9).empty());
  const auto aid = detour.dispatch(10);
  assert(aid.size() == 1 && aid[0].mutualAid && aid[0].travelCost == 17.);
  detour.setRouteCost({});
  auto rerouted = detour.updateTravel(
      {"flood", "far", TravelEvent::Breakdown, {98, 4}, 11, 0, "mechanic"});
  assert(rerouted && rerouted->size() == 1 &&
         rerouted->front().officerId == "near");
}
