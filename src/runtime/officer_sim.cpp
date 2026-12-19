#include "civic_sentinel/runtime/officer_sim.hpp"
#include <map>
#include <numbers>
#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/blending_job.h>
#include <ozz/animation/runtime/ik_aim_job.h>
#include <ozz/animation/runtime/ik_two_bone_job.h>
#include <ozz/animation/runtime/local_to_model_job.h>
#include <ozz/animation/runtime/sampling_job.h>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/containers/vector.h>
#include <ozz/base/io/archive.h>
#include <ozz/base/io/stream.h>
#include <ozz/base/maths/simd_quaternion.h>
#include <ozz/base/maths/soa_float4x4.h>
#include <ozz/base/maths/soa_transform.h>
#include <stdexcept>
namespace civic_sentinel::high_risk {
namespace a = ozz::animation;
namespace m = ozz::math;
namespace {
template <class T> void load(const std::string &path, T &out) {
  ozz::io::File f(path.c_str(), "rb");
  if (!f.opened())
    throw std::invalid_argument("Cannot open " + path);
  ozz::io::IArchive archive(&f);
  if (!archive.TestTag<T>())
    throw std::invalid_argument("Wrong ozz type: " + path);
  archive >> out;
}
void check(bool ok) {
  if (!ok)
    throw std::runtime_error("ozz pose job failed");
}
auto vec(Point p, float w = 0) {
  return m::simd_float4::Load(p[0], p[1], p[2], w);
}
void store(const m::Float4x4 &x, Matrix &out) {
  for (int i = 0; i < 4; i++)
    m::StorePtrU(x.cols[i], out.data() + 4 * i);
  for (float v : out)
    check(std::isfinite(v));
}
struct Track {
  std::map<std::string, a::Animation, std::less<>> clips;
  a::SamplingJob::Context context;
  ozz::vector<m::SoaTransform> samples;
  const a::Animation *current{};
  double time{};
  void bind(std::string key, const std::string &path, int count) {
    a::Animation clip;
    load(path, clip);
    if (clip.num_tracks() != count || !(clip.duration() > 0))
      throw std::invalid_argument("Incompatible clip " + path);
    context.Resize(count);
    context.Invalidate();
    current = nullptr;
    samples.resize((count + 3) / 4);
    clips.insert_or_assign(std::move(key), std::move(clip));
  }
  bool sample(std::string_view key, float dt) {
    auto it = clips.find(key);
    if (it == clips.end())
      it = clips.find("");
    if (it == clips.end())
      return false;
    if (current != &it->second) {
      current = &it->second;
      time = 0;
    }
    time = std::fmod(time + dt, current->duration());
    a::SamplingJob job;
    job.context = &context;
    job.animation = current;
    job.ratio = float(time / current->duration());
    job.output = ozz::make_span(samples);
    check(job.Run());
    return true;
  }
};
} // namespace
struct OfficerSim::Impl {
  StopDirector &director;
  Rig rig;
  WorldStimulus input;
  a::Skeleton skeleton;
  Track base, upper;
  ozz::vector<m::SoaTransform> pose;
  ozz::vector<m::Float4x4> models;
  ozz::vector<m::SimdFloat4> mask;
  std::vector<Matrix> local, model;
  std::optional<Speech> pending, playing;
  std::optional<State> scheduledRoutine;
  OfficerAudioEvent event{};
  double ms{};
  int index(std::string_view name) const {
    for (int i = 0; i < skeleton.num_joints(); ++i)
      if (name == skeleton.joint_names()[i])
        return i;
    return -1;
  }
  int require(const std::string &name) const {
    int i = index(name);
    if (i < 0)
      throw std::invalid_argument("Missing joint " + name);
    return i;
  }
  Impl(StopDirector &d, Rig r) : director(d), rig(std::move(r)) {
    load(rig.skeleton, skeleton);
    int n = skeleton.num_joints();
    auto parents = skeleton.joint_parents();
    require(rig.pelvis);
    require(rig.head);
    for (auto &eye : rig.eyes)
      require(eye);
    for (auto limb : {&rig.left, &rig.right, &rig.leftLeg, &rig.rightLeg}) {
      if (parents[require(limb->end)] != require(limb->middle) ||
          parents[require(limb->middle)] != require(limb->root))
        throw std::invalid_argument("Invalid limb chain " + limb->root);
    }
    for (auto v : {rig.forward, rig.up, rig.yawAxis, rig.left.axis,
                   rig.right.axis, rig.leftLeg.axis, rig.rightLeg.axis})
      if (!(std::abs(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] - 1) < .0001f))
        throw std::invalid_argument("Expected unit rig axis");
    if (!(rig.beltThreshold >= 0 && rig.beltThreshold <= 1))
      throw std::invalid_argument("Invalid belt threshold");
    int spine = require(rig.upper);
    pose.resize(skeleton.num_soa_joints());
    models.resize(n);
    model.resize(n);
    local.resize(n);
    for (int i = 0; i < n; i += 4) {
      float w[4]{};
      for (int k = 0; k < 4 && i + k < n; ++k)
        for (int j = i + k; j >= 0; j = parents[j])
          if (j == spine) {
            w[k] = 1;
            break;
          }
      mask.push_back(m::simd_float4::LoadPtrU(w));
    }
    base.bind("", rig.base, n);
    if (!rig.additive.empty())
      upper.bind("", rig.additive, n);
  }
  void refresh() {
    a::LocalToModelJob job;
    job.skeleton = &skeleton;
    job.input = ozz::make_span(pose);
    job.output = ozz::make_span(models);
    check(job.Run());
  }
  void rotate(int i, m::SimdQuaternion correction) {
    auto &r = pose[i / 4].rotation;
    m::SimdQuaternion q[4];
    m::Transpose4x4(&r.x, &q->xyzw);
    q[i % 4] = q[i % 4] * correction;
    m::Transpose4x4(&q->xyzw, &r.x);
  }
  void reach(const Limb &limb, const std::optional<Point> &goal) {
    if (!goal)
      return;
    int root = require(limb.root), mid = require(limb.middle),
        end = require(limb.end);
    a::IKTwoBoneJob job;
    job.start_joint = &models[root];
    job.mid_joint = &models[mid];
    job.end_joint = &models[end];
    job.target = vec(*goal, 1);
    job.pole_vector = vec(limb.pole);
    job.mid_axis = vec(limb.axis);
    m::SimdQuaternion x, y;
    job.start_joint_correction = &x;
    job.mid_joint_correction = &y;
    check(job.Run());
    rotate(root, x);
    rotate(mid, y);
    refresh();
  }
  void aim(int i, Point target, float weight) {
    a::IKAimJob job;
    job.joint = &models[i];
    job.target = vec(target, 1);
    job.weight = weight;
    job.forward = vec(rig.forward);
    job.up = vec(rig.up);
    m::SimdQuaternion q;
    job.joint_correction = &q;
    check(job.Run());
    rotate(i, q);
    refresh();
  }
  void animate(Stack stack, float dt, bool radio) {
    base.sample(stack.base, dt);
    a::BlendingJob::Layer normal[1], add[1];
    normal[0].transform = ozz::make_span(base.samples);
    normal[0].weight = 1;
    a::BlendingJob blend;
    blend.layers = normal;
    blend.rest_pose = skeleton.joint_rest_poses();
    if (upper.sample(stack.additive, dt)) {
      add[0].transform = ozz::make_span(upper.samples);
      add[0].weight = input.additiveWeight;
      add[0].joint_weights = ozz::make_span(mask);
      blend.additive_layers = add;
    }
    blend.output = ozz::make_span(pose);
    check(blend.Run());
    rotate(require(rig.pelvis),
           m::SimdQuaternion::FromAxisAngle(
               vec(rig.yawAxis),
               m::simd_float4::Load1(input.bladeDegrees *
                                     std::numbers::pi_v<float> / 180)));
    refresh();
    reach(rig.leftLeg, input.leftPlant);
    reach(rig.rightLeg, input.rightPlant);
    const auto anchor = [&](std::string_view key) -> std::optional<Point> {
      if (input.layer == Layer::Routine && key != "NONE") {
        auto it = input.anchors.find(key);
        if (it != input.anchors.end())
          return it->second;
      }
      return {};
    };
    if (auto goal = anchor(stack.dominant))
      reach(rig.right, goal);
    else if (input.tension >= rig.beltThreshold)
      reach(rig.right, input.belt);
    if (radio ||
        (stack.support == "SHOULDER_MIC" && input.layer == Layer::Routine))
      reach(rig.left, input.mic);
    else if (input.light == LightPose::Eye)
      reach(rig.left, input.eyeLight);
    else if (input.light == LightPose::Cross)
      reach(rig.left, input.crossLight);
    auto target = input.hands       ? input.hands
                  : input.waistband ? input.waistband
                                    : input.face;
    if (auto focus = anchor(stack.gaze))
      target = focus;
    else if (input.layer == Layer::Routine && stack.gaze == "FACE")
      target = input.face;
    else if (input.layer == Layer::Routine && stack.gaze != "HANDS")
      target.reset();
    if (target) {
      aim(require(rig.head), *target, .65f);
      for (auto &eye : rig.eyes)
        aim(require(eye), *target, 1.f);
    }
    for (size_t i = 0; i < pose.size(); ++i) {
      auto &t = pose[i];
      auto soa = m::SoaFloat4x4::FromAffine(t.translation, t.rotation, t.scale);
      m::Float4x4 block[4];
      m::Transpose16x16(&soa.cols[0].x, block->cols);
      for (size_t j = 0; j < 4 && 4 * i + j < model.size(); ++j) {
        auto k = 4 * i + j;
        store(block[j], local[k]);
        store(models[k], model[k]);
      }
    }
  }
};
OfficerSim::OfficerSim(StopDirector &d, Rig r)
    : impl(std::make_unique<Impl>(d, std::move(r))) {}
OfficerSim::~OfficerSim() = default;
int OfficerSim::joint(std::string_view name) const { return impl->index(name); }
std::string_view OfficerSim::jointName(size_t i) const {
  if (i >= impl->model.size())
    throw std::out_of_range("Joint index");
  return impl->skeleton.joint_names()[i];
}
void OfficerSim::bindClip(std::string key, const std::string &path,
                          bool additive) {
  (additive ? impl->upper : impl->base)
      .bind(std::move(key), path, impl->skeleton.num_joints());
}
void OfficerSim::set_stimulus(const WorldStimulus &s) {
  if (!(s.tension >= 0 && s.tension <= 1 && s.additiveWeight >= 0 &&
        s.additiveWeight <= 1 &&
        (s.bladeDegrees == 0 ||
         (std::abs(s.bladeDegrees) >= 30 && std::abs(s.bladeDegrees) <= 45))))
    throw std::invalid_argument("Invalid pose weights or angle");
  for (auto &p : {s.hands, s.waistband, s.face, s.belt, s.mic, s.eyeLight,
                  s.crossLight, s.leftPlant, s.rightPlant})
    if (p)
      for (float v : *p)
        if (!std::isfinite(v))
          throw std::invalid_argument("Invalid anchor");
  for (auto &[_, p] : s.anchors)
    for (float v : p)
      if (!std::isfinite(v))
        throw std::invalid_argument("Invalid routine anchor");
  impl->input = s;
}
bool OfficerSim::speakRoutine(const Slots &context, double stress,
                              unsigned rate, const SpeechProvider &provider,
                              bool openMic) {
  auto &p = *impl;
  if (p.pending || (p.playing && p.playing->line.endsMs > p.ms) ||
      p.ms >= static_cast<double>(UINT64_MAX))
    return false;
  auto state = p.director.current(Layer::Routine);
  if (state == State::Done)
    return false;
  auto speech =
      p.director.speak(state, p.director.routineSlots(context), stress, rate,
                       provider, static_cast<uint64_t>(p.ms), false, openMic);
  if (!speech || !submitSpeech(std::move(*speech)))
    return false;
  p.scheduledRoutine = state;
  return true;
}
bool OfficerSim::submitSpeech(Speech line) {
  auto &p = *impl;
  if (p.pending || line.pcm.empty() || line.sampleRate < 8000 ||
      line.sampleRate > 96000 || line.line.endsMs <= line.line.startsMs ||
      line.line.startsMs < std::floor(p.ms) ||
      line.keyedMs > line.line.startsMs ||
      (p.playing && line.line.startsMs < p.playing->line.endsMs))
    return false;
  p.pending = std::move(line);
  return true;
}
OfficerFrameOutput OfficerSim::tick(float dt) {
  if (!(dt >= 0 && std::isfinite(dt)))
    throw std::invalid_argument("Invalid tick");
  auto &p = *impl;
  p.ms += double(dt) * 1000;
  auto &s = p.input;
  if (s.signal) {
    p.director.react(s.layer, *s.signal);
    s.signal.reset();
  }
  State state = p.director.current(s.layer);
  auto b = lookup(state);
  const OfficerAudioEvent *audio = nullptr;
  if (p.scheduledRoutine &&
      p.director.current(Layer::Routine) != *p.scheduledRoutine) {
    p.pending.reset();
    p.scheduledRoutine.reset();
  }
  if (p.pending && p.ms >= p.pending->line.startsMs) {
    p.scheduledRoutine.reset();
    p.playing = std::move(p.pending);
    p.pending.reset();
    auto &line = *p.playing;
    p.event = {line.pcm.data(),       line.pcm.size(),        line.sampleRate,
               line.line.route.radio, line.line.text.c_str(), line.line.route,
               line.localPcm.data(),  line.localPcm.size()};
    audio = &p.event;
  }
  bool radio = s.transmitting || state == State::LE_TRAFFIC_KEY_RADIO ||
               (p.pending && p.pending->line.route.radio &&
                p.ms >= p.pending->keyedMs) ||
               (p.playing && p.playing->line.route.radio &&
                p.ms < p.playing->line.endsMs);
  p.animate(b ? b->animation : Stack{}, dt, radio);
  return {p.model.data(), p.local.data(), p.model.size(), audio, state};
}
} // namespace civic_sentinel::high_risk
