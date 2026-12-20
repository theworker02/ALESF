#include "civic_sentinel/core/simulation.hpp"
#include <limits>
namespace civic_sentinel {
Tick Simulation::advanceThrough(Tick cursor, Tick through, std::size_t budget) {
  while (cursor < through && budget) {
    tick(++cursor);
    --budget;
  }
  return cursor;
}
bool Simulation::setConditions(const EntityId &actor, FieldConditions env,
                               std::optional<Tick> base, Tick now) {
  if (!o_.contains(actor) ||
      !(env.visibility >= 0 && env.visibility <= 1 && env.daylight >= 0 &&
        env.daylight <= 1 && env.travelMultiplier >= 1 &&
        std::isfinite(env.travelMultiplier)))
    return false;
  auto &u = o_.at(actor);
  if (base) {
    if (!u.response || *base < now)
      return false;
    const auto remaining =
        std::ceil(double(*base - now) * env.travelMultiplier);
    if (remaining >= double(std::numeric_limits<Tick>::max() - now) ||
        !updateEta(u.response->incidentId, actor,
                   now + static_cast<Tick>(remaining), now))
      return false;
  }
  u.conditions = env;
  return true;
}
bool Simulation::updateStress(const EntityId &actor, double stimulus,
                              double recovery, Tick now) {
  if (!o_.contains(actor) ||
      !(stimulus >= 0 && stimulus <= 1 && recovery >= 0 && recovery <= 1))
    return false;
  auto &u = o_.at(actor);
  if (now < u.stressAt)
    return false;
  if (u.state == UnitState::OnBreak && u.patrol) {
    auto start = std::max(u.patrol->restSince, u.stressAt),
         end = std::min(now, u.patrol->breakUntil);
    if (end > start)
      u.stress = std::max(0., u.stress - recovery * double(end - start));
  }
  u.stress = std::min(1., u.stress + stimulus);
  u.stressAt = now;
  return true;
}
void Simulation::retainEvents(std::size_t limit) {
  historyLimit_ = limit;
  while (journal_.size() > limit)
    journal_.pop_front();
}
EventReplay Simulation::replayAfter(
    std::uint64_t cursor,
    const std::function<bool(const SimulationEvent &)> &permit) const {
  EventReplay out{cursor_};
  if (cursor > cursor_ || cursor_ - cursor > journal_.size()) {
    out.gap = true;
    return out;
  }
  if (permit)
    for (const auto &event : journal_)
      if (event.sequence > cursor && permit(event))
        out.events.push_back(event);
  return out;
}
bool Simulation::movementFailed(const EntityId &call, const EntityId &actor,
                                std::uint64_t generation,
                                MovementFailure failure, Tick now,
                                unsigned limit) {
  if (!o_.contains(actor) || failure < MovementFailure::Blocked ||
      failure > MovementFailure::Injured)
    return false;
  auto &u = o_.at(actor);
  if (!u.response || u.response->incidentId != call ||
      u.response->offerDeadline ||
      u.response->phase == ResponsePhase::OnScene ||
      u.response->updatedAt > now || u.movementGeneration != generation ||
      !u.pursuitIncident.empty() || !u.distressId.empty() ||
      !u.awaitingRecovery.empty())
    return false;
  auto &c = i_.at(call);
  if (c.follow || !c.flights.empty())
    return false;
  ++u.movementGeneration;
  if (failure == MovementFailure::Blocked &&
      u.response->replans < std::min(8u, limit)) {
    ++u.response->replans;
    u.response->eta.reset();
    u.response->updatedAt = now;
    if (now >= u.response->blockedUntil) {
      u.response->blockedUntil = 0;
      u.response->phase = ResponsePhase::EnRoute;
    }
    emit({SimulationEventKind::ReplanRequested, now, call, actor,
          "request alternate route"});
    return true;
  }
  u.unavailableFor = call;
  u.unavailableSince = now;
  u.state = UnitState::OutOfService;
  u.response.reset();
  std::erase(c.assignedOfficerIds, actor);
  if (c.assignedOfficerIds.empty())
    c.state = IncidentState::Reported;
  emit({SimulationEventKind::ReplacementRequested, now, call, actor,
        failure == MovementFailure::Injured      ? "limited mobility"
        : failure == MovementFailure::TargetGone ? "target unavailable"
                                                 : "route exhausted"});
  return true;
}
bool Simulation::restoreMobility(const EntityId &actor, const EntityId &call,
                                 Tick now) {
  if (!o_.contains(actor) || call.empty() || !i_.contains(call) ||
      i_.at(call).reportedAt > now)
    return false;
  auto &u = o_.at(actor);
  if (u.unavailableSince > now || u.unavailableFor != call ||
      u.state != UnitState::OutOfService || u.restricted() ||
      !u.awaitingRecovery.empty())
    return false;
  u.unavailableFor.clear();
  u.unavailableSince = 0;
  u.state = UnitState::Available;
  return true;
}
bool Simulation::writeDraft(const EntityId &actor, const EntityId &id,
                            EntityId body, Tick now) {
  if (!o_.contains(actor) || !i_.contains(id) || i_.at(id).reportedAt > now ||
      body.size() > 8192 || body.find_first_not_of(" \t\r\n") == body.npos ||
      i_.at(id).state == IncidentState::Resolved)
    return false;
  auto &u = o_.at(actor);
  if (u.restricted() || u.state != UnitState::Available ||
      !u.pursuitIncident.empty() || !u.distressId.empty() ||
      a_.at(u.agencyId).service != Service::Police)
    return false;
  if (u.draft && u.draft->state == DraftState::Archived &&
      u.draft->updated <= now) {
    u.archivedDrafts.push_back(*u.draft);
    u.draft.reset();
  }
  if (u.draft &&
      (u.draft->incident != id || u.draft->state != DraftState::Editing ||
       u.draft->updated > now))
    return false;
  u.draft =
      ReportDraft{id, std::move(body), now, DraftState::Editing,
                  u.draft ? u.draft->generation + 1
                          : (u.archivedDrafts.empty()
                                 ? 1
                                 : u.archivedDrafts.back().generation + 1)};
  return true;
}
bool Simulation::resumeDraft(const EntityId &actor, Tick now) {
  if (!o_.contains(actor))
    return false;
  auto &u = o_.at(actor);
  if (!u.draft || u.restricted() || u.state != UnitState::Available ||
      u.draft->state != DraftState::Paused || u.draft->updated > now)
    return false;
  auto &d = *u.draft;
  const auto &c = i_.at(d.incident);
  if (now < c.resolvedAt)
    return false;
  d.updated = now;
  if (c.state == IncidentState::Resolved) {
    d.state = DraftState::Archived;
    emit({SimulationEventKind::DraftArchived, now, d.incident, actor,
          "incident closed"});
  } else
    d.state = DraftState::Editing;
  return true;
}
} // namespace civic_sentinel
