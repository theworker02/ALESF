#include "civic_sentinel/core/simulation.hpp"
#include <limits>
#include <unordered_set>

namespace civic_sentinel {
namespace {
const ConductReferral *finding(const std::vector<ConductReferral> &records,
                               const EntityId &id) {
  if (id.empty())
    return nullptr;
  for (const auto &r : records)
    if (r.caseId == id && (r.stage == ReviewStage::Corroborated ||
                           r.stage == ReviewStage::Inconclusive))
      return &r;
  return nullptr;
}
bool conflicted(const ConductReferral &r, const EntityId &id) {
  return id == r.officerId || id == r.investigatorId ||
         (r.stopSource && (id == r.civilianId || id == r.supervisorId)) ||
         std::any_of(r.witnesses.begin(), r.witnesses.end(),
                     [&](const auto &w) { return w.officerId == id; });
}
PoliceRank lower(PoliceRank rank) {
  return rank == PoliceRank::Trainee
             ? rank
             : static_cast<PoliceRank>(static_cast<int>(rank) - 1);
}
DisciplineAction penalty(const DisciplinePolicy &policy, unsigned prior,
                         PoliceRank rank) {
  if (prior + 1 >= policy.terminateAt)
    return DisciplineAction::Termination;
  if (prior + 1 >= policy.demoteAt && rank != PoliceRank::Trainee)
    return DisciplineAction::Demotion;
  return DisciplineAction::Suspension;
}
} // namespace

bool Simulation::layOffOfficer(const EntityId &id, const EntityId &commander,
                               LayoffReason reason, Tick now) {
  if (!o_.contains(id) || !o_.contains(commander) ||
      reason < LayoffReason::FundingCut || reason > LayoffReason::ReducedWork)
    return false;
  auto &u = o_.at(id);
  const auto &chief = o_.at(commander);
  if (chief.agencyId != u.agencyId || a_.at(u.agencyId).service != Service::Police ||
      chief.rank < PoliceRank::Captain || chief.rank <= u.rank ||
      chief.state != UnitState::Available || chief.restricted() || cameraNeeded(chief) ||
      !chief.distressId.empty() || u.restricted() || !canStandDown(u, now) ||
      (!u.layoffs.empty() && u.layoffs.back().recalledAt > now))
    return false;
  for (const auto &d : u.discipline)
    if (d.appeal == AppealStatus::Pending || d.resolvedAt > now)
      return false;
  standDown(u, now);
  u.layoffs.push_back({commander, reason, now});
  emit({SimulationEventKind::OfficerLaidOff, now, id, commander, "Staff reduction"});
  return true;
}

bool Simulation::recallOfficer(const EntityId &id, const EntityId &commander, Tick now) {
  if (!o_.contains(id) || !o_.contains(commander)) return false;
  auto &u = o_.at(id);
  const auto &chief = o_.at(commander);
  if (!u.laidOff() || u.terminated || u.suspendedUntil || u.inCustody ||
      u.layoffs.back().effectiveAt > now || chief.agencyId != u.agencyId ||
      chief.rank < PoliceRank::Captain || chief.rank <= u.rank ||
      chief.state != UnitState::Available || chief.restricted() ||
      !chief.distressId.empty() || cameraNeeded(chief))
    return false;
  u.layoffs.back().recalledBy = commander;
  u.layoffs.back().recalledAt = now;
  restoreDuty(u);
  emit({SimulationEventKind::OfficerRecalled, now, id, commander, "Staff recall"});
  return true;
}

bool Simulation::canStandDown(const Officer &u, Tick now) const {
  if ((u.state != UnitState::Available && u.state != UnitState::OffDuty) ||
      !u.distressId.empty() || !u.pursuitIncident.empty() || u.response || u.recordingSince > now ||
      (!u.discipline.empty() && u.discipline.back().decidedAt > now))
    return false;
  for (const auto &[_, h] : h_)
    if (h.officerId == u.id && h.state != ApprehensionState::Resolved)
      return false;
  for (const auto &[_, c] : c_)
    if (c.officerId == u.id && c.state != CustodyState::Released &&
        c.state != CustodyState::Booked)
      return false;
  return true;
}
void Simulation::standDown(Officer &u, Tick now) {
  pauseBeat(u);
  u.proposal.reset();
  if (u.state == UnitState::Available)
    u.resumeAfterRestriction = true;
  u.state = UnitState::OffDuty;
  u.activity = DutyActivity::Patrol;
  u.resumePatrolAt = 0;
  if (!u.recordingId.empty())
    stopBodyCamera(u.id, now);
}
void Simulation::restoreDuty(Officer &u) {
  if (!u.restricted() && u.resumeAfterRestriction) {
    u.state = UnitState::Available;
    u.resumeAfterRestriction = false;
  }
}

std::optional<DisciplineAction>
Simulation::decideDiscipline(const EntityId &id, const EntityId &commander,
                             bool sustain, Tick now) {
  return applyDiscipline(id, commander, sustain, now, {});
}

std::optional<DisciplineAction>
Simulation::applyDiscipline(const EntityId &id, const EntityId &commander,
                            bool sustain, Tick now, std::string patternReason) {
  const auto *r = finding(referrals_, id);
  if (!r || now < r->updatedAt || !o_.contains(commander) ||
      conflicted(*r, commander) ||
      (sustain && r->stage != ReviewStage::Corroborated))
    return std::nullopt;
  const auto &chief = o_.at(commander);
  auto &u = o_.at(r->officerId);
  if (!chief.canSupervise() || chief.state != UnitState::Available ||
      chief.agencyId != u.agencyId || !chief.distressId.empty() ||
      chief.rank < u.rank || u.terminated || u.suspendedUntil || u.laidOff() ||
      !canStandDown(u, now))
    return std::nullopt;
  unsigned prior = 0;
  for (const auto &d : u.discipline) {
    if (d.caseId == id || d.appeal == AppealStatus::Pending ||
        d.resolvedAt > now)
      return std::nullopt;
    if (d.action != DisciplineAction::NotSustained &&
        d.appeal != AppealStatus::Overturned)
      ++prior;
  }
  const auto &policy = a_.at(u.agencyId).policy.discipline;
  const auto action = !patternReason.empty() ? DisciplineAction::Suspension :
      sustain ? penalty(policy, prior, u.rank) : DisciplineAction::NotSustained;
  DisciplineRecord record{id, commander, action, now, 0, prior, u.rank, u.rank};
  record.patternReason = std::move(patternReason);
  record.hadSupervisorFlag = u.supervisor;
  record.wasAvailable =
      u.state == UnitState::Available || u.resumeAfterRestriction;
  const char *reason = "not sustained";
  switch (action) {
  case DisciplineAction::Suspension:
    if (policy.suspensionTicks > std::numeric_limits<Tick>::max() - now)
      return std::nullopt;
    record.suspensionUntil = u.suspendedUntil = now + policy.suspensionTicks;
    standDown(u, now);
    reason = "suspended";
    break;
  case DisciplineAction::Demotion:
    record.resultingRank = u.rank = lower(u.rank);
    u.supervisor = false;
    reason = "demoted";
    break;
  case DisciplineAction::Termination:
    u.terminated = true;
    standDown(u, now);
    u.resumeAfterRestriction = false;
    reason = "terminated";
    break;
  case DisciplineAction::NotSustained:
    break;
  }
  u.discipline.push_back(record);
  emit({SimulationEventKind::DisciplineDecided, now, id, u.id, reason});
  return action;
}

bool Simulation::fileAppeal(const EntityId &subject, const EntityId &id,
                            std::string grounds, Tick now) {
  if (!o_.contains(subject) || o_.at(subject).discipline.empty() ||
      grounds.empty() || grounds.size() > 4096)
    return false;
  auto &d = o_.at(subject).discipline.back();
  if (d.caseId != id || d.action == DisciplineAction::NotSustained ||
      d.appeal != AppealStatus::None || now < d.decidedAt)
    return false;
  d.appeal = AppealStatus::Pending;
  d.filedAt = now;
  d.grounds = std::move(grounds);
  emit({SimulationEventKind::AppealFiled, now, id, subject, "appeal pending"});
  return true;
}

bool Simulation::resolveAppeal(const EntityId &subject, const EntityId &id,
                               const EntityId &reviewer, AppealStatus result,
                               std::string ruling, Tick now) {
  const auto *r = finding(referrals_, id);
  if (!r || r->officerId != subject || !o_.contains(reviewer) ||
      conflicted(*r, reviewer) || reviewer == r->supervisorId ||
      ruling.empty() || ruling.size() > 4096 ||
      (result != AppealStatus::Upheld && result != AppealStatus::Overturned))
    return false;
  auto &u = o_.at(subject);
  const auto &judge = o_.at(reviewer);
  if (u.discipline.empty() || judge.agencyId != u.agencyId ||
      !judge.canSupervise() || judge.state != UnitState::Available ||
      !judge.distressId.empty())
    return false;
  auto &d = u.discipline.back();
  if (d.caseId != id || d.commanderId == reviewer ||
      d.appeal != AppealStatus::Pending || now <= d.filedAt)
    return false;
  if (result == AppealStatus::Overturned) {
    if (d.action == DisciplineAction::Demotion) {
      u.rank = d.previousRank;
      u.supervisor = d.hadSupervisorFlag;
    } else if (d.action == DisciplineAction::Suspension)
      u.suspendedUntil = 0;
    else if (d.action == DisciplineAction::Termination) {
      u.terminated = false;
      u.resumeAfterRestriction = d.wasAvailable;
    }
    restoreDuty(u);
  }
  d.appeal = result;
  d.resolvedAt = now;
  d.appealOfficer = reviewer;
  d.ruling = std::move(ruling);
  emit({SimulationEventKind::AppealResolved, now, id, reviewer, d.ruling});
  return true;
}

bool Simulation::eligibleForWarrant(const Incident &call,
                                    const EntityId &id) const {
  const auto *r = finding(referrals_, call.reviewCaseId);
  return r && r->stage == ReviewStage::Corroborated &&
         r->updatedAt <= call.reportedAt && call.kind == IncidentKind::Crime &&
         call.requiresPolice && !call.warrantId.empty() && !conflicted(*r, id);
}

bool Simulation::arrestOfficer(const EntityId &caseId, const EntityId &warrant,
                               const EntityId &actor, const EntityId &incident,
                               Tick now) {
  const auto *r = finding(referrals_, caseId);
  if (!r || r->stage != ReviewStage::Corroborated || r->updatedAt > now ||
      warrant.empty() || !o_.contains(actor) || conflicted(*r, actor) ||
      c_.contains(r->officerId))
    return false;
  auto &u = o_.at(r->officerId);
  const auto &arresting = o_.at(actor);
  if (!canStandDown(u, now) || !arresting.response ||
      arresting.response->incidentId != incident ||
      arresting.response->phase != ResponsePhase::OnScene ||
      arresting.response->updatedAt > now ||
      arresting.response->check.overdue ||
      arresting.response->check.since > now || !arresting.distressId.empty() ||
      a_.at(arresting.agencyId).service != Service::Police ||
      i_.at(incident).warrantId != warrant ||
      i_.at(incident).reviewCaseId != caseId ||
      i_.at(incident).state != IncidentState::Active)
    return false;
  for (const auto &[_, c] : c_)
    if (c.warrantId == warrant)
      return false;
  u.inCustody = true;
  standDown(u, now);
  ensureCamera(o_.at(actor),now);
  c_.emplace(u.id, CustodyRecord{u.id, actor, incident, CustodyState::Detained,
                                 now, warrant, caseId});
  emit({SimulationEventKind::OfficerArrested, now, caseId, u.id,
        "warrant executed"});
  return true;
}

bool Simulation::validateDiscipline() const {
  std::unordered_set<EntityId> warrants;
  for (const auto &[_, call] : i_) {
    if (call.warrantId.empty() && call.reviewCaseId.empty())
      continue;
    if (!eligibleForWarrant(call, {}) ||
        !warrants.insert(call.warrantId).second)
      return false;
    for (const auto &id : call.assignedOfficerIds)
      if (!eligibleForWarrant(call, id))
        return false;
  }
  warrants.clear();
  for (const auto &[_, a] : a_) {
    const auto &p = a.policy.discipline;
    if (!p.suspensionTicks || !p.demoteAt || p.terminateAt < p.demoteAt)
      return false;
  }
  for (const auto &[id, c] : c_) {
    if (c.warrantId.empty() && c.reviewCaseId.empty())
      continue;
    auto r = finding(referrals_, c.reviewCaseId);
    if (!r || r->stage != ReviewStage::Corroborated || r->officerId != id ||
        conflicted(*r, c.officerId) || c.updatedAt < r->updatedAt ||
        c.warrantId.empty() || !warrants.insert(c.warrantId).second ||
        i_.at(c.incidentId).warrantId != c.warrantId ||
        i_.at(c.incidentId).reviewCaseId != c.reviewCaseId ||
        a_.at(o_.at(c.officerId).agencyId).service != Service::Police ||
        (c.state != CustodyState::Detained &&
         c.state != CustodyState::Transporting &&
         c.state != CustodyState::Booked && c.state != CustodyState::Released))
      return false;
  }
  for (const auto &[id, u] : o_) {
    Tick lastRecall = 0;
    for (const auto &entry : u.layoffs) {
      if (entry.reason < LayoffReason::FundingCut || entry.reason > LayoffReason::ReducedWork ||
          entry.effectiveAt < lastRecall || !o_.contains(entry.commander) ||
          entry.commander == id || o_.at(entry.commander).agencyId != u.agencyId)
        return false;
      if (entry.recalledBy.empty()) {
        if (&entry != &u.layoffs.back() || entry.recalledAt || u.terminated || u.suspendedUntil)
          return false;
      } else if (entry.recalledAt < entry.effectiveAt || !o_.contains(entry.recalledBy) ||
                 entry.recalledBy == id || o_.at(entry.recalledBy).agencyId != u.agencyId)
        return false;
      lastRecall = entry.recalledAt;
    }
    unsigned prior = 0;
    std::unordered_set<EntityId> seen;
    bool fired = false;
    Tick last = 0;
    PoliceRank rank =
        u.discipline.empty() ? u.rank : u.discipline.front().previousRank;
    for (const auto &d : u.discipline) {
      const auto *r = finding(referrals_, d.caseId);
      if (!r || fired || r->officerId != id || !seen.insert(d.caseId).second ||
          !o_.contains(d.commanderId) ||
          o_.at(d.commanderId).agencyId != u.agencyId ||
          conflicted(*r, d.commanderId) || d.decidedAt < r->updatedAt ||
          d.decidedAt < last || d.priorSustained != prior ||
          d.previousRank != rank || rank < PoliceRank::Trainee ||
          rank > PoliceRank::Chief)
        return false;
      if (!d.patternReason.empty() &&
          (d.action != DisciplineAction::Suspension || d.patternReason.size() > 4096 ||
           d.patternReason.find_first_not_of(" \r\t\n") == std::string::npos ||
           !o_.at(d.commanderId).internalAffairs || !completedPattern(d.caseId, d.decidedAt)))
        return false;
      if (d.action != DisciplineAction::NotSustained) {
        if (r->stage != ReviewStage::Corroborated ||
            (d.patternReason.empty() && d.action !=
                penalty(a_.at(u.agencyId).policy.discipline, prior, rank)))
          return false;
        if (d.appeal != AppealStatus::Overturned)
          ++prior;
      }
      if (d.action == DisciplineAction::Demotion)
        rank = lower(rank);
      if (d.resultingRank != rank || (d.action == DisciplineAction::Suspension
                                          ? d.suspensionUntil <= d.decidedAt
                                          : d.suspensionUntil != 0))
        return false;
      fired = d.action == DisciplineAction::Termination;
      last = std::max(d.decidedAt, d.suspensionUntil);
      if (d.appeal < AppealStatus::None || d.appeal > AppealStatus::Overturned)
        return false;
      if (d.appeal != AppealStatus::None) {
        if (d.action == DisciplineAction::NotSustained || d.grounds.empty() ||
            d.filedAt < d.decidedAt)
          return false;
        if (d.appeal == AppealStatus::Pending) {
          if (&d != &u.discipline.back() || d.resolvedAt ||
              !d.appealOfficer.empty())
            return false;
        } else {
          if (d.resolvedAt <= d.filedAt || d.ruling.empty() ||
              !o_.contains(d.appealOfficer) ||
              o_.at(d.appealOfficer).agencyId != u.agencyId ||
              conflicted(*r, d.appealOfficer) ||
              d.appealOfficer == r->supervisorId ||
              d.appealOfficer == d.commanderId)
            return false;
          last = std::max(last, d.resolvedAt);
          if (d.appeal == AppealStatus::Overturned) {
            fired = false;
            rank = d.previousRank;
            last = d.resolvedAt;
          }
        }
      }
    }
    const bool held = c_.contains(id) && !c_.at(id).warrantId.empty() &&
                      c_.at(id).state != CustodyState::Released;
    if (fired != u.terminated || rank != u.rank || u.inCustody != held ||
        (u.suspendedUntil &&
         (u.discipline.empty() ||
          u.discipline.back().appeal == AppealStatus::Overturned ||
          u.discipline.back().suspensionUntil != u.suspendedUntil)) ||
        (u.restricted() && (u.state != UnitState::OffDuty ||
                            !u.recordingId.empty() || !u.distressId.empty())) ||
        (u.resumeAfterRestriction && (!u.restricted() || u.terminated)))
      return false;
  }
  return true;
}
} // namespace civic_sentinel
