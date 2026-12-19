#pragma once

#include "civic_sentinel/simulation.hpp"

#include <string>
#include <vector>

namespace civic_sentinel {

// A portable, engine-neutral scenario. It intentionally describes simulation
// state, not maps, models, animation clips, or real-world procedures.
struct ScenarioDefinition {
  std::string id;
  std::string displayName;
  std::string intendedGameStyle;
  std::vector<Agency> agencies;
  std::vector<Officer> officers;
  std::vector<Incident> incidents;
  std::vector<Investigation> investigations;
  std::vector<IdentityProfile> identities;
  std::vector<EmergencyVehicle> vehicles;
};

struct ScenarioLoadResult {
  bool success{};
  std::size_t agenciesLoaded{};
  std::size_t officersLoaded{};
  std::size_t incidentsLoaded{};
  std::size_t investigationsLoaded{};
  std::string error;
};

class ScenarioLibrary {
public:
  static ScenarioDefinition openWorldResponse();
  static ScenarioDefinition stealthInvestigation();
  static ScenarioDefinition publicSafetyShift();
  static ScenarioLoadResult load(Simulation &, const ScenarioDefinition &);
};

} // namespace civic_sentinel
