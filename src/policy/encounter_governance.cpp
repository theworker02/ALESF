#include "civic_sentinel/policy/encounter_governance.hpp"

namespace civic_sentinel {
EncounterGovernanceDecision
EncounterGovernance::assess(const EncounterGovernanceFacts &facts) const {
  EncounterGovernanceDecision result;
  result.appliedPrinciples.push_back(PolicyPrinciple::PreserveLife);
  result.seekVoluntaryCompliance = policy_.prioritizeVoluntaryCompliance &&
                                   facts.communicationPossible &&
                                   !facts.immediateThreatObserved;
  if (result.seekVoluntaryCompliance)
    result.appliedPrinciples.push_back(
        PolicyPrinciple::SeekVoluntaryCompliance);

  result.intervene = policy_.requireInterventionForPolicyViolation &&
                     facts.peerPolicyViolationObserved;
  if (result.intervene)
    result.appliedPrinciples.push_back(PolicyPrinciple::DutyToIntervene);

  result.requestMedicalAid =
      policy_.requireMedicalAidWhenObserved && facts.medicalNeedObserved;
  if (result.requestMedicalAid)
    result.appliedPrinciples.push_back(PolicyPrinciple::MedicalAid);

  result.createReviewRecord = policy_.requireIncidentReview &&
                              (facts.reportableActionOccurred ||
                               result.intervene || result.requestMedicalAid);
  if (result.createReviewRecord)
    result.appliedPrinciples.push_back(PolicyPrinciple::DocumentAndReview);

  if (facts.officerAttacked)
    result.rationale = "Immediate safety response remains subject to review.";
  else if (result.seekVoluntaryCompliance)
    result.rationale =
        "Communication is available; voluntary compliance is preferred.";
  else
    result.rationale = "No safe voluntary-compliance opportunity was observed.";
  return result;
}

EncounterReviewRecord EncounterGovernance::createReview(
    std::string id, const EncounterGovernanceFacts &facts,
    const EncounterGovernanceDecision &decision) const {
  return {std::move(id),    facts.incidentId,           facts.officerId,
          facts.observedAt, decision.appliedPrinciples, decision.rationale};
}
} // namespace civic_sentinel
