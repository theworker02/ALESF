#pragma once
#include "civic_sentinel/simulation.hpp"
namespace civic_sentinel {
enum class ActionKind {
  Locomotion,
  Animation,
  Dialogue,
  VehicleControl,
  Interaction
};
enum class ActionStatus { Pending, Running, Completed, Failed, Cancelled };
struct ActionDefinition {
  ActionKind kind{ActionKind::Animation};
  EntityId actorId, resourceId;
  std::string assetKey;
  bool exclusiveResource{true};
};
struct ActionSequence {
  EntityId id;
  std::vector<ActionDefinition> steps;
  ActionStatus status{ActionStatus::Pending};
  std::size_t nextStep{};
};
struct ExecutionRequest {
  EntityId sequenceId;
  std::size_t stepIndex{};
  ActionDefinition action;
};
class IExecutionAdapter {
public:
  virtual ~IExecutionAdapter() = default;
  virtual bool begin(const ExecutionRequest &) = 0;
  virtual void cancel(const ExecutionRequest &) = 0;
};
class ActionRuntime {
  IExecutionAdapter &adapter_;
  std::unordered_map<EntityId, ActionSequence> sequences_;
  std::unordered_map<EntityId, EntityId> reservations_;
  bool reserve(const ActionSequence &, const ActionDefinition &);
  void release(const ActionSequence &, const ActionDefinition &);

public:
  explicit ActionRuntime(IExecutionAdapter &a) : adapter_(a) {}
  bool submit(ActionSequence);
  bool update();
  bool reportCompletion(std::string_view, bool);
  bool cancel(std::string_view);
  const ActionSequence *find(std::string_view) const;
};
} // namespace civic_sentinel
