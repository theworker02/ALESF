#include "civic_sentinel/profiles.hpp"
#include "civic_sentinel/scenarios.hpp"

#include <cassert>

using namespace civic_sentinel;

int main() {
  InMemoryPersistence persistence;
  Simulation simulation(persistence);

  ProfileCatalog::apply(simulation, GameplayProfile::Arcade);
  assert(simulation.policy().probableCause == .55);
  assert(ProfileCatalog::parse("SYSTEMIC") == GameplayProfile::Systemic);
  assert(!ProfileCatalog::parse("unknown-profile"));

  const auto result =
      ScenarioLibrary::load(simulation, ScenarioLibrary::openWorldResponse());
  assert(result.success);
  assert(result.agenciesLoaded == 1);
  assert(result.officersLoaded == 1);
  assert(result.incidentsLoaded == 1);
  assert(!simulation.dispatch(1).empty());
}
