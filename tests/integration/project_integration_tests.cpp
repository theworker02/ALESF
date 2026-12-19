#include "civic_sentinel/integration.hpp"
#include <cassert>
#include <fstream>
using namespace civic_sentinel;
int main() {
  auto root =
      std::filesystem::temp_directory_path() / "civic_sentinel_godot_test";
  std::filesystem::create_directories(root);
  std::ofstream(root / "project.godot") << "[application]";
  auto plan = ProjectIntegration::plan(root);
  assert(plan && plan->project.engine == EngineKind::Godot &&
         plan->steps.size() == 2);
  std::filesystem::remove_all(root);
}
