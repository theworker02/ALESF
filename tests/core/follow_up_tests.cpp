#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
int main() {
  InMemoryPersistence db;
  Simulation s(db);
  assert(s.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  Officer a{"a", "pd", "Patrol", {1, 1}};
  a.qualifications = {"property"};
  assert(s.addOfficer(a));
  assert(s.openInvestigation({"file", "pd", "Theft"}));
  auto file = [&]() -> const Investigation & {
    return s.investigations().at("file");
  };
  assert(s.scheduleCallback("file", {"one", "text", 4, 8}, 1));
  assert(s.answerCallback("file", 0, false, 2));
  assert(s.scheduleCallback("file", {"two", "phone", 4, 8}, 2));
  assert(s.scheduleCallback("file", {"three", "text", 4, 5}, 2));
  s.tick(3);
  assert(!s.answerCallback("file", 1, true, 3));
  s.tick(4);
  assert(file().callbacks[0].state == CallbackState::Withdrawn);
  assert(file().callbacks[1].state == CallbackState::Ready);
  assert(s.answerCallback("file", 1, true, 4));
  s.tick(6);
  assert(file().callbacks[2].state == CallbackState::Expired);
  assert(!s.answerCallback("file", 2, true, 6));
  assert(s.recordWitness("file", {"one", "red", .8, 7, "one", 3}));
  assert(s.recordWitness("file", {"two", "red", .8, 8, "one", 4}));
  assert(!s.disputedTimeline("file"));
  assert(s.recordWitness("file", {"three", "blue", .4, 9, "three", 1}));
  assert(s.disputedTimeline("file"));
  assert(file().leadConfidence < .61);
  assert(!s.confirmAccount("file", 0, "other", Readback::Written, 9));
  assert(s.confirmAccount("file", 0, "one", Readback::Assisted, 9));
  assert(s.scheduleWitnessVisit("clarify", "file", "one", VisitPlace::Home,
                                {1, 1}, 10));
  assert(!s.requestClarification("clarify", 1));
  assert(s.requestClarification("clarify", 0));
  assert(s.dispatch(10).size() == 1);
  assert(s.updateTravel({"clarify", "a", TravelEvent::Arrived, {1, 1}, 10}));
  WitnessContact contact;
  contact.account = "I withdraw my identification";
  assert(s.interviewWitness("clarify", "a", contact, 11) ==
         VisitOutcome::Revised);
  assert(file().witnesses[3].previous == 0);
  assert(file().witnesses.front().account == "red");
  assert(s.restore(s.snapshot(11)));
  assert(s.scheduleWitnessVisit("role", "file", "four", VisitPlace::Scene,
                                {1, 1}, 12));
  assert(s.dispatch(12).size() == 1);
  assert(s.updateTravel({"role", "a", TravelEvent::Arrived, {1, 1}, 12}));
  assert(!s.changeInterviewRole("role", "a", InterviewRole::Subject, 12));
  assert(
      s.changeInterviewRole("role", "a", InterviewRole::PermissionPending, 12));
  assert(!s.interviewWitness("role", "a", contact, 13));
  assert(s.changeInterviewRole("role", "a", InterviewRole::Refused, 14));
  assert(!s.interviewWitness("role", "a", contact, 14));
  assert(file().witnesses.size() == 4);
  assert(s.restore(s.snapshot(14)));
  Officer chief{"chief", "pd", "Chief"};
  chief.rank = PoliceRank::Chief;
  assert(s.addOfficer(chief));
  assert(!s.offerLead("file", {"ring", "property", "chief", 30}, 15));
  assert(s.offerLead("file", {"ring", "property", "a", 30}, 15));
  assert(s.advanceLead("file", "ring", "a", LeadState::Accepted, 16));
  assert(s.layOffOfficer("a", "chief", LayoffReason::FundingCut, 17));
  s.tick(18);
  s.tick(19);
  assert(file().leads[0].state == LeadState::Queued &&
         file().leads[0].updated == 18);
  assert(s.restore(s.snapshot(19)));
  auto bad = s.snapshot(19);
  bad.investigations.at(0).witnesses[3].previous = 3;
  assert(!s.restore(bad));
}
