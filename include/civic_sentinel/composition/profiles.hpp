#pragma once

#include "civic_sentinel/simulation.hpp"

#include <string>
#include <string_view>

namespace civic_sentinel {

// Profiles are authored starting points. Hosts remain free to change every
// setting after loading one, which keeps the core suitable for fictional
// worlds.
enum class GameplayProfile { Arcade, Simulation, Systemic };

struct ProfileDefinition {
  GameplayProfile profile{GameplayProfile::Simulation};
  std::string id;
  std::string displayName;
  std::string intendedUse;
  Policy policy{};
  SimulationLod backgroundLod{SimulationLod::Reduced};
  bool persistentMemory{true};
  bool enableInvestigations{true};
  bool enableInstitutionalSimulation{true};
};

class ProfileCatalog {
public:
  static ProfileDefinition definition(GameplayProfile);
  static std::optional<GameplayProfile> parse(std::string_view id);
  static void apply(Simulation &, GameplayProfile);
};

} // namespace civic_sentinel
