#pragma once
#include "civic_sentinel/policy/high_risk_catalog.hpp"
#include "civic_sentinel/runtime/action_runtime.hpp"
namespace civic_sentinel::high_risk {
using Slots = std::unordered_map<std::string, std::string>;
struct Utterance {
  std::string text;
  Voice voice;
  Audio route;
  std::uint64_t startsMs{}, endsMs{}, readyMs{};
};
using SpeechProvider =
    std::function<std::vector<float>(std::string_view, Voice, unsigned)>;
// Worker-side synthesis. Returns a one-shot provider for an identical request.
SpeechProvider preRender(State, const Slots &, double stress, unsigned rate,
                         const SpeechProvider &);
struct Speech {
  Utterance line;
  unsigned sampleRate{};
  std::vector<float> pcm;
  std::vector<float> localPcm{};
  std::uint64_t keyedMs{};
};
struct Timing {
  unsigned micKeyMs = 180, dispatchMs = 750;
};
// Each instance owns one stop's clock, command channel and radio queue.
// Simulation ticks and monotonic audio milliseconds are distinct.
class StopDirector {
  Simulation &city_;
  EntityId incident_, lead_;
  Timing timing_;
  std::optional<std::uint64_t> delivery_;
  std::optional<std::uint64_t> coverLineEnd_;
  std::uint64_t localReady_{}, radioReady_{}, clock_{};
  std::array<State, 6> layers_{State::Done,
                               State::LE_TRAFFIC_CLASSIFY_RISK,
                               State::LE_TRAFFIC_ACTIVATE_BWC,
                               State::LE_TRAFFIC_FOLLOW_OBSERVED,
                               State::Done,
                               State::Done};
  struct Contact {
    EntityId person;
    Tick at{}, deadline{};
    std::string offense, danger;
    bool checked{};
    std::uint64_t generation{};
    std::vector<EntityId> candidates{};
    EntityId confirmed{};
  } contact_;
  bool knows(std::string_view prefix, std::string_view fact, Tick now) const;
  EntityId driver_, vehicle_;
  std::string grounds_;
  Tick routineTime_{}, started_{};
  EntityId ticket_;
  std::optional<ViolationSource> source_;
  bool holding_{}, opened_{};
  bool protective_{};
  bool assigned() const;
  void set(State);

public:
  StopDirector(Simulation &, EntityId incident, EntityId lead, Timing = {});
  State current(Layer) const;
  bool beginPedestrian(EntityId person, Tick now);
  bool resumePedestrian(Tick);
  bool compareIdentities(std::vector<EntityId> candidates, Tick);
  bool corroborateIdentity(const EntityId &candidate, bool independentlyVerified, Tick);
  EntityId confirmedIdentity() const { return contact_.confirmed; }
  bool advancePedestrian(std::string_view event, Tick now,
                         std::string fact = {}, Tick deadline = 0);
  bool pedestrianDetained() const;
  Slots pedestrianSlots(Slots context) const;
  bool beginRoutine(const VehicleObservation &, Tick);
  bool beginRoutine(const VehicleObservation &, ViolationSource, Tick);
  bool reportPullOver(PullOver, Tick);
  bool verifyDocuments(DocumentChecks, Tick);
  bool advanceRoutine(std::string_view guard, Tick now, EntityId caseId = {},
                      Credits fine = 0, std::optional<TicketTerms> terms = {});
  Slots routineSlots(Slots context) const;
  bool enter(State, Role);
  bool observe(Layer, std::string_view guard);
  bool react(Layer, Signal);
  bool protectivePosture() const { return protective_; }
  bool animate(ActionRuntime &, State, const EntityId &actor,
               EntityId sequenceId) const;
  std::optional<Speech> speak(State, const Slots &, double stress,
                              unsigned sampleRate, const SpeechProvider &,
                              std::uint64_t nowMs, bool cameraFault = false,
                              bool openMic = false);
  bool queueCover(const Speech &, std::uint64_t nowMs);
  bool deliverCover(std::uint64_t nowMs, Tick now, bool received);
  bool signal(StopRisk, bool siteSafe, Tick now);
  bool exits(const VehicleObservation &, std::vector<EntityId>, Tick now);
  std::optional<ResponseDecision> respond(ComplianceSignal, EncounterThreat,
                                          Tick now);
};
using Point = std::array<float, 3>;
using Matrix = std::array<float, 16>;
// Model-space column-major frames, +X along each segment. No joint stretching.
struct ArmPose {
  Matrix upper, forearm, hand;
};
std::optional<ArmPose> solveArm(Point shoulder, Point elbow, Point wrist,
                                Point target, Point pole, float weight);
} // namespace civic_sentinel::high_risk
