#include "civic_sentinel/core/simulation.hpp"

namespace civic_sentinel {
namespace {
bool field(const std::string &s) {
  return s.size() <= 128 && s.find_first_not_of(" \t\r\n") != std::string::npos;
}
bool complete(const VehicleDescription &d) {
  return field(d.make) && field(d.model) && field(d.color);
}
std::string describe(const VehicleDescription &d) {
  return d.color + " " + d.make + " " + d.model;
}
bool sameWatch(const RadioTransmission &m, const PlateWatch &w) {
  return m.stolenAlert && m.stolenAlert->investigationId == w.investigationId &&
         m.subjectId == w.plate && w.issuedAt <= m.sentAt &&
         m.sentAt < w.expiresAt;
}
} // namespace
bool StolenVehicle::valid() const {
  return complete(description) && std::isfinite(alertRadius) &&
         alertRadius > 0 && std::isfinite(observationRange) &&
         observationRange > 0;
}

bool Simulation::eligiblePatrol(const Officer &u,
                                const EntityId &agency) const {
  return u.agencyId == agency && u.state == UnitState::Available &&
         !u.response && !u.restricted() && u.distressId.empty() &&
         u.pursuitIncident.empty() &&
         u.activity != DutyActivity::NeglectingDuty && !cameraNeeded(u);
}

void Simulation::alertPatrol(const CameraSite &site, const CameraSighting &hit,
                             const PlateWatch &w) {
  const auto &theft = *w.stolen;
  std::vector<std::pair<double, EntityId>> nearby;
  for (const auto &[id, u] : o_) {
    double range = distance(u.position, site.position);
    if (range <= theft.alertRadius && eligiblePatrol(u, site.agencyId))
      nearby.emplace_back(range, id);
  }
  std::sort(nearby.begin(), nearby.end());
  for (const auto &[_, id] : nearby) {
    RadioTransmission m;
    m.id = "alpr/" + std::to_string(radio_.size() + 1);
    m.senderId = "dispatch/" + site.agencyId;
    m.recipientId = id;
    m.subjectId = hit.plate;
    m.channel = RadioChannel::Patrol;
    m.priority = TransmissionPriority::Priority;
    m.message = "Possible stolen vehicle near " + site.id + ". Plate " +
                hit.plate + ", " + describe(theft.description) +
                ". Verify plate and vehicle before stopping.";
    m.confidence = hit.confidence;
    m.sentAt = hit.at;
    m.status = TransmissionStatus::Delivered;
    m.stolenAlert = StolenVehicleAlert{
        site.id,           hit.clipId,
        w.investigationId, site.position,
        theft.description, std::min(w.expiresAt, hit.at + site.retention)};
    // This is an unverified dispatch lead. It must not increase a threat score.
    radio_.push_back(m);
    emit({SimulationEventKind::RadioTransmitted, hit.at, m.senderId, id,
          m.message});
    emit(
        {SimulationEventKind::StolenVehicleAlerted, hit.at, m.id, id, site.id});
  }
}

const PlateWatch *Simulation::liveAlert(const RadioTransmission &m,
                                        Tick now) const {
  if (!m.stolenAlert || m.stolenAlert->closed || now < m.sentAt ||
      now < cameras_.clock || now >= m.stolenAlert->expiresAt ||
      m.status != TransmissionStatus::Delivered)
    return nullptr;
  const auto &alert = *m.stolenAlert;
  const auto &s = cameras_.sites.at(alert.siteId);
  if (now < s.updatedAt || now < s.offlineUntil ||
      v_.at(alert.investigationId).state == IncidentState::Resolved)
    return nullptr;
  for (const auto &w : cameras_.watches) {
    if (!w.stolen || !sameWatch(m, w) || now >= w.expiresAt ||
        w.agencyId != s.site.agencyId ||
        w.stolen->description != alert.description)
      continue;
    for (const auto &h : s.sightings)
      if (h.clipId == alert.clipId && h.at == m.sentAt &&
          h.plate == m.subjectId && h.investigationId == w.investigationId &&
          h.verifiedBy.empty())
        return &w;
  }
  return nullptr;
}
std::vector<RadioTransmission> Simulation::stolenAlertsFor(const EntityId &id,
                                                           Tick now) const {
  std::vector<RadioTransmission> result;
  for (const auto &m : radio_)
    if (m.recipientId == id && liveAlert(m, now))
      result.push_back(m);
  return result;
}
bool Simulation::clearPlateWatch(const EntityId &caseId, const EntityId &plate,
                                 Tick now) {
  if (now < cameras_.clock)
    return false;
  for (auto it = cameras_.watches.begin(); it != cameras_.watches.end(); ++it) {
    if (it->investigationId != caseId || it->plate != plate ||
        now < it->issuedAt || now >= it->expiresAt)
      continue;
    for (auto &m : radio_)
      if (sameWatch(m, *it))
        m.stolenAlert->closed = true;
    cameras_.watches.erase(it);
    expireFollows(now);
    emit({SimulationEventKind::PlateWatchCleared, now, caseId, plate, {}});
    return true;
  }
  return false;
}

void Simulation::confirmSighting(CameraState &s, CameraSighting &h,
                                 const PlateWatch &w, const EntityId &actor,
                                 Tick now) {
  h.verifiedBy = actor;
  h.verifiedAt = s.updatedAt = now;
  if (s.puzzle.expiresAt <= now)
    s.puzzle = {};
  if (s.accessUntil <= now) {
    s.guest.clear();
    s.accessUntil = 0;
  }
  auto claim = "Plate " + h.plate + " at " + s.site.id + " tick " +
               std::to_string(h.at) + " clip " + h.clipId;
  if (w.stolen)
    claim += "; description verified: " + describe(w.stolen->description);
  addEvidence(h.investigationId, claim, h.confidence);
  shareKnowledge({actor, h.plate, KnowledgeSource::PlateSighting, claim,
                  h.confidence, now,
                  std::min(w.expiresAt, h.at + s.site.retention) - 1});
  emit({SimulationEventKind::PlateMatchVerified, now, s.site.id, actor,
        h.investigationId});
}

bool Simulation::startStolenVehicleStop(const EntityId &alertId,
                                        const EntityId &actor,
                                        const VehicleObservation &obs,
                                        const EntityId &plate,
                                        const VehicleDescription &description,
                                        Tick now) {
  return verifyStolen(alertId, actor, obs, plate, description, now, false);
}

bool Simulation::beginStolenVehicleFollow(const EntityId &alertId,
                                          const EntityId &actor,
                                          const VehicleObservation &obs,
                                          const EntityId &plate,
                                          const VehicleDescription &description,
                                          Tick now) {
  return verifyStolen(alertId, actor, obs, plate, description, now, true);
}

bool Simulation::verifyStolen(const EntityId &alertId, const EntityId &actor,
                              const VehicleObservation &obs,
                              const EntityId &plate,
                              const VehicleDescription &description, Tick now,
                              bool follow) {
  auto it = std::find_if(radio_.begin(), radio_.end(), [&](const auto &m) {
    return m.id == alertId && m.recipientId == actor && m.stolenAlert;
  });
  if (it == radio_.end())
    return false;
  const auto *watch = liveAlert(*it, now);
  if (!watch)
    return false;
  const auto &u = o_.at(actor);
  if (follow && (!u.hasVehicle || i_.contains(alertId)))
    return false;
  for (const auto &[_, call] : i_)
    if (call.follow && (call.follow->vehicle == obs.vehicleId ||
                        call.follow->driver == obs.driverId ||
                        (call.follow->investigation == watch->investigationId &&
                         call.follow->plate == watch->plate)))
      return false;
  if (!eligiblePatrol(u, watch->agencyId) || !obs.plateVisible ||
      !complete(description) ||
      !(distance(u.position, obs.position) <= watch->stolen->observationRange))
    return false;
  if (plate != watch->plate || description != watch->stolen->description) {
    emit({SimulationEventKind::VehicleDescriptionMismatch, now, alertId, actor,
          "Plate or vehicle differs. No stop."});
    return false;
  }
  TrafficStop stop{obs.driverId,  actor,
                   obs.vehicleId, DocumentStatus::NotRequested,
                   false,         now};
  stop.statedReason = "Verified stolen vehicle report " +
                      watch->investigationId + " / " + plate + " / " +
                      describe(description);
  stop.safeToRelease = false;
  if (!canStartStop(stop))
    return false;
  for (const auto &[_, existing] : t_)
    if (!existing.ended && existing.vehicleId == obs.vehicleId)
      return false;
  auto &s = cameras_.sites.at(it->stolenAlert->siteId);
  auto &hit =
      *std::find_if(s.sightings.begin(), s.sightings.end(), [&](const auto &h) {
        return h.clipId == it->stolenAlert->clipId;
      });
  // Consume all outstanding broadcasts for this report. A new sighting may
  // be dispatched until the host explicitly clears the theft report.
  for (auto &m : radio_)
    if (sameWatch(m, *watch))
      m.stolenAlert->closed = true;
  confirmSighting(s, hit, *watch, actor, now);
  emit({SimulationEventKind::StolenVehicleVerified, now, alertId, actor,
        stop.statedReason});
  if (!follow) {
    activateStop(std::move(stop));
    return true;
  }
  Incident call;
  call.id = alertId;
  call.kind = IncidentKind::TrafficViolation;
  call.position = obs.position;
  call.severity = 3;
  call.reportedAt = now;
  call.state = IncidentState::Active;
  call.assignedOfficerIds.push_back(actor);
  call.follow = VehicleFollow{
      actor, obs.vehicleId, obs.driverId,     watch->investigationId,
      plate, now,           watch->expiresAt, watch->stolen->observationRange};
  i_.emplace(alertId, std::move(call));
  auto &lead = o_.at(actor);
  lead.state = UnitState::Assigned;
  lead.activity = DutyActivity::Patrol;
  lead.resumePatrolAt = 0;
  lead.response = ResponseProgress{alertId, ResponsePhase::EnRoute, now};
  emit({SimulationEventKind::IncidentReported, now, alertId, actor,
        "Verified vehicle follow"});
  emit({SimulationEventKind::VehicleFollowStarted, now, alertId, actor,
        obs.vehicleId});
  return true;
}

bool Simulation::validateAlerts() const {
  for (std::size_t i = 0; i < radio_.size(); ++i) {
    const auto &m = radio_[i];
    if (!m.stolenAlert)
      continue;
    const auto &a = *m.stolenAlert;
    if (!cameras_.sites.contains(a.siteId) || !v_.contains(a.investigationId) ||
        m.id != "alpr/" + std::to_string(i + 1) || !field(m.subjectId) ||
        !field(a.clipId) || !complete(a.description) ||
        m.sentAt >= a.expiresAt || !m.distressIncident.empty() ||
        !m.statusForIncident.empty() ||
        m.status != TransmissionStatus::Delivered ||
        m.channel != RadioChannel::Patrol ||
        m.priority != TransmissionPriority::Priority)
      return false;
    const auto &site = cameras_.sites.at(a.siteId).site;
    if (!site.readsPlates || m.senderId != "dispatch/" + site.agencyId ||
        o_.at(m.recipientId).agencyId != site.agencyId ||
        v_.at(a.investigationId).agencyId != site.agencyId ||
        a.location.x != site.position.x || a.location.y != site.position.y ||
        a.expiresAt - m.sentAt > site.retention)
      return false;
  }
  return true;
}
} // namespace civic_sentinel
