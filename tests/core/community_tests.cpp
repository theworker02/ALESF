#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence db;
  Simulation s(db);
  assert(s.addAgency({"pd", "Police", Service::Police, {{0, 0}, {100, 100}}}));
  assert(
      s.addAgency({"ems", "Medical", Service::Medical, {{0, 0}, {100, 100}}}));
  assert(s.addOfficer({"a", "pd", "A", {1, 1}}));
  assert(s.addOfficer({"m", "ems", "M", {1, 1}}));
  auto arrive = [&](EntityId id, EntityId actor, Tick now) {
    assert(s.updateTravel({id, actor, TravelEvent::Arrived, {2, 2}, now}));
  };
  assert(s.reportIncident({"noise", IncidentKind::Disturbance, {2, 2}, 1, 1}));
  assert(s.dispatch(1).size() == 1);
  assert(!s.hearNeighbor("noise", "a", "x", "y", "music", 1));
  arrive("noise", "a", 2);
  assert(s.hearNeighbor("noise", "a", "x", "y", "music", 2));
  assert(s.restore(s.snapshot(2)));
  assert(!s.offerMediation("noise", "a", "quiet", 2));
  assert(!s.hearNeighbor("noise", "a", "x", "y", "noise", 2));
  assert(s.hearNeighbor("noise", "a", "y", "x", "practice", 3));
  assert(s.offerMediation("noise", "a", "headphones", 4));
  assert(!s.answerMediation("noise", "z", true, 5));
  assert(s.answerMediation("noise", "x", true, 5));
  assert(!s.resolveIncident("noise", 5));
  auto pending = s.snapshot(5);
  assert(s.answerMediation("noise", "y", false, 6));
  assert(s.resolveIncident("noise", 6));
  assert(s.restore(pending));
  assert(s.answerMediation("noise", "y", true, 6));
  assert(s.incidents().at("noise").mediation->result ==
         MediationResult::Agreed);
  assert(s.resolveIncident("noise", 6));
  assert(s.reportIncident({"visit", IncidentKind::WelfareCheck, {2, 2}, 1, 7}));
  assert(s.dispatch(7).size() == 1);
  arrive("visit", "a", 8);
  assert(s.checkWelfare("visit", "a", "guest", WelfareResult::NoAnswer, 8));
  assert(!s.resolveIncident("visit", 8));
  assert(!s.checkWelfare("visit", "a", "other", WelfareResult::ContactVerified,
                         9));
  assert(s.checkWelfare("visit", "a", "guest", WelfareResult::NeedsMedical, 9));
  assert(s.dispatch(9).size() == 1);
  arrive("visit", "m", 10);
  assert(!s.resolveIncident("visit", 10));
  assert(s.acceptCare("visit", "m", 11));
  assert(s.resolveIncident("visit", 11));
  assert(s.addOfficer({"b", "pd", "B", {1, 1}}));
  assert(s.openInvestigation({"case", "pd", "Missing"}));
  MissingReport report{"case", "parent", "child01", "Red sweater", 13, true};
  assert(!s.reportMissing("lost", report, {2, 2}, 12));
  assert(s.reportMissing("lost", report, {2, 2}, 14));
  assert(!s.reportMissing("duplicate", report, {2, 2}, 14));
  assert(!s.searchBrief("lost", "a"));
  assert(s.dispatch(14).size() == 2);
  assert(!s.searchBrief("lost", "m"));
  assert(s.searchBrief("lost", "b")->person == "child01");
  arrive("lost", "a", 15);
  arrive("lost", "b", 15);
  assert(!s.assignSearchArea("lost", "a", "a", "park", 16));
  assert(s.assignSearchArea("lost", "a", "b", "park", 16));
  assert(!s.assignSearchArea("lost", "a", "b", "park", 16));
  assert(s.restore(s.snapshot(16)));
  assert(!s.locatePerson("lost", "b", "child02", true, 17));
  assert(!s.locatePerson("lost", "b", "child01", false, 17));
  assert(s.locatePerson("lost", "b", "child01", true, 17));
  assert(!s.resolveIncident("lost", 17));
  assert(!s.closeSearch("lost", "a", "stranger", false, 18));
  assert(!s.closeSearch("lost", "a", "", true, 18));
  assert(s.closeSearch("lost", "a", "parent", true, 18));
  assert(!s.searchBrief("lost", "b"));
  auto bad = s.snapshot(18);
  for (auto &c : bad.incidents)
    if (c.search)
      c.search->recipient.clear();
  assert(!s.restore(bad));
  assert(s.resolveIncident("lost", 19));
  assert(s.restore(s.snapshot(19)));
}
