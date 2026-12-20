#include "civic_sentinel/runtime/stop_director.hpp"

namespace civic_sentinel::high_risk {
bool StopDirector::beginPedestrian(EntityId person, Tick now) {
  auto it = city_.officers().find(lead_);
  if (person.size() > 512 || person.find_first_not_of(" \t\r\n") == person.npos ||
      person.find('\0') != person.npos ||
      person == lead_ || now < contact_.at || city_.attendingCourt(lead_) ||
      it == city_.officers().end() ||
      it->second.state != UnitState::Available || it->second.restricted() ||
      !it->second.distressId.empty() ||
      city_.agencies().at(it->second.agencyId).service != Service::Police ||
      current(Layer::Routine) != State::Done ||
      current(Layer::Pedestrian) != State::Done)
    return false;
  contact_ = {};
  contact_.person = std::move(person);
  contact_.at = now;
  protective_ = false;
  set(State::LE_PED_OBSERVE);
  return true;
}
bool StopDirector::pedestrianDetained() const {
  auto s = current(Layer::Pedestrian);
  return s >= State::LE_PED_NOTICE && s < State::LE_PED_RELEASE;
}
bool StopDirector::knows(std::string_view prefix, std::string_view fact, Tick now) const {
  return city_.knowsGrounds(lead_,contact_.person,prefix,fact,now);
}

bool StopDirector::resumePedestrian(Tick now) {
  city_.expireContacts(now);
  auto it = city_.officers().find(lead_);
  if (it == city_.officers().end() || !it->second.pedestrian ||
      it->second.pedestrian->startedAt > now || !it->second.distressId.empty()) return false;
  const auto &hold = *it->second.pedestrian;
  if (!hold.session.empty() && hold.session != incident_) return false;
  contact_ = {};
  contact_.person = hold.person;
  contact_.offense = hold.grounds;
  contact_.generation = it->second.contactGeneration;
  contact_.at = now;
  contact_.deadline = hold.deadline;
  contact_.checked = hold.checked;
  protective_ = false;
  contact_.candidates=hold.candidates;
  contact_.confirmed=hold.confirmed;
  auto cue=State::LE_PED_REASSESS;
  for(const auto &b:pedestrianCatalog)
    if (b.id==hold.cue && b.state>=State::LE_PED_NOTICE && b.state<State::LE_PED_SAFETY)
      cue=b.state;
  set(cue);
  return true;
}

bool StopDirector::compareIdentities(std::vector<EntityId> candidates, Tick now) {
  auto state = current(Layer::Pedestrian);
  if ((state != State::LE_PED_NAME && state != State::LE_PED_COMPARE) ||
      now < contact_.at || candidates.empty()) return false;
  std::sort(candidates.begin(),candidates.end());
  if (candidates.front().empty() ||
      std::adjacent_find(candidates.begin(),candidates.end()) != candidates.end()) return false;
  contact_.candidates = std::move(candidates);
  contact_.confirmed.clear();
  contact_.at = now;
  return true;
}
bool StopDirector::corroborateIdentity(const EntityId &candidate, bool verified, Tick now) {
  auto state = current(Layer::Pedestrian);
  if ((state != State::LE_PED_NAME && state != State::LE_PED_COMPARE) ||
      now < contact_.at || !verified ||
      !std::binary_search(contact_.candidates.begin(),contact_.candidates.end(),candidate))
    return false;
  contact_.confirmed = candidate;
  contact_.at = now;
  return true;
}
bool StopDirector::advancePedestrian(std::string_view event, Tick now,
                                     std::string fact, Tick deadline) {
  using enum State;
  auto s = current(Layer::Pedestrian);
  if (s == Done || now < contact_.at)
    return false;
  if (s == LE_PED_RELEASE) {
    contact_.generation = 0;
    set(LE_PED_RELEASE);
  }
  auto transition = [&](State target) {
    if ((target == LE_PED_RELEASE || target == LE_TRAFFIC_REASSESS_THREAT) &&
        contact_.generation) {
      if (!city_.releasePedestrian(lead_,contact_.generation,now)) return false;
      contact_.generation = 0;
      protective_ = false;
    }
    contact_.at = now;
    if (target == Done || target == LE_TRAFFIC_REASSESS_THREAT)
      layers_[static_cast<size_t>(Layer::Pedestrian)] = Done;
    if (target == LE_TRAFFIC_REASSESS_THREAT)
      protective_ = true;
    if (target != Done)
      set(target);
    if(contact_.generation && target!=Done){
      auto &hold=*city_.o_.at(lead_).pedestrian;
      hold.session=incident_;
      hold.cue=lookup(target)->id;
      hold.candidates=contact_.candidates;
      hold.confirmed=contact_.confirmed;
    }
    return true;
  };
  bool detained = pedestrianDetained();
  if (detained &&
      (now >= contact_.deadline || event == "Disproved" ||
       event == "Complete" || !knows("offense:", contact_.offense, now)))
    return transition(LE_PED_RELEASE);
  if ((s == LE_PED_SAFETY || s == LE_PED_FRISK) &&
      (event == "Safe" || !knows("danger:", contact_.danger, now)))
    return transition(LE_PED_WITHDRAW);
  if (event == "Refresh") {
    contact_.at = now;
    return true;
  }
  if (event == "Leave" && s == LE_PED_OBSERVE)
    return transition(Done);
  if (event == "Leave" || event == "Decline") {
    if (detained || s >= LE_PED_DECLINE)
      return false;
    return transition(LE_PED_DECLINE);
  }
  if (event == "Detain") {
    if (s >= LE_PED_THANK || deadline <= now || !knows("offense:", fact, now))
      return false;
    if (!city_.holdPedestrian(lead_,{contact_.person,fact,now,deadline},now)) return false;
    contact_.generation = city_.officers().at(lead_).contactGeneration;
    contact_.offense = std::move(fact);
    contact_.deadline = deadline;
    return transition(LE_PED_NOTICE);
  }
  if (event == "Safety") {
    if (!detained || contact_.checked || s == LE_PED_SAFETY ||
        s == LE_PED_WITHDRAW || fact == contact_.offense ||
        !knows("danger:", fact, now))
      return false;
    contact_.danger = std::move(fact);
    return transition(LE_PED_SAFETY);
  }
  auto target = next(s, event);
  if (!target)
    return false;
  if (*target == LE_PED_FRISK) {
    contact_.checked = true;
    city_.o_.at(lead_).pedestrian->checked = true;
  }
  return transition(*target);
}
Slots StopDirector::pedestrianSlots(Slots slots) const {
  if (current(Layer::Pedestrian) == State::Done)
    return {};
  auto &officer = city_.officers().at(lead_);
  slots["unit_id"] = lead_;
  slots["officer"] = officer.name;
  slots["agency"] = city_.agencies().at(officer.agencyId).name;
  slots["reason"] = contact_.offense;
  slots["incident"] = incident_;
  // Stable across platforms and frames, even while a speech worker runs.
  unsigned variant = 0;
  for (unsigned char ch : incident_)
    variant = variant * 31u + ch;
  for (unsigned char ch : contact_.person)
    variant = variant * 31u + ch;
  bool brief = officer.personality.demeanor == Demeanor::Serious;
  slots["choice"] = brief ? "You're free to leave. You don't have to answer."
                    : variant % 2
                        ? "It's up to you whether we talk. You're free to go."
                        : "Talking with me is optional. You're free to go.";
  slots["question"] =
      variant % 3 ? "What brought you here today?"
                  : "Would you mind telling me what brings you to this area?";
  slots["thanks"] = brief         ? "Thank you."
                    : variant % 2 ? "I appreciate your time. Have a good day."
                                  : "Thanks for your time. Take care.";
  slots["release"] = brief ? "The stop is over. You're free to leave."
                           : "You're free to go. Thank you for your time.";
  slots["greeting"] =
      officer.personality.demeanor == Demeanor::Friendly  ? "Hi there."
      : officer.personality.demeanor == Demeanor::Serious ? "Excuse me."
                                                          : "Hello.";
  return slots;
}
} // namespace civic_sentinel::high_risk
