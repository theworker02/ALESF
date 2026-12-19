#include "civic_sentinel/audio/sherpa_voice.hpp"
#include "civic_sentinel/runtime/officer_sim.hpp"
#include <future>
#include <iostream>
#include <set>
#include <source_location>
using namespace civic_sentinel;
using namespace civic_sentinel::high_risk;
int main(int argc, char **argv) try {
  if (argc != 5) {
    std::cerr
        << "motion_voice ozz-media-bin model.onnx tokens.txt lexicon.txt\n";
    return 2;
  }
  std::string dir = std::string(argv[1]) + "/pab_";
  InMemoryPersistence store;
  Simulation city(store);
  StopDirector director(city, "stop", "Alpha");
  OfficerSim actor(director, {dir + "skeleton.ozz", dir + "walk_no_motion.ozz",
                              dir + "curl_additive.ozz"});
  auto require = [](bool ok,
                    std::source_location at = std::source_location::current()) {
    if (!ok)
      throw std::runtime_error("Frame check failed at line " +
                               std::to_string(at.line()));
  };
  auto first = actor.tick(.35f);
  auto bone = [&](std::string name) {
    int index = actor.joint(name);
    require(index >= 0 && actor.jointName(index) == name);
    return index;
  };
  int hand = bone("Lefthand"), right = bone("RightHand"), head = bone("Head"),
      foot = bone("LeftFoot");
  std::vector<Matrix> before(first.bone_matrices,
                             first.bone_matrices + first.bone_count);
  auto baseFoot = first.bone_matrices[foot];
  WorldStimulus s;
  s.additiveWeight = 1;
  actor.set_stimulus(s);
  auto mixed = actor.tick(0);
  require(!std::equal(before.begin(), before.end(), mixed.bone_matrices));
  // SIMD approximate normalization can vary even for zero-weight lanes.
  for (int j = 0; j < 16; ++j)
    require(std::abs(baseFoot[j] - mixed.bone_matrices[foot][j]) < .001f);
  s.hands = Point{1, 1, 2};
  s.face = Point{-1, 2, 1};
  s.eyeLight = Point{.2f, 1.5f, .3f};
  s.light = LightPose::Eye;
  s.mic = Point{.22f, 1.25f, 0};
  s.belt = Point{-.25f, 1, 0};
  actor.set_stimulus(s);
  auto lit = actor.tick(0);
  auto gaze = lit.bone_matrices[head], freeHand = lit.bone_matrices[right],
       light = lit.bone_matrices[hand];
  s.tension = 1;
  s.face.reset();
  s.leftPlant = Point{.15f, .1f, .25f};
  actor.set_stimulus(s);
  auto held = actor.tick(0);
  require(gaze == held.bone_matrices[head] &&
          freeHand != held.bone_matrices[right] &&
          baseFoot != held.bone_matrices[foot]);
  s.transmitting = true;
  actor.set_stimulus(s);
  auto mic = actor.tick(0).bone_matrices[hand];
  require(mic != light);
  s.transmitting = false;
  s.light = LightPose::Cross;
  s.crossLight = Point{-.15f, 1.1f, .5f};
  actor.set_stimulus(s);
  require(actor.tick(0).bone_matrices[hand] != light);
  s.transmitting = true;
  actor.set_stimulus(s);
  require(actor.tick(0).bone_matrices[hand] == mic);
  s.hands.reset();
  s.waistband = Point{-1, 1, 2};
  actor.set_stimulus(s);
  require(actor.tick(0).bone_matrices[head] != gaze);
  s.signal = Signal::ON_ACTIVE_RESISTANCE_OR_FLIGHT;
  actor.set_stimulus(s);
  actor.tick(0);
  require(director.protectivePosture());
  s.signal = Signal::ON_COMPLY;
  actor.set_stimulus(s);
  actor.tick(0);
  require(!director.protectivePosture());
  s.signal.reset();
  s.transmitting = false;
  s.bladeDegrees = 35;
  actor.set_stimulus(s);
  auto provider = sherpaVoice(argv[2], argv[3], argv[4]);
  auto state = State::LE_TRAFFIC_FOLLOW_OBSERVED;
  Slots slots{
      {"unit_id", "Alpha"}, {"direction", "north"}, {"street", "Market"}};
  auto worker = std::async(std::launch::async, [=] {
    return preRender(state, slots, .7, 24000, provider);
  });
  require(!actor.tick(.05f).audio);
  auto rendered = worker.get();
  require(!director.speak(state, slots, .1, 24000, rendered, 400));
  auto speech =
      director.speak(state, slots, .7, 24000, rendered, 400, false, true);
  require(speech && actor.submitSpeech(std::move(*speech)));
  require(!actor.tick(.17f).audio);
  auto frame = actor.tick(.02f);
  auto a = frame.audio;
  require(a && a->is_radio_transmission && a->route.local3D &&
          a->dry_count > 2400 && a->sample_count == a->dry_count + 960);
  double energy = 0;
  for (size_t i = 0; i < a->dry_count; ++i)
    energy += a->dry_local[i] * a->dry_local[i];
  require(energy > 1);
  std::cout << frame.bone_count << " joints, " << a->sample_count
            << " samples at " << a->sample_rate << " Hz, " << a->transcript
            << "\n";
  require(!actor.tick(0).audio);
  require(
      city.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  require(city.addOfficer({"Alpha", "pd", "Lee"}));
  Tick now = 1;
  Slots context{{"agency", "Metro"},
                {"location", "Market Street"},
                {"vehicle", "blue sedan"},
                {"phonetic_plate", "Alpha two"}};
  WorldStimulus routine;
  routine.layer = Layer::Routine;
  routine.additiveWeight = .6f;
  routine.face = Point{0, 1.5f, 2};
  routine.mic = Point{.22f, 1.25f, 0};
  actor.tick(20);
  std::set<State> seen;
  int spoken = 0;
  auto step = [&](std::string_view event) {
    auto current = director.current(Layer::Routine);
    auto b = lookup(current);
    require(b != nullptr);
    bool fresh = seen.insert(current).second;
    routine.anchors.clear();
    actor.set_stimulus(routine);
    auto neutral = actor.tick(0).bone_matrices[right];
    routine.anchors[std::string(b->animation.gaze)] = {.2f, 1, 1};
    if (b->animation.dominant != "NONE")
      routine.anchors[std::string(b->animation.dominant)] = {-.22f, 1.25f,
                                                             .25f};
    actor.set_stimulus(routine);
    auto pose = actor.tick(0);
    require(pose.state == current && pose.bone_count == first.bone_count);
    if (b->animation.dominant != "NONE")
      require(neutral != pose.bone_matrices[right]);
    if (fresh) {
      auto renderedLine = preRender(current, director.routineSlots(context), .3,
                                    24000, provider);
      bool audible = !b->voice.pattern.empty();
      require(actor.speakRoutine(context, .3, 24000, renderedLine) == audible);
      auto out = actor.tick(.2f);
      require(bool(out.audio) == audible);
      if (audible) {
        ++spoken;
        require(out.audio->sample_count > 2400 &&
                out.audio->is_radio_transmission == b->audio.radio);
        require(std::string_view(out.audio->transcript).find('{') ==
                std::string_view::npos);
      }
    }
    actor.tick(20);
    require(director.advanceRoutine(event, ++now, "citation", 75));
  };
  for (bool cite : {false, true}) {
    require(director.beginRoutine({"car", "driver", {}, 62, 50}, ++now));
    for (auto g :
         {"Verified", "Delivered", "SiteSafe", "Stopped", "Parked", "NoGlare"})
      step(g);
    step(cite ? "DriverClear" : "PassengerClear");
    for (auto g :
         {"AtRear", "Observed", "Checked", "Heard", "Explained", "Distress",
          "Ready", "Heard", "Wallet", "Separated", "Shown", "Presented",
          "Mismatch", "Retry", "Shown", "Presented", "Verified"})
      step(g);
    step(cite ? "Cite" : "Warn");
    for (auto g : {"Explained", "Returned", "Reentered"})
      step(g);
  }
  require(seen.size() == 25 && spoken == 12);
  std::cout << seen.size() << " routine poses, " << spoken
            << " synthesized lines\n";
  try {
    actor.tick(-1);
    return 1;
  } catch (const std::invalid_argument &) {
  }
  try {
    actor.bindClip("bad", dir + "skeleton.ozz", false);
    return 1;
  } catch (const std::invalid_argument &) {
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << "\n";
  return 1;
}
