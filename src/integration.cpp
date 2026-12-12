#include "civic_sentinel/integration.hpp"

namespace civic_sentinel {

std::string ProjectIntegration::engineName(EngineKind engine) {
  switch (engine) {
  case EngineKind::Unreal:
    return "Unreal Engine";
  case EngineKind::Unity:
    return "Unity";
  case EngineKind::Godot:
    return "Godot";
  default:
    return "Unknown";
  }
}

std::optional<ProjectDescriptor>
ProjectIntegration::inspect(const std::filesystem::path &root) {
  std::error_code error;
  if (!std::filesystem::is_directory(root, error))
    return std::nullopt;
  if (std::filesystem::exists(root / "project.godot", error))
    return ProjectDescriptor{EngineKind::Godot, root, root.filename().string()};
  if (std::filesystem::exists(root / "Assets", error) &&
      std::filesystem::exists(root / "ProjectSettings", error))
    return ProjectDescriptor{EngineKind::Unity, root, root.filename().string()};
  for (const auto &item : std::filesystem::directory_iterator(root, error))
    if (item.path().extension() == ".uproject")
      return ProjectDescriptor{EngineKind::Unreal, root,
                               item.path().stem().string()};
  return std::nullopt;
}

std::optional<IntegrationPlan>
ProjectIntegration::plan(const std::filesystem::path &root) {
  auto project = inspect(root);
  if (!project)
    return std::nullopt;
  IntegrationPlan result{*project, {}};
  switch (project->engine) {
  case EngineKind::Unreal:
    result.steps = {{IntegrationAction::InstallPlugin, "Plugins/CivicSentinel",
                     "Install the CivicSentinel Unreal plugin"},
                    {IntegrationAction::ConfigureProject,
                     project->projectName + ".uproject",
                     "Register the plugin for this project"}};
    break;
  case EngineKind::Unity:
    result.steps = {{IntegrationAction::CopyRuntime, "Assets/CivicSentinel",
                     "Install the Unity runtime bridge"},
                    {IntegrationAction::RegisterPackage,
                     "Packages/manifest.json",
                     "Register the CivicSentinel package"}};
    break;
  case EngineKind::Godot:
    result.steps = {{IntegrationAction::CopyRuntime, "addons/civic_sentinel",
                     "Install the Godot GDExtension bridge"},
                    {IntegrationAction::ConfigureProject, "project.godot",
                     "Register the CivicSentinel plugin"}};
    break;
  default:
    break;
  }
  return result;
}

bool applyIntegrationPlan(const IntegrationPlan &plan,
                          IIntegrationWriter &writer) {
  for (const auto &step : plan.steps)
    if (!writer.apply(step))
      return false;
  return true;
}

} // namespace civic_sentinel
