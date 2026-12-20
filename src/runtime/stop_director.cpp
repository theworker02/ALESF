#include "civic_sentinel/runtime/stop_director.hpp"
#include <limits>
#include <numbers>
#include <utility>
namespace civic_sentinel::high_risk {
StopDirector::StopDirector(Simulation &s, EntityId id, EntityId lead, Timing t)
    : city_(s), incident_(std::move(id)), lead_(std::move(lead)), timing_(t) {}
bool StopDirector::assigned() const {
  auto it = city_.incidents().find(incident_);
  return it != city_.incidents().end() && it->second.follow &&
         it->second.follow->lead == lead_;
}
State StopDirector::current(Layer l) const {
  if (l == Layer::Pedestrian) {
    auto unit = city_.officers().find(lead_);
    if (unit == city_.officers().end() || unit->second.restricted() ||
        !unit->second.distressId.empty() || city_.attendingCourt(lead_))
      return State::Done;
    if (contact_.generation) {
      if (unit->second.contactGeneration != contact_.generation) return State::Done;
      if (!unit->second.pedestrian)
        return unit->second.state == UnitState::Available ? State::LE_PED_RELEASE : State::Done;
    } else if (unit->second.state != UnitState::Available) return State::Done;
  }
  if (l == Layer::Routine) {
    auto unit = city_.officers().find(lead_);
    if (unit == city_.officers().end() || unit->second.restricted() ||
        !unit->second.distressId.empty() ||
        (!opened_ && unit->second.state != UnitState::Available))
      return State::Done;
  }
  if (l == Layer::Routine && opened_) {
    auto stop = city_.trafficStops().find(driver_);
    if (stop == city_.trafficStops().end() || stop->second.ended ||
        stop->second.officerId != lead_ || stop->second.startedAt != started_ ||
        stop->second.vehicleId != vehicle_ || stop->second.supervisorRequested)
      return State::Done;
  }
  auto i = static_cast<std::size_t>(l);
  return i < layers_.size() ? layers_[i] : State::Done;
}
void StopDirector::set(State s) {
  if (auto b = lookup(s))
    layers_[static_cast<std::size_t>(b->layer)] = s;
}
bool StopDirector::enter(State s, Role role) {
  const auto *b = lookup(s);
  if (!b || b->layer == Layer::Routine || b->layer == Layer::Pedestrian ||
      b->role != role)
    return false;
  set(s);
  return true;
}
bool StopDirector::observe(Layer l, std::string_view guard) {
  if (l == Layer::Routine || l == Layer::Pedestrian)
    return false;
  auto to = next(current(l), guard);
  if (!to)
    return false;
  if (*to == State::Done)
    layers_[static_cast<std::size_t>(l)] = State::Done;
  else if (lookup(*to))
    set(*to);
  else
    return false; // explicit handoff goes through the host
  return true;
}
bool StopDirector::react(Layer l, Signal e) {
  auto to = next(current(l), e);
  if (!to)
    return false;
  if (l == Layer::Pedestrian) {
    if (*to == State::LE_TRAFFIC_REASSESS_THREAT) {
      if (contact_.generation && city_.officers().at(lead_).pedestrian &&
          !city_.releasePedestrian(lead_,contact_.generation,contact_.at)) return false;
      contact_.generation = 0;
      protective_ = true;
      layers_[static_cast<size_t>(l)] = State::Done;
    }
    set(*to);
    return true;
  }
  if (e == Signal::ON_IMMINENT_LETHAL_THREAT ||
      e == Signal::ON_ACTIVE_RESISTANCE_OR_FLIGHT) {
    protective_ = true;
    localReady_ = 0;
  } else if (l == Layer::Assessment && e != Signal::ON_TIMEOUT_NO_RESPONSE) {
    protective_ = false;
  }
  set(*to);
  if (l == Layer::Routine && protective_ && lookup(*to)->layer != l)
    layers_[static_cast<size_t>(l)] = State::Done;
  return true;
}
bool StopDirector::animate(ActionRuntime &runtime, State s,
                           const EntityId &actor, EntityId seq) const {
  auto b = lookup(s);
  if (!b || actor.empty())
    return false;
  auto submit = [&](ActionSequence sequence) {
    if (s >= State::LE_PED_NOTICE && s < State::LE_PED_RELEASE)
      return actor == lead_ && s == current(Layer::Pedestrian) &&
             runtime.submitContact(city_,actor,contact_.generation,std::move(sequence));
    return runtime.submit(std::move(sequence));
  };
  if (!submit({seq,
                       {{ActionKind::Animation, actor, actor + "/base",
                         std::string(b->animation.base)}}}))
    return false;
  if (submit({seq + "/upper",
                      {{ActionKind::Animation, actor, actor + "/upper",
                        std::string(b->animation.additive)}}}))
    return true;
  runtime.cancel(seq);
  return false;
}
namespace {
std::optional<std::string> expand(std::string_view pattern,
                                  const Slots &slots) {
  std::string line;
  while (!pattern.empty()) {
    auto left = pattern.find('{');
    if (left == pattern.npos) {
      line += pattern;
      break;
    }
    line += pattern.substr(0, left);
    pattern.remove_prefix(left + 1);
    auto right = pattern.find('}');
    if (right == pattern.npos)
      return std::nullopt;
    auto it = slots.find(std::string(pattern.substr(0, right)));
    if (it == slots.end() || it->second.empty() || it->second.size() > 128 ||
        it->second.find_first_of("{}\r\n<>") != std::string::npos)
      return std::nullopt;
    line += it->second;
    pattern.remove_prefix(right + 1);
  }
  return line;
}
Voice modulate(Voice voice, double stress) {
  voice.rate = std::clamp(voice.rate * (1 + .12 * stress), .85, 1.35);
  voice.semitones += stress * 1.5;
  return voice;
}
void radioFilter(std::vector<float> &pcm, unsigned rate) {
  const double hp = std::exp(-2 * std::numbers::pi * 300 / rate);
  const double lp = std::exp(-2 * std::numbers::pi * 3400 / rate);
  double previous = 0, high = 0, low = 0, peak = 0;
  const double release = std::exp(-1. / (.06 * rate));
  for (auto &x : pcm) {
    high = hp * (high + x - previous);
    previous = x;
    low = lp * low + (1 - lp) * high;
    peak = std::max(std::abs(low), peak * release);
    x = float(std::tanh(1.3 * low / (1 + .7 * peak)));
  }
}
} // namespace
SpeechProvider preRender(State state, const Slots &slots, double stress,
                         unsigned rate, const SpeechProvider &provider) {
  auto b = lookup(state);
  if (!b || b->voice.pattern.empty() || !provider ||
      !(stress >= 0 && stress <= 1) || rate < 8000 || rate > 96000)
    return {};
  auto text = expand(b->voice.pattern, slots);
  if (!text)
    return {};
  auto voice = modulate(b->voice, stress);
  auto pcm = provider(*text, voice, rate);
  if (pcm.empty() || pcm.size() > 60 * rate)
    return {};
  return [line = std::move(*text), voice, rate, pcm = std::move(pcm)](
             std::string_view actual, Voice v, unsigned hz) mutable {
    if (actual != line || v.pattern != voice.pattern || hz != rate ||
        v.rate != voice.rate || v.semitones != voice.semitones)
      return std::vector<float>{};
    return std::exchange(pcm, std::vector<float>{});
  };
}
std::optional<Speech> StopDirector::speak(State s, const Slots &slots,
                                          double stress, unsigned rate,
                                          const SpeechProvider &provider,
                                          std::uint64_t now, bool fault,
                                          bool openMic) {
  auto b = lookup(s);
  if (!b || b->voice.pattern.empty() || !provider ||
      !(stress >= 0 && stress <= 1) || rate < 8000 || rate > 96000 ||
      now < clock_ || now < (b->audio.radio ? radioReady_ : localReady_) ||
      (s == State::LE_TRAFFIC_ACTIVATE_BWC && !fault) ||
      now >
          std::numeric_limits<std::uint64_t>::max() - timing_.micKeyMs - 70000)
    return std::nullopt;
  auto line = expand(b->voice.pattern, slots);
  if (!line)
    return std::nullopt;
  if (auto it=city_.officers().find(lead_);it!=city_.officers().end())
    stress=std::max(stress,it->second.stress);
  auto voice = modulate(b->voice, stress);
  auto pcm = provider(*line, voice, rate);
  if (pcm.empty() || pcm.size() > 60 * rate ||
      std::any_of(pcm.begin(), pcm.end(),
                  [](float x) { return !std::isfinite(x); }))
    return std::nullopt;
  auto route = b->audio;
  if (openMic && route.radio)
    route.openMic = route.local3D = true;
  auto dry = route.openMic ? pcm : std::vector<float>{};
  if (b->audio.bandpass)
    radioFilter(pcm, rate);
  if (b->audio.squelch) {
    for (unsigned i = 0; i < rate / 25; ++i)
      pcm.push_back(
          float(.06 * std::sin(2 * std::numbers::pi * 940 * i / rate) *
                (1. - 25. * i / rate)));
  }
  if (route.radio) {
    std::uint32_t noise = 0x531defu;
    for (std::size_t i = 0; i < pcm.size(); ++i) {
      noise = 1664525u * noise + 1013904223u;
      auto edge = std::min(i, pcm.size() - 1 - i);
      float burst = std::max(0.f, 1.f - float(edge) * 100 / rate);
      float click = edge == 0 ? .05f : 0.f;
      pcm[i] = std::clamp(pcm[i] + click +
                              (float(noise >> 8) / 8388608.f - 1) *
                                  (.002f + .026f * burst),
                          -1.f, 1.f);
    }
  }
  auto start = now + (b->audio.radio ? timing_.micKeyMs : 0);
  auto end = start + (1000ULL * pcm.size() + rate - 1) / rate;
  auto ready = end + std::uint64_t(voice.pauseSeconds * 1000);
  (b->audio.radio ? radioReady_ : localReady_) = ready;
  if (b->audio.radio) {
    coverLineEnd_.reset();
    if (s == State::LE_TRAFFIC_FOLLOW_OBSERVED && slots.at("unit_id") == lead_)
      coverLineEnd_ = end;
  }
  clock_ = now;
  return Speech{{*line, voice, route, start, end, ready},
                rate,
                std::move(pcm),
                std::move(dry),
                now};
}
bool StopDirector::queueCover(const Speech &request, std::uint64_t now) {
  if (delivery_ || !assigned() || !radioReady_ || now < clock_ ||
      request.line.endsMs < now || coverLineEnd_ != request.line.endsMs ||
      !request.line.route.radio || request.line.readyMs != radioReady_ ||
      request.line.voice.pattern !=
          lookup(State::LE_TRAFFIC_FOLLOW_OBSERVED)->voice.pattern ||
      request.line.endsMs >
          std::numeric_limits<std::uint64_t>::max() - timing_.dispatchMs ||
      city_.incidents().at(incident_).coverRequested)
    return false;
  clock_ = now;
  delivery_ = request.line.endsMs + timing_.dispatchMs;
  coverLineEnd_.reset();
  return true;
}
bool StopDirector::deliverCover(std::uint64_t now, Tick tick, bool received) {
  if (!delivery_ || now < *delivery_ || now < clock_)
    return false;
  delivery_.reset();
  clock_ = now;
  if (!received || !assigned())
    return false;
  return city_.requestCover(incident_, lead_, tick);
}
bool StopDirector::signal(StopRisk risk, bool safe, Tick now) {
  if (!assigned() || !city_.signalHighRiskStop(incident_, risk, safe, now))
    return false;
  set(State::LE_TRAFFIC_SELECT_POSITION);
  set(State::LE_TRAFFIC_ASSIGN_SPEAKER);
  return true;
}
bool StopDirector::exits(const VehicleObservation &car,
                         std::vector<EntityId> people, Tick now) {
  if (!assigned() ||
      !city_.orderVehicleExits(incident_, car, std::move(people), now))
    return false;
  set(State::LE_TRAFFIC_ORDER_SINGLE_EXIT);
  set(State::LE_TRAFFIC_WATCH_SCENE);
  return true;
}
std::optional<ResponseDecision> StopDirector::respond(ComplianceSignal signal,
                                                      EncounterThreat facts,
                                                      Tick now) {
  if (!assigned())
    return std::nullopt;
  auto &f = *city_.incidents().at(incident_).follow;
  if (f.encounter.empty() || now < f.updatedAt)
    return std::nullopt;
  auto result = city_.updateApprehension(f.encounter, signal, facts, now);
  if (!result)
    return std::nullopt;
  protective_ = facts.officerAttacked || facts.activeThreatToOthers ||
                signal == ComplianceSignal::Resisting;
  set(protective_ ? State::LE_TRAFFIC_REASSESS_THREAT
                  : State::LE_TRAFFIC_LISTEN_AND_WAIT);
  return result;
}
} // namespace civic_sentinel::high_risk
