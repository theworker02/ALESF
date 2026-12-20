#include "civic_sentinel/core/officer_shift.hpp"
#include <limits>
namespace civic_sentinel {
OfficerShift::OfficerShift(Simulation &s, EntityId id, ShiftOptions config)
    : city_(s), officer_(std::move(id)), config_(config),
      sequence_(config.seed) {}
bool OfficerShift::onDuty() const {
  const auto it = city_.o_.find(officer_);
  if (it == city_.o_.end())
    return false;
  const auto &u = it->second;
  return city_.a_.at(u.agencyId).service == Service::Police &&
         !u.restricted() && u.state != UnitState::OffDuty &&
         u.state != UnitState::Preparing && u.state != UnitState::OnBreak &&
         !city_.attendingCourt(officer_) &&
         u.state != UnitState::OutOfService && u.distressId.empty() &&
         u.pursuitIncident.empty();
}
bool OfficerShift::eligible(Tick now) const {
  if (!onDuty() || now < last_)
    return false;
  const auto &u = city_.o_.at(officer_);
  if (task_ == DutyTask::BlendIn) {
    auto it = city_.identity_.find(officer_);
    return it != city_.identity_.end() && it->second.undercoverAuthorized &&
           it->second.credentialsValid &&
           it->second.actualAgencyId == u.agencyId && !subject_.empty() &&
           subject_ != officer_ && incident_.empty() &&
           u.state == UnitState::Available && suspicion(subject_) < 1.;
  }
  if (!u.response || u.response->incidentId != incident_ ||
      u.response->updatedAt > now ||
      u.response->phase != ResponsePhase::OnScene)
    return false;
  if (task_ == DutyTask::Interview) {
    const auto &v = city_.i_.at(incident_).visit;
    return v && v->witness == subject_ && v->outcome == VisitOutcome::Pending;
  }
  auto it = city_.c_.find(subject_);
  return task_ == DutyTask::Restraint && it != city_.c_.end() &&
         it->second.officerId == officer_ &&
         it->second.incidentId == incident_ &&
         it->second.state == CustodyState::Surrendered &&
         it->second.updatedAt <= now;
}
void OfficerShift::roll(unsigned step, Tick start) {
  // Reproducible even when the standard library's RNG implementation differs.
  sequence_ = sequence_ * 6364136223846793005ULL + 1442695040888963407ULL;
  auto wait =
      config_.spacing / 2 + (sequence_ >> 32) % (config_.spacing / 2 + 1);
  prompt_ = DutyPrompt{static_cast<unsigned>(sequence_ >> 62), step,
                       config_.rounds, config_.untimed ? start : start + wait,
                       config_.untimed ? std::numeric_limits<Tick>::max()
                                       : start + wait + config_.window - 1};
}
bool OfficerShift::begin(DutyTask task, const EntityId &id,
                         const EntityId &person, Tick now) {
  if (prompt_ || passed_ || !config_.rounds || config_.rounds > 16 ||
      config_.spacing < 2 || config_.spacing > 1000000 || !config_.window ||
      config_.window >= config_.spacing || now < last_ ||
      now > std::numeric_limits<Tick>::max() -
                (config_.rounds + 1) * 2 * config_.spacing)
    return false;
  task_ = task;
  incident_ = id;
  subject_ = person;
  if (!eligible(now))
    return false;
  last_ = now;
  roll(1, now);
  return true;
}
void OfficerShift::interrupt() {
  prompt_.reset();
  passed_ = false;
}
SkillResult OfficerShift::miss(SkillResult result) {
  interrupt();
  if (task_ == DutyTask::BlendIn) {
    auto &level = city_.o_.at(officer_).coverSuspicion[subject_];
    level = std::min(1., level + .5);
    if (level >= 1.)
      city_.emit({SimulationEventKind::IdentityChallenged, last_, subject_,
                  officer_, "Cover questioned"});
  }
  return result;
}
SkillResult OfficerShift::poll(Tick now) {
  if (now < last_ || (!prompt_ && !passed_))
    return SkillResult::Invalid;
  last_ = now;
  if (!eligible(now)) {
    interrupt();
    return SkillResult::Interrupted;
  }
  if (passed_) {
    if (now <= deadline_)
      return SkillResult::Passed;
    interrupt();
    return SkillResult::Expired;
  }
  if (now > prompt_->closes)
    return miss(SkillResult::Expired);
  return SkillResult::Continue;
}
SkillResult OfficerShift::press(unsigned symbol, Tick now) {
  if (symbol > 3 || !prompt_)
    return SkillResult::Invalid;
  auto status = poll(now);
  if (status != SkillResult::Continue)
    return status;
  if (now < prompt_->opens || symbol != prompt_->symbol)
    return miss(SkillResult::Missed);
  if (prompt_->step == config_.rounds) {
    prompt_.reset();
    passed_ = true;
    deadline_ = config_.untimed ? std::numeric_limits<Tick>::max()
                                : now + config_.spacing;
    return SkillResult::Passed;
  }
  roll(prompt_->step + 1, now);
  return SkillResult::Continue;
}
double OfficerShift::suspicion(const EntityId &id) const {
  if (!city_.o_.contains(officer_))
    return 0.;
  const auto &levels = city_.o_.at(officer_).coverSuspicion;
  auto it = levels.find(id);
  return it == levels.end() ? 0. : it->second;
}
bool OfficerShift::consume(DutyTask task, Tick now) {
  if (task_ != task || poll(now) != SkillResult::Passed)
    return false;
  interrupt();
  return true;
}
bool OfficerShift::contact(const EntityId &id, const ConductReport &r) {
  return onDuty() && !passed_ && !prompt_ && r.at >= last_ &&
         r.officerId == officer_ && city_.beginReviewedCustody(id, r);
}
bool OfficerShift::detain(Tick now) {
  return consume(DutyTask::Restraint, now) &&
         city_.transitionCustody(subject_, CustodyState::Detained, now);
}
std::optional<VisitOutcome> OfficerShift::interview(const WitnessContact &c,
                                                    Tick now) {
  if (!consume(DutyTask::Interview, now))
    return std::nullopt;
  return city_.interviewWitness(incident_, officer_, c, now);
}
bool OfficerShift::blendIn(Tick now) {
  if (!consume(DutyTask::BlendIn, now))
    return false;
  auto &level = city_.o_.at(officer_).coverSuspicion[subject_];
  level = std::max(0., level - .25);
  return true;
}
} // namespace civic_sentinel
