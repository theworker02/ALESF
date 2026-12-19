#include "civic_sentinel/runtime/stop_director.hpp"
namespace civic_sentinel::high_risk {
bool StopDirector::beginRoutine(const VehicleObservation &car, Tick now) {
  auto unit = city_.officers().find(lead_);
  if (current(Layer::Routine) != State::Done || now < routineTime_ ||
      unit == city_.officers().end() ||
      unit->second.state != UnitState::Available || unit->second.restricted() ||
      !unit->second.hasVehicle || !unit->second.distressId.empty() ||
      city_.agencies().at(unit->second.agencyId).service != Service::Police ||
      car.driverId.empty() || car.driverId == lead_ || car.vehicleId.empty() ||
      !std::isfinite(car.speedKph) || !std::isfinite(car.postedLimitKph) ||
      car.speedKph < 0 || car.postedLimitKph < 0 ||
      !city_.assessTrafficViolation(unit->second, car).initiateStop)
    return false;
  driver_ = car.driverId;
  vehicle_ = car.vehicleId;
  grounds_ = car.unsafeManeuver  ? "an unsafe maneuver"
             : car.cutOffOfficer ? "an unsafe lane change"
                                 : "speeding";
  routineTime_ = now;
  holding_ = opened_ = protective_ = false;
  set(State::LE_ROUTINE_VERIFY);
  return true;
}
Slots StopDirector::routineSlots(Slots slots) const {
  if (current(Layer::Routine) == State::Done)
    return {};
  slots["reason"] = grounds_;
  slots["unit_id"] = lead_;
  const auto &unit = city_.officers().at(lead_);
  slots["officer"] = unit.name;
  slots["agency"] = city_.agencies().at(unit.agencyId).name;
  return slots;
}
bool StopDirector::advanceRoutine(std::string_view event, Tick now, EntityId id,
                                  Credits fine) {
  using enum State;
  auto state = current(Layer::Routine);
  auto dest = next(state, event);
  if (!dest || now < routineTime_)
    return false;
  auto unit = city_.officers().find(lead_);
  if (unit == city_.officers().end() || unit->second.restricted() ||
      !unit->second.distressId.empty())
    return false;
  if (opened_) {
    auto it = city_.trafficStops().find(driver_);
    if (it == city_.trafficStops().end())
      return false;
    const auto &stop = it->second;
    if (stop.updatedAt > now)
      return false;
    if (state == LE_ROUTINE_DECIDE &&
        (!stop.trafficCaseIds.empty() ||
         stop.documents != DocumentStatus::Presented))
      return false;
  } else if (unit->second.state != UnitState::Available)
    return false;
  if (*dest == LE_ROUTINE_SIGNAL) {
    TrafficStop stop{};
    stop.civilianId = driver_;
    stop.officerId = lead_;
    stop.vehicleId = vehicle_;
    stop.statedReason = grounds_;
    stop.updatedAt = now;
    if (!city_.startTrafficStop(std::move(stop), true))
      return false;
    started_ = now;
    opened_ = true;
  }
  if (*dest == LE_ROUTINE_LICENSE &&
      !city_.requestStopDocuments(driver_, lead_, now))
    return false;
  if (state == LE_ROUTINE_LICENSE && event == "Shown") {
    if (!city_.setStopSafeToRelease(driver_, false, now))
      return false;
    holding_ = true;
  }
  if (*dest == LE_ROUTINE_RECORDS &&
      !city_.submitDocuments(driver_, DocumentStatus::Presented, now))
    return false;
  if (event == "Refused" &&
      !city_.submitDocuments(driver_, DocumentStatus::Refused, now))
    return false;
  if (event == "Mismatch" &&
      !city_.submitDocuments(driver_, DocumentStatus::Invalid, now))
    return false;
  if (*dest == LE_ROUTINE_CITATION &&
      !city_.recordTrafficAction(id, driver_, lead_, TrafficAction::Citation,
                                 grounds_, now, fine))
    return false;
  if (*dest == LE_ROUTINE_RETURN && !holding_)
    return false;
  if (*dest == LE_ROUTINE_RELEASE) {
    if (holding_ && state != LE_ROUTINE_RETURN)
      return false;
    if (!city_.setStopSafeToRelease(driver_, true, now))
      return false;
    holding_ = false;
  }
  if (*dest == Done) {
    if (!city_.endTrafficStop(driver_, now))
      return false;
    layers_[static_cast<size_t>(Layer::Routine)] = Done;
  } else
    set(*dest);
  routineTime_ = now;
  return true;
}
} // namespace civic_sentinel::high_risk
