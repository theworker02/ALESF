#include "civic_sentinel/runtime.hpp"
#include <algorithm>
namespace civic_sentinel {
bool ActionRuntime::submitTravel(const Simulation &city,const EntityId &actor,ActionSequence s) {
  if(!city.officers().contains(actor))return false;
  const auto generation=city.officers().at(actor).movementGeneration;
  auto valid=[&city,actor,generation]{
    if(!city.officers().contains(actor))return false;
    const auto &u=city.officers().at(actor);
    return u.movementGeneration==generation && u.response && !u.response->offerDeadline &&
           u.response->phase==ResponsePhase::EnRoute && !u.restricted() &&
           u.response->locationVersion==city.incidents().at(u.response->incidentId).locationVersion;
  };
  const auto id=s.id;
  if(!valid() || std::any_of(s.steps.begin(),s.steps.end(),[&](const auto &a){
       return a.actorId!=actor||(a.kind!=ActionKind::Locomotion && a.kind!=ActionKind::VehicleControl);
     }) || !submit(std::move(s)))return false;
  guards_[id]=std::move(valid);
  return true;
}
bool ActionRuntime::submitPaperwork(const Simulation &city,const EntityId &actor,ActionSequence s) {
  if(!city.officers().contains(actor)||!city.officers().at(actor).draft)return false;
  const auto generation=city.officers().at(actor).draft->generation;
  auto valid=[&city,actor,generation]{
    if(!city.officers().contains(actor))return false;
    const auto &u=city.officers().at(actor);
    return u.state==UnitState::Available && !u.restricted() && u.draft &&
           u.draft->generation==generation && u.draft->state==DraftState::Editing &&
           city.incidents().at(u.draft->incident).state!=IncidentState::Resolved;
  };
  const auto id=s.id;
  if(!valid() || std::any_of(s.steps.begin(),s.steps.end(),[&](const auto &a){
       return a.actorId!=actor;
     }) || !submit(std::move(s)))return false;
  guards_[id]=std::move(valid);
  return true;
}
bool ActionRuntime::submitContact(const Simulation &city, const EntityId &officer,
                                   std::uint64_t generation, ActionSequence s) {
  auto valid = [&city, officer, generation] {
    auto it = city.officers().find(officer);
    return it != city.officers().end() && it->second.pedestrian &&
           it->second.contactGeneration == generation && it->second.distressId.empty();
  };
  auto id = s.id;
  if (!valid() || std::any_of(s.steps.begin(), s.steps.end(),
      [&](const auto &a) { return a.actorId != officer; }) || !submit(std::move(s)))
    return false;
  guards_[id] = std::move(valid);
  return true;
}
bool ActionRuntime::submitPursuit(const Simulation &city, const EntityId &officer,
                                  ActionSequence s) {
  const auto it = city.officers().find(officer);
  if (it == city.officers().end() || it->second.pursuitIncident.empty() ||
      std::any_of(s.steps.begin(), s.steps.end(),
                  [&](const auto &a) { return a.actorId != officer; }))
    return false;
  auto id = s.id;
  if (!submit(std::move(s))) return false;
  guards_[id] = [&city, officer, generation = it->second.pursuitGeneration] {
    const auto unit = city.officers().find(officer);
    return unit != city.officers().end() && !unit->second.restricted() &&
           !unit->second.pursuitIncident.empty() &&
           unit->second.pursuitGeneration == generation;
  };
  return true;
}

bool ActionRuntime::submitAttackResponse(const Simulation &city, const EntityId &encounter,
                                         ActionSequence s) {
  auto it = city.apprehensions().find(encounter);
  if (it == city.apprehensions().end() || !it->second.activeAttack ||
      std::any_of(s.steps.begin(), s.steps.end(),
                  [&](const auto &a) { return a.actorId != it->second.officerId; }))
    return false;
  auto id = s.id;
  if (!submit(std::move(s))) return false;
  guards_[id] = [&city, encounter, generation = it->second.attackGeneration] {
    auto current = city.apprehensions().find(encounter);
    return current != city.apprehensions().end() && current->second.activeAttack &&
           current->second.attackGeneration == generation &&
           !city.officers().at(current->second.officerId).restricted();
  };
  return true;
}

bool ActionRuntime::stillAuthorized(const EntityId &id) {
  auto guard = guards_.find(id);
  if (guard == guards_.end() || guard->second()) return true;
  cancel(id);
  return false;
}

bool ActionRuntime::submit(ActionSequence s) {
  if (s.id.empty() || s.steps.empty() || sequences_.contains(s.id) ||
      s.status != ActionStatus::Pending || s.nextStep || s.attempt || s.startedAt)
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
  return update(clock_);
}
bool ActionRuntime::update(Tick now) {
  if (now < clock_)
    return false;
  clock_ = now;
  std::vector<EntityId> revoked;
  for (const auto &[id, valid] : guards_)
    if (!valid()) revoked.push_back(id);
  std::sort(revoked.begin(), revoked.end());
  for (const auto &id : revoked) cancel(id);
  bool started = false;
  std::vector<EntityId> pending, expired;
  for (const auto &[id, s] : sequences_) {
    if (s.status == ActionStatus::Running) {
      const Tick limit = s.steps[s.nextStep].timeout;
      if (limit && now - s.startedAt >= limit)
        expired.push_back(id);
    } else if (s.status == ActionStatus::Pending)
      pending.push_back(id);
  }
  std::sort(expired.begin(), expired.end());
  std::sort(pending.begin(), pending.end());
  for (const auto &id : expired) {
    auto &s = sequences_.at(id);
    if (s.status != ActionStatus::Running)
      continue;
    ExecutionRequest r{id, s.nextStep, s.steps[s.nextStep], s.attempt};
    s.status = ActionStatus::Failed;
    guards_.erase(id);
    release(s, r.action);
    adapter_.cancel(r);
  }
  for (const auto &id : pending) {
    auto &s = sequences_.at(id);
    if (s.status != ActionStatus::Pending || !stillAuthorized(id))
      continue;
    const auto &a = s.steps[s.nextStep];
    if (!reserve(s, a))
      continue;
    s.attempt = ++serial_;
    s.startedAt = now;
    ExecutionRequest r{id, s.nextStep, a, s.attempt};
    s.status = ActionStatus::Running;
    if (!adapter_.begin(r)) {
      if (s.status == ActionStatus::Running && s.attempt == r.attempt) {
        release(s, a);
        guards_.erase(id);
        s.status = ActionStatus::Failed;
      }
      continue;
    }
    started = true;
  }
  return started;
}
bool ActionRuntime::reportCompletion(std::string_view id, bool ok) {
  auto it = sequences_.find(std::string(id));
  if (it == sequences_.end() || it->second.nextStep != 0)
    return false;
  return reportCompletion({it->first, 0, it->second.steps.front(), it->second.attempt}, ok);
}
bool ActionRuntime::reportCompletion(const ExecutionRequest &r, bool ok) {
  auto it = sequences_.find(r.sequenceId);
  if (it == sequences_.end() || it->second.status != ActionStatus::Running ||
      it->second.nextStep != r.stepIndex || it->second.attempt != r.attempt ||
      !stillAuthorized(r.sequenceId))
    return false;
  auto &s = it->second;
  release(s, s.steps[s.nextStep]);
  if (!ok) {
    guards_.erase(s.id);
    s.status = ActionStatus::Failed;
    return true;
  }
  ++s.nextStep;
  if (s.nextStep == s.steps.size()) guards_.erase(s.id);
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
  guards_.erase(s.id);
  if (s.status == ActionStatus::Running) {
    ExecutionRequest r{s.id, s.nextStep, s.steps[s.nextStep], s.attempt};
    s.status = ActionStatus::Cancelled;
    release(s, r.action);
    adapter_.cancel(r);
    return true;
  }
  s.status = ActionStatus::Cancelled;
  return true;
}
const ActionSequence *ActionRuntime::find(std::string_view id) const {
  auto it = sequences_.find(std::string(id));
  return it == sequences_.end() ? nullptr : &it->second;
}
} // namespace civic_sentinel
