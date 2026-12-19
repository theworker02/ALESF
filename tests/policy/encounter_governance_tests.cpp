#include "civic_sentinel/policy/encounter_governance.hpp"

#include <algorithm>
#include <cassert>

using namespace civic_sentinel;

int main() {
  EncounterGovernance governance;
  const auto decision = governance.assess({.incidentId = "incident",
                                           .officerId = "officer",
                                           .subjectId = "subject",
                                           .communicationPossible = true,
                                           .peerPolicyViolationObserved = true,
                                           .medicalNeedObserved = true,
                                           .reportableActionOccurred = true,
                                           .observedAt = 12});
  assert(decision.seekVoluntaryCompliance);
  assert(decision.intervene);
  assert(decision.requestMedicalAid);
  assert(decision.createReviewRecord);
  assert(std::find(decision.appliedPrinciples.begin(),
                   decision.appliedPrinciples.end(),
                   PolicyPrinciple::MedicalAid) !=
         decision.appliedPrinciples.end());

  const auto urgent = governance.assess({.immediateThreatObserved = true});
  assert(!urgent.seekVoluntaryCompliance);
  const auto review = governance.createReview(
      "review",
      {.incidentId = "incident", .officerId = "officer", .observedAt = 12},
      decision);
  assert(review.policyFactors.size() == decision.appliedPrinciples.size());
}
