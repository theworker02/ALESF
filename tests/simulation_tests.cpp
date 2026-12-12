#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
int main() {
  InMemoryPersistence p;
  Simulation s(p);
  int events = 0;
  s.subscribe([&](const SimulationEvent &) { ++events; });
  assert(s.addAgency(
      {"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}, {}, 10, 10}));
  assert(s.addAgency(
      {"ems", "EMS", Service::Medical, {{0, 0}, {100, 100}}, {}, 10, 10}));
  assert(s.addOfficer({"a", "pd", "Alex", {2, 2}, {.8, .2, .9, .9, .7}}));
  assert(s.addOfficer({"sup", "pd", "Morgan", {3, 2}, {.7, .3, .7, .8, .95}}));
  assert(s.addOfficer({"e", "ems", "Casey", {1, 1}}));
  s.setPolicy({.35, .7, .01});
  assert(s.shareKnowledge({"a", "driver", KnowledgeSource::DirectObservation,
                           "unsafe maneuver", .8, 1, 100}));
  assert(s.assessThreat("a", "driver", 2).threshold ==
         LegalThreshold::ProbableCause);
  assert(s.knowledgeFor("sup", "driver", 2).empty());
  assert(!s.shouldUpdate(SimulationLod::Reduced, 3) &&
         s.shouldUpdate(SimulationLod::Reduced, 4));
  auto crash =
      s.reportTrafficObservation("x", {3, 3}, TrafficViolation::Collision, 1);
  assert(crash && crash->requiresMedical);
  assert(s.reportIncident(*crash));
  assert(events == 2);
  assert(s.dispatch(2).size() == 2);
  assert(s.transmitRadio({"radio-1", "a", "sup", "driver", RadioChannel::Patrol,
                          TransmissionPriority::Priority, "vehicle update",
                          "unsafe maneuver", .8, .9, 3}));
  assert(s.radioHistory().back().status == TransmissionStatus::Delivered);
  assert(!s.knowledgeFor("sup", "driver", 4).empty());
  assert(s.recordEncounter({"a", "civilian", 3, "cooperative", .5, false}));
  assert(s.memoriesFor("a", "civilian").size() == 1);
  assert(s.openInvestigation({"case", "pd", "Theft"}));
  assert(s.recordWitness("case", {"w", "saw vehicle", .8, 4}));
  assert(s.addEvidence("case", "plate", .9));
  assert(s.investigations().at("case").leadConfidence > .8);
  assert(s.beginApprehension(
      {"app", "a", "driver", "x", ApprehensionState::Locating, 5}));
  assert(s.updateApprehension("app", ComplianceSignal::Surrendering, false, 5)
             ->state == ResponseState::VerbalDirection);
  assert(s.updateApprehension("app", ComplianceSignal::Surrendering, false, 6)
             ->state == ResponseState::PhysicalRestraint);
  auto save = s.snapshot(20);
  Simulation restored(p);
  assert(restored.restore(save));
  assert(restored.snapshot(21).apprehensions.size() == 1);
  assert(s.assessDetection({"tmp", "pd", "", {}, {}},
                           {.9, .9, .9, .9, false, false})
             .level == SuspicionLevel::Detaining);
  auto decision = s.assessTrafficViolation(
      {"a", "pd"}, {"car", "driver", {}, 80, 50, true, false, true, false});
  assert(decision.initiateStop && decision.runPlate &&
         decision.cues.size() == 5);
  assert(s.checkPlate({"car", "driver", {}, 0, 0, false, false, true, true})
             .requiresFollowUp);
  assert(s.startTrafficStop(
      {"driver", "a", "car", DocumentStatus::NotRequested, false, 4}));
  assert(s.submitDocuments("driver", DocumentStatus::Refused, 5));
  assert(s.requestSupervisor("driver", 6).has_value());
  assert(s.beginCustody({"suspect", "a", "x"}));
  assert(s.transitionCustody("suspect", CustodyState::Negotiating, 5));
  assert(s.transitionCustody("suspect", CustodyState::Surrendered, 6));
  assert(s.transitionCustody("suspect", CustodyState::Detained, 7));
  assert(s.transitionCustody("suspect", CustodyState::Transporting, 8));
  assert(s.transitionCustody("suspect", CustodyState::Booked, 9));
}
