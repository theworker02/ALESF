#include "civic_sentinel/profiles.hpp"
#include "civic_sentinel/scenarios.hpp"

#include <iostream>

int main() {
  civic_sentinel::InMemoryPersistence persistence;
  civic_sentinel::Simulation simulation(persistence);
  civic_sentinel::ProfileCatalog::apply(
      simulation, civic_sentinel::GameplayProfile::Systemic);

  const auto result = civic_sentinel::ScenarioLibrary::load(
      simulation, civic_sentinel::ScenarioLibrary::publicSafetyShift());
  if (!result.success) {
    std::cerr << result.error << '\n';
    return 1;
  }
  std::cout << "Loaded " << result.agenciesLoaded << " agencies and "
            << result.incidentsLoaded << " incident(s).\n";
}
