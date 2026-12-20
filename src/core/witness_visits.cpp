#include "civic_sentinel/core/simulation.hpp"
#include <limits>

namespace civic_sentinel {
namespace {
bool validSupport(const InterviewSupport &s) {
  return s.medium >= PromptMedium::Spoken && s.medium <= PromptMedium::Visual &&
         (s.language.empty() ? s.medium != PromptMedium::Spoken :
          s.language.size() <= 64 && s.language.find_first_not_of(
              "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") == EntityId::npos);
}
bool fraction(double x) { return x >= 0 && x <= 1; }
VisitOutcome response(const WitnessContact &c, double empathy, double trust) {
  if (!c.present)
    return VisitOutcome::Absent;
  if (c.choice == WitnessChoice::Decline)
    return VisitOutcome::Declined;
  if (c.choice == WitnessChoice::Later)
    return VisitOutcome::Reschedule;
  if (c.interpreterNeeded)
    return VisitOutcome::NeedsInterpreter;
  if (!c.privateSetting)
    return VisitOutcome::NeedsPrivacy;
  if (c.choice == WitnessChoice::Automatic) {
    const double readiness =
        c.willingness + .2 * (empathy - .5) + trust - .55 * c.distress;
    if (readiness < .15)
      return VisitOutcome::Declined;
    if (readiness < .4 || c.distress > .85)
      return VisitOutcome::Reschedule;
  }
  return c.account.find_first_not_of(" \t\r\n") == std::string::npos
             ? VisitOutcome::NoRecall
             : VisitOutcome::Statement;
}
const char *reply(VisitOutcome result) {
  switch (result) {
  case VisitOutcome::Declined:
    return "I don't want to give a statement.";
  case VisitOutcome::Reschedule:
    return "Can we talk another time?";
  case VisitOutcome::NeedsPrivacy:
    return "Can we speak somewhere private?";
  case VisitOutcome::NeedsInterpreter:
    return "I'd like an interpreter.";
  case VisitOutcome::NoRecall:
    return "I can't remember anything else.";
  default:
    return "";
  }
}
} // namespace

std::optional<PromptMedium> Simulation::suggestedMedium(const EntityId &id) const {
  auto it=i_.find(id);
  if(it==i_.end()||!it->second.visit)return {};
  const auto &visit=*it->second.visit;
  if(visit.support)return visit.support->medium;
  const WitnessVisit *latest=nullptr;
  EntityId latestId;
  for(const auto &[key,c]:i_){
    if(key==id||!c.visit||c.visit->witness!=visit.witness||c.visit->investigation!=visit.investigation||
       c.visit->outcome==VisitOutcome::Pending||c.visit->contactedAt>it->second.reportedAt)continue;
    if(!latest||latest->contactedAt<c.visit->contactedAt||
       (latest->contactedAt==c.visit->contactedAt&&key>latestId)){latest=&*c.visit;latestId=key;}
  }
  return latest?latest->preference:std::nullopt;
}
bool Simulation::scheduleWitnessVisit(const EntityId &id,
                                      const EntityId &caseId,
                                      const EntityId &person, VisitPlace place,
                                      Position location, Tick due) {
  auto file = v_.find(caseId);
  if (id.empty() || i_.contains(id) || person.empty() || file == v_.end() ||
      file->second.state == IncidentState::Resolved ||
      a_.at(file->second.agencyId).service != Service::Police ||
      !std::isfinite(location.x) || !std::isfinite(location.y) ||
      place < VisitPlace::Scene || place > VisitPlace::Station)
    return false;
  for (const auto &r : referrals_)
    if (r.caseId == caseId)
      return false;
  for (const auto &[_, call] : i_)
    if (call.visit && call.visit->witness == person &&
        call.visit->investigation == caseId &&
        (call.visit->outcome == VisitOutcome::Pending ||
         call.visit->contactedAt > due))
      return false;
  Incident call;
  call.id = id;
  call.kind = IncidentKind::WitnessVisit;
  call.position = location;
  call.reportedAt = due;
  call.visit = WitnessVisit{caseId, person, place};
  i_.emplace(id, std::move(call));
  emit({SimulationEventKind::VisitScheduled, due, id, caseId,
        "Witness contact scheduled"});
  return true;
}

bool Simulation::requestInterviewSupport(const EntityId &id, const EntityId &actor,
                                         EntityId language, PromptMedium medium, Tick now) {
  InterviewSupport request{std::move(language), medium, now};
  if (!validSupport(request) || !onScene(id, actor, now))
    return false;
  auto &visit = i_.at(id).visit;
  if (!visit || visit->outcome != VisitOutcome::Pending || visit->support)
    return false;
  visit->support = request;
  emit({SimulationEventKind::InterviewSupportRequested, now, id, actor, request.language});
  return true;
}

std::optional<VisitOutcome>
Simulation::interviewWitness(const EntityId &id, const EntityId &actor,
                             const WitnessContact &c, Tick now) {
  auto it = i_.find(id);
  if (it == i_.end() || !it->second.visit || !o_.contains(actor) ||
      !fraction(c.willingness) || !fraction(c.distress) ||
      !fraction(c.reliability) || c.choice < WitnessChoice::Automatic ||
      c.choice > WitnessChoice::Later || c.account.size() > 4096)
    return std::nullopt;
  auto &call = it->second;
  auto &visit = *call.visit;
  if(c.futurePreference && (*c.futurePreference<PromptMedium::Spoken||*c.futurePreference>PromptMedium::Visual))
    return {};
  auto &file = v_.at(visit.investigation);
  auto &u = o_.at(actor);
  if (call.state != IncidentState::Active ||
      visit.outcome != VisitOutcome::Pending ||
      file.state == IncidentState::Resolved || u.agencyId != file.agencyId ||
      u.restricted() || !u.distressId.empty() || !u.pursuitIncident.empty() ||
      !u.response || u.response->incidentId != id ||
      u.response->updatedAt > now ||
      (!call.reviews.empty() && call.reviews.back().report.at > now) ||
      u.response->check.overdue || u.response->check.since > now ||
      u.response->phase != ResponsePhase::OnScene ||
      distance(u.position, call.position) > 5)
    return std::nullopt;
  // The host confirms delivery for this reply only. Never persist a live connection.
  if (now < visit.roleAt || visit.role==InterviewRole::PermissionPending ||
      visit.role==InterviewRole::Refused) return std::nullopt;
  if (visit.support) {
    const auto &need = *visit.support;
    if (now < need.requestedAt)
      return std::nullopt;
    if (c.present && c.choice != WitnessChoice::Decline && c.choice != WitnessChoice::Later) {
      if (c.interpreterNeeded || (!need.language.empty() &&
          (c.interpretedLanguage != need.language || c.provider.size() > 256 ||
           c.provider.find_first_not_of(" \t\r\n") == EntityId::npos)))
        return VisitOutcome::NeedsInterpreter;
      if (c.deliveredMedium != need.medium || !c.comprehensionConfirmed)
        return VisitOutcome::NeedsAccessiblePrompt;
    }
  }
  double trust = 0;
  for (const auto &memory : memoriesFor(actor, visit.witness))
    if (memory.recordedAt <= now)
      trust += memory.trustDelta;
  auto result =
      response(c, u.personality.empathy, std::clamp(trust, -.25, .25));
  const auto prior =
      std::find_if(file.witnesses.rbegin(), file.witnesses.rend(),
                   [&](const auto &w) { return w.witnessId == visit.witness; });
  const bool followUp = prior != file.witnesses.rend();
  if (followUp && (std::max(prior->recordedAt, prior->confirmedAt) > now ||
                   (visit.clarification && &*prior != &file.witnesses.at(*visit.clarification))))
    return std::nullopt;
  const bool given = result == VisitOutcome::Statement;
  if (given && followUp && prior->account != c.account)
    result = VisitOutcome::Revised;
  visit.outcome = result;
  if(c.present&&result!=VisitOutcome::Declined)visit.preference=c.futurePreference;
  visit.contactedAt = now;
  visit.interviewer = actor;
  if (c.present) {
    emit({SimulationEventKind::OfficerDialogue, now, actor, visit.witness,
          followUp ? "How are you doing since we last spoke? May we follow up?"
                   : "Would you be willing to talk about what happened?"});
    if (given || result == VisitOutcome::NoRecall)
      emit({SimulationEventKind::OfficerDialogue, now, actor, visit.witness,
            followUp ? "What would you like to add or correct?"
                     : "What do you remember in your own words?"});
    emit({SimulationEventKind::WitnessDialogue, now, visit.witness, actor,
          given ? c.account : reply(result)});
    recordEncounter({actor, visit.witness, now, "Witness contact " + id,
                     given ? .05 : 0, false});
  }
  if (given) {
    visit.statement = file.witnesses.size();
    recordWitness(visit.investigation,
                  {visit.witness, c.account, c.reliability, now});
    shareKnowledge({actor, visit.investigation,
                    KnowledgeSource::WitnessInterview, c.account, c.reliability,
                    now, std::numeric_limits<Tick>::max()});
  }
  emit({SimulationEventKind::WitnessVisitCompleted, now, id, actor,
        result == VisitOutcome::Absent ? "No answer"
        : given                        ? "Account recorded"
                                       : "No statement"});
  if (!resolveIncident(id, now))
    return std::nullopt;
  return result;
}

bool Simulation::cancelWitnessVisit(const EntityId &id, Tick now) {
  auto it = i_.find(id);
  if (it == i_.end() || !it->second.visit ||
      (it->second.visit->support && it->second.visit->support->requestedAt > now) ||
      it->second.visit->outcome != VisitOutcome::Pending)
    return false;
  auto &call = it->second;
  for (const auto &officer : call.assignedOfficerIds) {
    const auto &u = o_.at(officer);
    if (u.response->updatedAt > now || !u.pursuitIncident.empty() ||
        !u.distressId.empty())
      return false;
  }
  for (const auto &officer : call.assignedOfficerIds) {
    auto &u = o_.at(officer);
    u.response.reset();
    u.state = UnitState::Available;
  }
  call.assignedOfficerIds.clear();
  call.visit->outcome = VisitOutcome::Cancelled;
  call.state = IncidentState::Resolved;
  call.resolvedAt = call.visit->contactedAt = now;
  emit({SimulationEventKind::IncidentResolved,
        now,
        id,
        {},
        "Witness visit cancelled"});
  return true;
}

bool Simulation::validateVisit(const Incident &call, Tick now) const {
  if (!call.visit)
    return call.kind != IncidentKind::WitnessVisit;
  const auto &v = *call.visit;
  if (v.preference && (*v.preference<PromptMedium::Spoken || *v.preference>PromptMedium::Visual))return false;
  if (v.support && (!validSupport(*v.support) || v.support->requestedAt < call.reportedAt ||
                    v.support->requestedAt > now ||
                    (v.outcome != VisitOutcome::Pending && v.support->requestedAt > v.contactedAt)))
    return false;
  if (call.kind != IncidentKind::WitnessVisit || call.follow ||
      !v_.contains(v.investigation) || v.witness.empty() ||
      !std::isfinite(call.position.x) || !std::isfinite(call.position.y) ||
      v.place < VisitPlace::Scene || v.place > VisitPlace::Station ||
      v.outcome < VisitOutcome::Pending ||
      v.outcome > VisitOutcome::Cancelled ||
      call.assignedOfficerIds.size() > 1 || !call.requiresPolice ||
      call.coverRequested || call.requiresFire || call.requiresMedical ||
      call.requiresTow || call.safety.interval || call.safety.requirePair)
    return false;
  const auto &file = v_.at(v.investigation);
  if (v.role<InterviewRole::Witness || v.role>InterviewRole::Refused ||
      v.roleAt>now || (v.role!=InterviewRole::Witness && v.roleAt<call.reportedAt) ||
      (v.clarification && (*v.clarification>=file.witnesses.size() ||
       file.witnesses[*v.clarification].witnessId!=v.witness)) ||
      (v.statement && (v.role==InterviewRole::Refused || v.role==InterviewRole::PermissionPending)))
    return false;
  for (const auto &id : call.assignedOfficerIds)
    if (o_.at(id).agencyId != file.agencyId || id == v.witness)
      return false;
  if (v.outcome == VisitOutcome::Pending)
    return call.state != IncidentState::Resolved && !v.statement &&
           v.interviewer.empty() && !v.contactedAt;
  if (call.state != IncidentState::Resolved || call.resolvedAt != v.contactedAt)
    return false;
  if (v.outcome == VisitOutcome::Cancelled)
    return v.interviewer.empty() && !v.statement;
  if (!o_.contains(v.interviewer) ||
      o_.at(v.interviewer).agencyId != file.agencyId ||
      v.contactedAt < call.reportedAt)
    return false;
  if (v.outcome != VisitOutcome::Statement &&
      v.outcome != VisitOutcome::Revised)
    return !v.statement;
  return v.statement && *v.statement < file.witnesses.size() &&
         file.witnesses[*v.statement].witnessId == v.witness &&
         file.witnesses[*v.statement].recordedAt == v.contactedAt;
}
} // namespace civic_sentinel
