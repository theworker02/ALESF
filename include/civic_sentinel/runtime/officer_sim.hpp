#pragma once
#include "civic_sentinel/runtime/stop_director.hpp"
#include <map>
#include <memory>
#ifdef ALESF_WITH_OZZ
namespace civic_sentinel::high_risk {
struct Limb {
  std::string root, middle, end;
  Point pole, axis{0, 0, 1};
};
struct Rig {
  std::string skeleton, base, additive;
  std::string pelvis = "Hips", upper = "Spine", head = "Head";
  std::vector<std::string> eyes;
  Point forward{0, 1, 0}, up{1, 0, 0}, yawAxis{0, 1, 0};
  Limb right{"RightArm", "RightForeArm", "RightHand", {1, -1, 0}};
  Limb left{"LeftArm", "LeftForeArm", "Lefthand", {-1, -1, 0}};
  Limb rightLeg{"RightUpLeg", "RightLeg", "RightFoot", {0, 0, 1}};
  Limb leftLeg{"LeftUpLeg", "LeftLeg", "LeftFoot", {0, 0, 1}};
  float beltThreshold = .55f;
  bool rightIK=true, leftIK=true;
};
enum class LightPose { Off, Eye, Cross };
struct WorldStimulus {
  Layer layer = Layer::Assessment;
  std::optional<Signal> signal;
  std::optional<Point> hands, waistband, face, belt, mic, eyeLight, crossLight,
      leftPlant, rightPlant;
  LightPose light{};
  float tension{}, bladeDegrees{}, additiveWeight{};
  bool transmitting{};
  // Model-space targets keyed by the active behavior's Stack fields.
  std::map<std::string, Point, std::less<>> anchors;
  std::optional<Tick> simulationTick;
  bool rightOccupied{}, leftOccupied{}, listenerPresent{true};
};
struct OfficerAudioEvent {
  const float *pcm_samples;
  size_t sample_count;
  unsigned sample_rate;
  bool is_radio_transmission;
  const char *transcript;
  Audio route;
  const float *dry_local;
  size_t dry_count;
};
struct OfficerFrameOutput {
  const Matrix *bone_matrices, *local_matrices;
  size_t bone_count;
  const OfficerAudioEvent *audio;
  State state;
  bool stopLocalVoice{}, degradedGesture{};
};
class OfficerSim {
  struct Impl;
  std::unique_ptr<Impl> impl;
  bool speakLayer(Layer, const Slots &, double, unsigned,
                  const SpeechProvider &, bool);

public:
  OfficerSim(StopDirector &, Rig);
  ~OfficerSim();
  int joint(std::string_view name) const;
  std::string_view jointName(size_t index) const;
  void bindClip(std::string key, const std::string &path, bool additive);
  void set_stimulus(const WorldStimulus &);
  bool submitSpeech(Speech);
  bool interruptWithRadio(Speech);
  bool speakPedestrian(const Slots &, double stress, unsigned rate,
                       const SpeechProvider &, bool openMic = false);
  bool speakRoutine(const Slots &, double stress, unsigned rate,
                    const SpeechProvider &, bool openMic = false);
  OfficerFrameOutput tick(float dt);
};
} // namespace civic_sentinel::high_risk
#endif
