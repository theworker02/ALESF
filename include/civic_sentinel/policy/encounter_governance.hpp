#pragma once

#include "civic_sentinel/core/simulation.hpp"

#include <string>
#include <vector>

namespace civic_sentinel {

enum class PolicyPrinciple {
  PreserveLife,
  SeekVoluntaryCompliance,
  DutyToIntervene,
  MedicalAid,
  DocumentAndReview
};

// These are simulation-facing values, not a legal model for any jurisdiction.
// Games can replace them with a fictional agency policy or disable a layer.
struct EncounterGovernancePolicy {
  bool prioritizeVoluntaryCompliance = true;
  bool requireInterventionForPolicyViolation = true;
  bool requireMedicalAidWhenObserved = true;
  bool requireIncidentReview = true;
};

struct EncounterGovernanceFacts {
  EntityId incidentId, officerId, subjectId;
  bool communicationPossible = false;
  bool immediateThreatObserved = false;
  bool officerAttacked = false;
  bool peerPolicyViolationObserved = false;
  bool medicalNeedObserved = false;
  bool reportableActionOccurred = false;
  Tick observedAt{};
};

struct EncounterGovernanceDecision {
  bool seekVoluntaryCompliance = false;
  bool intervene = false;
  bool requestMedicalAid = false;
  bool createReviewRecord = false;
  std::vector<PolicyPrinciple> appliedPrinciples;
  std::string rationale;
};

struct EncounterReviewRecord {
  EntityId id, incidentId, officerId;
  Tick createdAt{};
  std::vector<PolicyPrinciple> policyFactors;
  std::string summary;
};

class EncounterGovernance {
  EncounterGovernancePolicy policy_{};

public:
  explicit EncounterGovernance(EncounterGovernancePolicy policy = {})
      : policy_(policy) {}

  const EncounterGovernancePolicy &policy() const { return policy_; }
  void setPolicy(EncounterGovernancePolicy policy) { policy_ = policy; }
  EncounterGovernanceDecision assess(const EncounterGovernanceFacts &) const;
  EncounterReviewRecord createReview(std::string id,
                                     const EncounterGovernanceFacts &,
                                     const EncounterGovernanceDecision &) const;
};

} // namespace civic_sentinel
