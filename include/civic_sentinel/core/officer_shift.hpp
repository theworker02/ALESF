#pragma once
#include "civic_sentinel/core/simulation.hpp"

namespace civic_sentinel {
enum class DutyTask { Interview, Restraint, BlendIn };
enum class SkillResult {
  Invalid,
  Continue,
  Passed,
  Missed,
  Expired,
  Interrupted
};
struct DutyPrompt {
  unsigned symbol{}, step{}, count{};
  Tick opens{}, closes{};
};
struct ShiftOptions {
  unsigned rounds = 4;
  Tick spacing = 12, window = 3;
  bool untimed = false;
  std::uint64_t seed = 1;
};
// Construct only for a host-authorized player. Never accept client-supplied
// observation facts, clock values or challenge seeds on a server.
class OfficerShift {
  Simulation &city_;
  EntityId officer_, incident_, subject_;
  ShiftOptions config_;
  DutyTask task_{};
  std::optional<DutyPrompt> prompt_;
  Tick last_{}, deadline_{};
  std::uint64_t sequence_;
  bool passed_{};
  bool eligible(Tick) const;
  void roll(unsigned step, Tick start);
  bool consume(DutyTask, Tick);
  SkillResult miss(SkillResult);

public:
  OfficerShift(Simulation &, EntityId, ShiftOptions = {});
  OfficerShift(const OfficerShift &) = delete;
  bool onDuty() const;
  bool begin(DutyTask, const EntityId &incident, const EntityId &subject, Tick);
  auto prompt() const { return prompt_; }
  SkillResult press(unsigned symbol, Tick);
  SkillResult poll(Tick);
  double suspicion(const EntityId &observer) const;
  bool contact(const EntityId &incident, const ConductReport &facts);
  bool detain(Tick);
  std::optional<VisitOutcome> interview(const WitnessContact &, Tick);
  bool blendIn(Tick);
  void interrupt();
};
} // namespace civic_sentinel
