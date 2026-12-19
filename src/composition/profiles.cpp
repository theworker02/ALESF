#include "civic_sentinel/profiles.hpp"

#include <algorithm>
#include <cctype>

namespace civic_sentinel {
namespace {
std::string normalized(std::string_view input) {
  std::string result(input);
  std::transform(
      result.begin(), result.end(), result.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return result;
}
} // namespace

ProfileDefinition ProfileCatalog::definition(GameplayProfile profile) {
  switch (profile) {
  case GameplayProfile::Arcade:
    return {profile,
            "arcade",
            "Arcade",
            "Fast, readable encounter loops.",
            {.reasonableSuspicion = .25,
             .probableCause = .55,
             .confidenceDecayPerTick = .004},
            SimulationLod::Abstract,
            false,
            false,
            false};
  case GameplayProfile::Systemic:
    return {profile,
            "systemic",
            "Full systemic",
            "Persistent metropolitan worlds.",
            {.reasonableSuspicion = .42,
             .probableCause = .78,
             .confidenceDecayPerTick = .0005},
            SimulationLod::Statistical,
            true,
            true,
            true};
  case GameplayProfile::Simulation:
  default:
    return {GameplayProfile::Simulation,
            "simulation",
            "Simulation",
            "Detailed patrol and public-safety games.",
            {.reasonableSuspicion = .35,
             .probableCause = .7,
             .confidenceDecayPerTick = .001},
            SimulationLod::Reduced,
            true,
            true,
            true};
  }
}

std::optional<GameplayProfile> ProfileCatalog::parse(std::string_view id) {
  const auto value = normalized(id);
  if (value == "arcade")
    return GameplayProfile::Arcade;
  if (value == "simulation" || value == "sim")
    return GameplayProfile::Simulation;
  if (value == "systemic" || value == "full-systemic")
    return GameplayProfile::Systemic;
  return std::nullopt;
}

void ProfileCatalog::apply(Simulation &simulation, GameplayProfile profile) {
  simulation.setPolicy(definition(profile).policy);
}
} // namespace civic_sentinel
