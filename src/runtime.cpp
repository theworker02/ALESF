#include "civic_sentinel/runtime.hpp"
namespace civic_sentinel {
bool ActionRuntime::submit(ActionSequence s) {
  if (s.id.empty() || s.steps.empty() || sequences_.contains(s.id))
    return false;
  for (auto &x : s.steps)
    if (x.actorId.empty() || x.assetKey.empty())
      return false;
  sequences_.emplace(s.id, std::move(s));
  return true;
}
bool ActionRuntime::reserve(const ActionSequence &s,
                            const ActionDefinition &a) {
  if (!a.exclusiveResource || a.resourceId.empty())
    return true;
  auto [it, inserted] = reservations_.emplace(a.resourceId, s.id);
  return inserted || it->second == s.id;
}
void ActionRuntime::release(const ActionSequence &s,
                            const ActionDefinition &a) {
  if (a.exclusiveResource && !a.resourceId.empty()) {
    auto it = reservations_.find(a.resourceId);
    if (it != reservations_.end() && it->second == s.id)
      reservations_.erase(it);
  }
}
bool ActionRuntime::update() {
  bool started = false;
  for (auto &[id, s] : sequences_) {
    if (s.status != ActionStatus::Pending || s.nextStep >= s.steps.size())
      continue;
    const auto &a = s.steps[s.nextStep];
    if (!reserve(s, a))
      continue;
    ExecutionRequest r{id, s.nextStep, a};
    if (!adapter_.begin(r)) {
      release(s, a);
      s.status = ActionStatus::Failed;
      continue;
    }
    s.status = ActionStatus::Running;
    started = true;
  }
  return started;
}
bool ActionRuntime::reportCompletion(std::string_view id, bool ok) {
  auto it = sequences_.find(std::string(id));
  if (it == sequences_.end() || it->second.status != ActionStatus::Running)
    return false;
  auto &s = it->second;
  release(s, s.steps[s.nextStep]);
  if (!ok) {
    s.status = ActionStatus::Failed;
    return true;
  }
  ++s.nextStep;
  s.status = s.nextStep == s.steps.size() ? ActionStatus::Completed
                                          : ActionStatus::Pending;
  return true;
}
bool ActionRuntime::cancel(std::string_view id) {
  auto it = sequences_.find(std::string(id));
  if (it == sequences_.end() || it->second.status == ActionStatus::Completed ||
      it->second.status == ActionStatus::Cancelled)
    return false;
  auto &s = it->second;
  if (s.status == ActionStatus::Running) {
    ExecutionRequest r{s.id, s.nextStep, s.steps[s.nextStep]};
    adapter_.cancel(r);
    release(s, r.action);
  }
  s.status = ActionStatus::Cancelled;
  return true;
}
const ActionSequence *ActionRuntime::find(std::string_view id) const {
  auto it = sequences_.find(std::string(id));
  return it == sequences_.end() ? nullptr : &it->second;
}
} // namespace civic_sentinel
