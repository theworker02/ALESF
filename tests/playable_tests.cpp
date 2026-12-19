#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
int main() {
  InMemoryPersistence persistence;
  Simulation sim(persistence);
  assert(sim.addAgency(
      {"metro", "Metro", Service::Police, {{0, 0}, {10, 10}}, {}, 10, 10}));
  assert(sim.addOfficer({"officer", "metro", "Officer", {}}));
  assert(sim.addIdentity(
      {"undercover", "metro", "metro", "Detective", true, true}));
  assert(sim.addIdentity({"impostor", "", "metro", "Officer", false, false}));
  assert(sim.addVehicle({"unit-1",
                         "metro",
                         "officer",
                         true,
                         false,
                         false,
                         SirenMode::Off,
                         1.,
                         {{"kit", "medical", "First aid", 1}}}));
  assert(sim.setEmergencyLights("officer", "unit-1", true, 1));
  assert(sim.setSiren("undercover", "unit-1", SirenMode::Wail, 2));
  assert(!sim.setSiren("impostor", "unit-1", SirenMode::Off, 3));
  assert(sim.vehicles().at("unit-1").siren == SirenMode::Wail);
  assert(!sim.setEmergencyLights("impostor", "unit-1", true, 3));
  auto recognition =
      sim.recognize({"observer", "metro", "", {}, {.experience = .9}},
                    {"impostor", "", "metro", "Officer", false, false}, .8);
  assert(recognition.identityDisputed);
  assert(sim.evaluateCompliance({.9, .9, .8, .8, .1, .1}).outcome ==
         ComplianceOutcome::Comply);
  assert(sim.evaluateCompliance({.1, 0, .1, .2, .8, .8}).outcome ==
         ComplianceOutcome::SeekHelp);
}
