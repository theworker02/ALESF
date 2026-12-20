#include "civic_sentinel/core/simulation.hpp"

namespace civic_sentinel {
std::optional<Disposition> Simulation::reviewConduct(std::string_view id,
                                                     const ConductReport &r) {
  auto it = i_.find(std::string(id));
  const auto officer = o_.find(r.officerId);
  if (it == i_.end() || officer == o_.end() || r.subjectId.empty() ||
      !std::isfinite(r.confidence) || r.confidence < 0 || r.confidence > 1 ||
      r.conduct < Conduct::Peaceful || r.conduct > Conduct::Assault ||
      r.source < KnowledgeSource::DirectObservation ||
      r.source > KnowledgeSource::AgencyRecord)
    return std::nullopt;
  auto &call = it->second;
  const auto &unit = officer->second;
  const auto &agency = a_.at(unit.agencyId);
  if (agency.service != Service::Police || !unit.response ||
      unit.response->incidentId != id ||
      unit.response->phase != ResponsePhase::OnScene ||
      r.at < unit.response->updatedAt || r.at < unit.response->check.since ||
      unit.response->check.overdue ||
      (!call.reviews.empty() && r.at < call.reviews.back().report.at))
    return std::nullopt;

  // A warning belongs to this observer, subject and call. Neither repeated
  // complaints nor a different officer's warning can manufacture evidence.
  bool warned = false;
  for (auto prev = call.reviews.rbegin(); prev != call.reviews.rend(); ++prev) {
    const auto &prior = prev->report;
    if (prior.subjectId != r.subjectId || prior.officerId != r.officerId)
      continue;
    if (prior.at == r.at)
      return std::nullopt;
    if (prior.source != KnowledgeSource::DirectObservation)
      continue;
    warned = prior.conduct == Conduct::UnreasonableNoise &&
             (prev->outcome == Disposition::Warn ||
              prev->outcome == Disposition::Cite ||
              prev->outcome == Disposition::CustodyEligible);
    break;
  }

  auto outcome = Disposition::Investigate;
  const char *reason = "verify the report and applicable offense elements";
  const bool direct = r.source == KnowledgeSource::DirectObservation;
  if (r.conduct == Conduct::Peaceful) {
    outcome = Disposition::NoAction;
    reason = "no offense observed";
  } else if (direct && r.conduct == Conduct::LoudSpeech) {
    outcome = Disposition::RequestQuiet;
    reason = "voluntary request only";
  } else if (direct && r.elementsVerified && r.confidence > 0 &&
             r.confidence >= policy_.probableCause) {
    if (r.conduct == Conduct::UnreasonableNoise) {
      outcome = !warned                           ? Disposition::Warn
                : agency.policy.allowNoiseCustody ? Disposition::CustodyEligible
                                                  : Disposition::Cite;
      reason = warned ? "new verified violation after warning"
                      : "first verified noise violation";
    } else if (agency.policy.allowViolenceCustody) {
      outcome = Disposition::CustodyEligible;
      reason = "separate verified violent conduct";
    } else {
      reason = "agency requires further review of violence";
    }
  }
  call.reviews.push_back({r, outcome});
  trace_.push_back({r.at, unit.id, "conduct review", reason, r.confidence});
  emit({SimulationEventKind::ConductReviewed, r.at, call.id, unit.id, reason});
  return outcome;
}

bool Simulation::beginReviewedCustody(std::string_view id,
                                      const ConductReport &r) {
  // Evaluate the submitted facts atomically instead of accepting a cached
  // disposition from a UI, previous incident or restored save.
  if (auto prior = c_.find(r.subjectId); prior != c_.end() &&
      (prior->second.state != CustodyState::Released || prior->second.incidentId == id ||
       prior->second.updatedAt > r.at))
    return false;
  if (reviewConduct(id, r) != Disposition::CustodyEligible)
    return false;
  return importCustody(
      {r.subjectId, r.officerId, std::string(id), CustodyState::Contact, r.at});
}
} // namespace civic_sentinel
