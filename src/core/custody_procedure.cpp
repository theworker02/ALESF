#include "civic_sentinel/core/simulation.hpp"
#include <algorithm>
#include <limits>
#include <set>

namespace civic_sentinel {
namespace {
bool label(const EntityId &s) {
  return s.size() <= 1024 && s.find_first_not_of(" \t\r\n") != s.npos &&
         s.find('\0') == s.npos;
}
bool contains(const std::vector<EntityId> &v, const EntityId &key) {
  return std::find(v.begin(), v.end(), key) != v.end();
}
bool goodLabels(const std::vector<EntityId> &v) {
  return std::all_of(v.begin(), v.end(), label) &&
         std::set<EntityId>(v.begin(), v.end()).size() == v.size();
}
bool due(const CustodyProcedure &p, Tick now) { return p.due && now >= p.due; }
bool seated(const CustodyProcedure &p) {
  return !p.legs.empty() && !p.legs.back().interrupted;
}
} // namespace
CustodyRecord *Simulation::activeProcedure(const EntityId &id, Tick now) {
  auto it = c_.find(id);
  if (it == c_.end() || !it->second.procedure || it->second.updatedAt > now ||
      it->second.state >= CustodyState::Booked ||
      !onScene(it->second.incidentId, it->second.officerId, now))
    return nullptr;
  return &it->second;
}
bool Simulation::explainGrounds(const EntityId &person, EntityId grounds,
                                Tick interval, Tick now) {
  if (!c_.contains(person) || !label(grounds) || !interval ||
      interval > std::numeric_limits<Tick>::max() - now)
    return false;
  auto &r = c_.at(person);
  if (r.procedure || r.state != CustodyState::Contact || r.updatedAt > now ||
      !onScene(r.incidentId, r.officerId, now))
    return false;
  auto &p = r.procedure.emplace();
  p.grounds = grounds;
  p.interval = interval;
  r.updatedAt = now;
  emit({SimulationEventKind::GroundsPresented, now, person, r.officerId,
        grounds});
  return true;
}
bool Simulation::clarifyGrounds(const EntityId &id, Understanding result,
                                Tick now) {
  auto *r = activeProcedure(id, now);
  if (!r || r->state > CustodyState::Negotiating ||
      result < Understanding::Awaiting || result > Understanding::Understood)
    return false;
  r->procedure->understanding = result;
  r->updatedAt = now;
  if (result != Understanding::Understood)
    emit({SimulationEventKind::CommunicationNeeded, now, id, r->officerId,
          result == Understanding::NeedsInterpreter ? "interpreter"
          : result == Understanding::Rephrase       ? "rephrase"
                                                    : "wait"});
  return true;
}
bool Simulation::proposeSurrender(const EntityId &id, EntityId terms,
                                  Tick now) {
  auto *r = activeProcedure(id, now);
  if (!r || !label(terms) || r->state > CustodyState::Negotiating ||
      !r->procedure->offer.empty())
    return false;
  if (r->state == CustodyState::Contact &&
      !transitionCustody(id, CustodyState::Negotiating, now))
    return false;
  r->procedure->offer = terms;
  r->updatedAt = now;
  emit({SimulationEventKind::TermsProposed, now, id, r->officerId, terms});
  return true;
}
bool Simulation::answerSurrender(const EntityId &id, const EntityId &terms,
                                 bool accepts, Tick now) {
  auto *r = activeProcedure(id, now);
  if (!r || terms.empty() || r->procedure->offer != terms ||
      r->state != CustodyState::Negotiating ||
      (accepts && r->procedure->understanding != Understanding::Understood))
    return false;
  r->procedure->offer.clear();
  r->updatedAt = now;
  if (!accepts)
    return true;
  r->procedure->agreement = terms;
  return transitionCustody(id, CustodyState::Surrendered, now);
}
bool Simulation::handoffCustody(const EntityId &id, const EntityId &from,
                                const EntityId &to, Tick now) {
  if (!c_.contains(id) || from == to)
    return false;
  auto &r = c_.at(id);
  if (!r.procedure || r.officerId != from || r.updatedAt > now ||
      r.state >= CustodyState::Booked || !onScene(r.incidentId, to, now) ||
      !o_.at(to).canTransport ||
      (r.state == CustodyState::Transporting && seated(*r.procedure)))
    return false;
  r.procedure->formerOwners.push_back(from);
  r.officerId = to;
  r.updatedAt = now;
  ensureCamera(o_.at(to), now);
  releaseCamera(o_.at(from), now);
  emit({SimulationEventKind::CustodyHandoff, now, id, to, from});
  return true;
}
bool Simulation::verifyRestraint(const EntityId &id, bool applied, bool fit,
                                 bool welfare, Tick now) {
  auto *r = activeProcedure(id, now);
  if (!r || r->state != CustodyState::Surrendered ||
      r->procedure->interval > std::numeric_limits<Tick>::max() - now)
    return false;
  r->updatedAt = now;
  if (!applied || !fit || !welfare) {
    emit({SimulationEventKind::RestraintAdjustment, now, id, r->officerId,
          "verification pending"});
    return false;
  }
  auto &p = *r->procedure;
  p.verified = true;
  p.due = now + p.interval;
  return transitionCustody(id, CustodyState::Detained, now);
}
void Simulation::monitorCustody(Tick now) {
  std::set<EntityId> ids;
  for (const auto &[id, r] : c_)
    if (r.procedure)
      ids.insert(id);
  for (const auto &id : ids) {
    auto &r = c_.at(id);
    if (!r.procedure || r.state < CustodyState::Detained ||
        r.state >= CustodyState::Booked || r.updatedAt > now)
      continue;
    auto &p = *r.procedure;
    if (due(p, now) && !p.overdue) {
      p.overdue = true;
      r.updatedAt = now;
      emit({SimulationEventKind::WelfareDue, now, id, r.officerId,
            "confirm welfare"});
    }
    if (seated(p) && vehicle_.at(p.legs.back().vehicle).immobilized)
      disruptTransport(id, p.legs.back().vehicle, now);
  }
}
bool Simulation::checkDetainee(const EntityId &id, const EntityId &monitor,
                               WelfareResponse response, Tick now) {
  auto *r = activeProcedure(id, now);
  if (!r || r->state < CustodyState::Detained || r->officerId != monitor ||
      response < WelfareResponse::Well ||
      response > WelfareResponse::Distress ||
      r->procedure->interval > std::numeric_limits<Tick>::max() - now)
    return false;
  auto &p = *r->procedure;
  if (!p.checks.empty() && p.checks.back().at >= now)
    return false;
  if (response != WelfareResponse::Well &&
      i_.at(r->incidentId).careRequestedBy.empty() &&
      !requestCare(r->incidentId, monitor, now))
    return false;
  p.checks.push_back({now, monitor, response});
  p.overdue = false;
  p.due = now + p.interval;
  r->updatedAt = now;
  return true;
}
bool Simulation::reviseSearchPolicy(const EntityId &agency, unsigned revision,
                                    std::vector<EntityId> areas,
                                    std::vector<EntityId> excluded, Tick now) {
  if (!a_.contains(agency) || a_.at(agency).service != Service::Police ||
      !goodLabels(areas) || !goodLabels(excluded))
    return false;
  auto &p = a_.at(agency).policy;
  if (revision <= p.searchRevision)
    return false;
  p.searchRevision = revision;
  p.searchableAreas = std::move(areas);
  p.excludedItems = std::move(excluded);
  emit({SimulationEventKind::SearchPolicyChanged,
        now,
        agency,
        {},
        "previous search grants revoked"});
  return true;
}
bool Simulation::inventoryProperty(const EntityId &id, PropertyEntry item,
                                   Tick now) {
  auto *r = activeProcedure(id, now);
  if (!r || r->state != CustodyState::Detained || !label(item.item) ||
      !item.revision || item.returned || r->procedure->receiptOffered)
    return false;
  auto &p = a_.at(o_.at(r->officerId).agencyId).policy;
  if (item.revision != p.searchRevision ||
      !contains(p.searchableAreas, item.area) ||
      contains(p.excludedItems, item.item))
    return false;
  for (const auto &[_, other] : c_)
    if (other.procedure && other.state != CustodyState::Released)
      for (const auto &entry : other.procedure->property)
        if (entry.item == item.item)
          return false;
  bool evidence = false;
  for (const auto &[key, f] : v_)
    for (const auto &e : f.exhibits)
      if (e.id == item.item) {
        if (key != item.exhibitCase || !e.returnedTo.empty() ||
            e.holder() != r->officerId || e.collectedAt > now)
          return false;
        evidence = true;
      }
  if (evidence != !item.exhibitCase.empty())
    return false;
  r->procedure->property.push_back(std::move(item));
  r->updatedAt = now;
  return true;
}
bool Simulation::offerReceipt(const EntityId &id, std::size_t count,
                              bool signedReceipt, Tick now) {
  auto *r = activeProcedure(id, now);
  if (!r || r->state != CustodyState::Detained ||
      r->procedure->receiptOffered || r->procedure->property.size() != count)
    return false;
  r->procedure->receiptOffered = true;
  r->procedure->signedReceipt = signedReceipt;
  r->updatedAt = now;
  emit({SimulationEventKind::PropertyReceipt, now, id, r->officerId,
        signedReceipt ? "signed" : "unsigned"});
  return true;
}
void Simulation::reconcileRelease(CustodyRecord &r, Tick now) {
  if (!r.procedure || r.procedure->released)
    return;
  auto &p = *r.procedure;
  for (auto &e : p.property)
    if (e.exhibitCase.empty()) {
      for (const auto &[key, file] : v_)
        for (const auto &ex : file.exhibits)
          if (ex.id == e.item)
            e.exhibitCase = key;
      e.returned = e.exhibitCase.empty();
    }
  p.released = true;
  p.overdue = false;
  emit({SimulationEventKind::ReleaseReceipt, now, r.civilianId, r.officerId,
        "property reconciled"});
}

bool Simulation::boardTransport(const EntityId &id, const EntityId &vehicle,
                                EntityId seat, bool secured, Tick now) {
  auto *r = activeProcedure(id, now);
  if (!r || !secured || !vehicle_.contains(vehicle) ||
      r->state < CustodyState::Detained || !label(seat))
    return false;
  auto &p = *r->procedure;
  const auto &car = vehicle_.at(vehicle);
  if (!p.receiptOffered || !p.verified || due(p, now) || seated(p) ||
      car.immobilized || car.assignedActorId != r->officerId ||
      car.agencyId != o_.at(r->officerId).agencyId ||
      !o_.at(r->officerId).canTransport || !contains(car.custodySeats, seat) ||
      (!p.checks.empty() && p.checks.back().response != WelfareResponse::Well))
    return false;
  for (const auto &[_, other] : c_)
    if (other.procedure && other.state == CustodyState::Transporting &&
        seated(*other.procedure)) {
      const auto &leg = other.procedure->legs.back();
      if (leg.vehicle == vehicle && leg.seat == seat)
        return false;
    }
  p.legs.push_back({vehicle, seat, now});
  r->updatedAt = now;
  return r->state == CustodyState::Transporting ||
         transitionCustody(id, CustodyState::Transporting, now);
}
bool Simulation::disruptTransport(const EntityId &id, const EntityId &vehicle,
                                  Tick now) {
  if (!c_.contains(id))
    return false;
  auto &r = c_.at(id);
  if (!r.procedure || r.updatedAt > now ||
      r.state != CustodyState::Transporting || !seated(*r.procedure) ||
      r.procedure->legs.back().vehicle != vehicle)
    return false;
  vehicle_.at(vehicle).immobilized = true;
  for (auto &[person, other] : c_)
    if (other.state == CustodyState::Transporting && other.procedure &&
        seated(*other.procedure) &&
        other.procedure->legs.back().vehicle == vehicle) {
      other.procedure->legs.back().interrupted = true;
      other.updatedAt = now;
      emit({SimulationEventKind::TransportReplacement, now, person,
            other.officerId, vehicle});
    }
  return true;
}
bool Simulation::acceptBooking(const EntityId &id, EntityId facility,
                               bool arrived, bool identityVerified,
                               std::size_t count, bool accepted, Tick now) {
  auto *r = activeProcedure(id, now);
  if (!r || !label(facility) || !arrived || !identityVerified || !accepted ||
      r->state != CustodyState::Transporting)
    return false;
  auto &p = *r->procedure;
  if (!seated(p) || vehicle_.at(p.legs.back().vehicle).immobilized ||
      due(p, now) || p.property.size() != count ||
      (!p.checks.empty() && p.checks.back().response != WelfareResponse::Well))
    return false;
  p.facility = facility;
  if (!transitionCustody(id, CustodyState::Booked, now))
    return false;
  emit({SimulationEventKind::BookingAccepted, now, id, facility, r->officerId});
  return true;
}
bool Simulation::submitCustodyReview(const EntityId &id, EntityId supervisor,
                                     EntityId recording, EntityId reason,
                                     Tick now) {
  if (!c_.contains(id) || !o_.contains(supervisor) ||
      !o_.at(supervisor).canSupervise() || recording.empty() == reason.empty())
    return false;
  auto &r = c_.at(id);
  if (!r.procedure || r.updatedAt > now || !r.procedure->reviewer.empty() ||
      supervisor == r.officerId ||
      contains(r.procedure->formerOwners, supervisor) ||
      o_.at(supervisor).agencyId != o_.at(r.officerId).agencyId)
    return false;
  if (recording.empty()) {
    if (!label(reason))
      return false;
  } else if (std::none_of(
                 recordings_.begin(), recordings_.end(), [&](const auto &clip) {
                   return clip.recordingId == recording &&
                          clip.officerId == r.officerId && clip.end <= now &&
                          clip.end >= i_.at(r.incidentId).reportedAt;
                 }))
    return false;
  auto &p = *r.procedure;
  p.recording = recording;
  p.missingReason = reason;
  p.reviewer = supervisor;
  const auto &work = i_.at(r.incidentId).work;
  p.aidAttempts = work ? work->aid.size() : 0;
  r.updatedAt = now;
  emit({SimulationEventKind::PostActionReview, now, id, supervisor,
        "review requested"});
  return true;
}
bool Simulation::decideCustodyReview(const EntityId &id,
                                     const EntityId &supervisor,
                                     EntityId finding, Tick now) {
  if (!c_.contains(id) || !o_.contains(supervisor) ||
      !o_.at(supervisor).canSupervise() || !label(finding))
    return false;
  auto &r = c_.at(id);
  if (!r.procedure || r.updatedAt > now ||
      r.procedure->reviewer != supervisor || !r.procedure->disposition.empty())
    return false;
  r.procedure->disposition = std::move(finding);
  r.updatedAt = now;
  emit({SimulationEventKind::PostActionReview, now, id, supervisor,
        "review complete"});
  return true;
}
bool Simulation::validateProcedures(Tick now) const {
  std::set<std::pair<EntityId, EntityId>> seats;
  for (const auto &[_, v] : vehicle_)
    if (!goodLabels(v.custodySeats))
      return false;
  auto validate = [&](const CustodyRecord &r) {
    if (!r.procedure)
      return true;
    const auto &p = *r.procedure;
    if (!label(p.grounds) || !p.interval || r.updatedAt > now ||
        p.understanding < Understanding::Awaiting ||
        p.understanding > Understanding::Understood ||
        p.released != (r.state == CustodyState::Released) ||
        (p.signedReceipt && !p.receiptOffered) ||
        (p.overdue && (!p.due || p.due > now)) ||
        (r.state >= CustodyState::Detained && r.state <= CustodyState::Booked &&
         (!p.verified || !p.due ||
          p.understanding != Understanding::Understood)) ||
        (r.state == CustodyState::Booked) != !p.facility.empty() ||
        ((r.state == CustodyState::Transporting ||
          r.state == CustodyState::Booked) &&
         (!p.receiptOffered || p.legs.empty())))
      return false;
    if (!p.reviewer.empty() && (!o_.contains(p.reviewer) ||
                                p.recording.empty() == p.missingReason.empty()))
      return false;
    for (const auto &owner : p.formerOwners)
      if (!o_.contains(owner))
        return false;
    Tick last = 0;
    for (const auto &check : p.checks) {
      if (!o_.contains(check.monitor) || check.at < last ||
          check.at > r.updatedAt || check.response < WelfareResponse::Well ||
          check.response > WelfareResponse::Distress)
        return false;
      last = check.at;
    }
    std::set<EntityId> items;
    for (const auto &e : p.property) {
      if (!label(e.item) || !items.insert(e.item).second || !e.revision ||
          !label(e.area) || e.returned != (p.released && e.exhibitCase.empty()))
        return false;
      if (!e.exhibitCase.empty() &&
          (!v_.contains(e.exhibitCase) ||
           std::none_of(v_.at(e.exhibitCase).exhibits.begin(),
                        v_.at(e.exhibitCase).exhibits.end(),
                        [&](const auto &ex) { return ex.id == e.item; })))
        return false;
    }
    for (const auto &leg : p.legs) {
      if (!vehicle_.contains(leg.vehicle) || leg.boarded > r.updatedAt ||
          !contains(vehicle_.at(leg.vehicle).custodySeats, leg.seat) ||
          (&leg != &p.legs.back() && !leg.interrupted))
        return false;
    }
    if (r.state == CustodyState::Transporting && seated(p) &&
        !seats.emplace(p.legs.back().vehicle, p.legs.back().seat).second)
      return false;
    return true;
  };
  for (const auto &[_, r] : c_)
    if (!validate(r))
      return false;
  for (const auto &r : releasedEpisodes_)
    if (!validate(r))
      return false;
  return true;
}
} // namespace civic_sentinel
