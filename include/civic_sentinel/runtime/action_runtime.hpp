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
  Tick timeout{};
};
struct ActionSequence {
  EntityId id;
  std::vector<ActionDefinition> steps;
  ActionStatus status{ActionStatus::Pending};
  std::size_t nextStep{};
  Tick startedAt{};
  std::uint64_t attempt{};
};
struct ExecutionRequest {
  EntityId sequenceId;
  std::size_t stepIndex{};
  ActionDefinition action;
  std::uint64_t attempt{};
};
class IExecutionAdapter {
public:
  virtual ~IExecutionAdapter() = default;
  virtual bool begin(const ExecutionRequest &) = 0;
  virtual void cancel(const ExecutionRequest &) = 0;
};
class ActionRuntime {
  IExecutionAdapter &adapter_;
  Tick clock_{};
  std::uint64_t serial_{};
  std::unordered_map<EntityId, ActionSequence> sequences_;
  std::unordered_map<EntityId, EntityId> reservations_;
  std::unordered_map<EntityId, std::function<bool()>> guards_;
  bool stillAuthorized(const EntityId &);
  bool reserve(const ActionSequence &, const ActionDefinition &);
  void release(const ActionSequence &, const ActionDefinition &);

public:
  explicit ActionRuntime(IExecutionAdapter &a) : adapter_(a) {}
  bool submit(ActionSequence);
  bool submitTravel(const Simulation &, const EntityId &officer, ActionSequence);
  bool submitPaperwork(const Simulation &, const EntityId &officer, ActionSequence);
  // The simulation must outlive this runtime. Recreate the runtime on world reload.
  bool submitPursuit(const Simulation &, const EntityId &officer, ActionSequence);
  bool submitAttackResponse(const Simulation &, const EntityId &encounter, ActionSequence);
  bool submitContact(const Simulation &, const EntityId &, std::uint64_t, ActionSequence);
  bool update();
  bool update(Tick now);
  bool reportCompletion(const ExecutionRequest &, bool);
  // Compatibility for step zero only. Later callbacks must echo the request.
  bool reportCompletion(std::string_view, bool);
  bool cancel(std::string_view);
  const ActionSequence *find(std::string_view) const;
};
} // namespace civic_sentinel
