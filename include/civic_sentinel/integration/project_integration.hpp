#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace civic_sentinel {

enum class EngineKind { Unreal, Unity, Godot, Unknown };
enum class IntegrationAction {
  InstallPlugin,
  CopyRuntime,
  RegisterPackage,
  ConfigureProject
};

struct ProjectDescriptor {
  EngineKind engine{EngineKind::Unknown};
  std::filesystem::path root;
  std::string projectName;
};

struct IntegrationStep {
  IntegrationAction action{};
  std::filesystem::path relativeTarget;
  std::string description;
};

struct IntegrationPlan {
  ProjectDescriptor project;
  std::vector<IntegrationStep> steps;
};

// Read-only project inspection. It never edits a detected game project.
class ProjectIntegration {
public:
  static std::optional<ProjectDescriptor>
  inspect(const std::filesystem::path &root);
  static std::optional<IntegrationPlan> plan(const std::filesystem::path &root);
  static std::string engineName(EngineKind engine);
};

// Hosts own file changes and must obtain their own user approval before apply.
class IIntegrationWriter {
public:
  virtual ~IIntegrationWriter() = default;
  virtual bool apply(const IntegrationStep &step) = 0;
};

bool applyIntegrationPlan(const IntegrationPlan &plan,
                          IIntegrationWriter &writer);

} // namespace civic_sentinel
