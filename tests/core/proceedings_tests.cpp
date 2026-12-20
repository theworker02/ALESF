#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
int main() {
  InMemoryPersistence db;
  Simulation s(db);
  assert(s.addAgency({"pd", "City", Service::Police, {{0, 0}, {50, 50}}}));
  assert(s.addOfficer({"a", "pd", "Officer", {1, 1}}));
  assert(s.openInvestigation({"file", "pd", "Loss"}));
  assert(s.canvass("file", "100", 1, "first", "w", {1, 1}, 2));
  assert(!s.canvass("file", "100", 1, "duplicate", "visitor", {1, 1}, 2));
  assert(s.dispatch(2).size() == 1);
  assert(s.updateTravel({"first", "a", TravelEvent::Arrived, {1, 1}, 3}));
  WitnessContact absent;
  absent.present = false;
  assert(s.interviewWitness("first", "a", absent, 3) == VisitOutcome::Absent);
  assert(s.canvass("file", "100", 2, "return", "w", {1, 1}, 4));
  assert(s.cancelWitnessVisit("return", 4));
  Officer b{"b", "pd", "Case investigator", {10, 10}};
  b.qualifications = {"investigation"};
  assert(s.addOfficer(b));
  assert(s.collectExhibit("file", {"bag", "a", "private address", 5}));
  assert(!s.referCase("file", "a", {"check", "b", "Identify", {"unknown"}, 5},
                      20));
  assert(s.referCase("file", "a", {"check", "b", "Identify", {"bag"}, 5}, 20));
  assert(
      s.investigations().at("file").proceedings->manifests.at(0).exhibitIds.at(
          0) == "bag");
  assert(s.advanceLead("file", "check", "b", LeadState::Accepted, 6));
  assert(s.advanceLead("file", "check", "b", LeadState::Complete, 7));
  assert(!s.returnExhibit("file", "bag", "a", "w", "receipt", false, 8));
  assert(s.returnExhibit("file", "bag", "a", "w", "receipt", true, 8));
  assert(!s.offerExhibit("file", "bag", "a", "b", 9));
  assert(s.addCount("file", "first", "x", 10));
  assert(s.addCount("file", "second", "x", 10));
  assert(s.issueAppearance("file",
                           {"summons", "w", AppearanceRole::Witness, 14, 10}));
  assert(s.issueAppearance("file",
                           {"notice", "a", AppearanceRole::Officer, 14, 10}));
  assert(!s.serveAppearance("file", "summons", "other", 11));
  assert(s.serveAppearance("file", "notice", "a", 11));
  assert(!s.prepareTestimony("file", "notice", "a", "memory", "missing", true,
                             12));
  assert(s.prepareTestimony("file", "notice", "a", "memory", "", false, 12));
  assert(s.attendAppearance("file", "notice", "a", 14));
  assert(s.attendingCourt("a"));
  s.tick(15);
  assert(!s.attendingCourt("a"));
  assert(!s.investigations().at("file").proceedings->appearances.at(0).missed);
  assert(s.decideCount("file", "first", CountDecision::Dismissed, true, 16));
  assert(!s.decideCount("file", "first", CountDecision::Sustained, true, 16));
  assert(s.investigations().at("file").state != IncidentState::Resolved);
  assert(s.decideCount("file", "second", CountDecision::Sustained, true, 17));
  assert(s.reopenCase("file", "child", "new fact", true, 18));
  assert(!s.reopenCase("file", "duplicate", "new fact", true, 19));
  assert(s.restore(s.snapshot(19)));
  assert(s.reportIncident({"theft", IncidentKind::Crime, {1, 1}, 2, 20}));
  auto actor = s.dispatch(20).at(0).officerId;
  assert(s.updateTravel({"theft", actor, TravelEvent::Arrived, {1, 1}, 20}));
  assert(
      s.reportProperty("theft", actor, {"dispute", "one", "ring", "gold", 21}));
  assert(
      s.reportProperty("theft", actor, {"dispute", "two", "ring", "gold", 21}));
  assert(s.collectExhibit("dispute", {"ring", actor, "front", 21}));
  assert(
      !s.returnExhibit("dispute", "ring", actor, "one", "receipt", true, 22));
  auto bad = s.snapshot(22);
  for (auto &f : bad.investigations)
    if (f.id == "file")
      f.proceedings->appearances[0].missed = true;
  assert(!s.restore(bad));
}
