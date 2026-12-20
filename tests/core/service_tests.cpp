#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
int main() {
  InMemoryPersistence db;
  Simulation s(db);
  assert(s.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  for (EntityId id : {"a", "b"}) {
    assert(s.addOfficer({id, "pd", id, {0, 0}}));
    assert(s.prepareShift(id, 1));
    assert(s.checkOutKit(id, id + "radio", id + "camera", 1));
    assert(s.startBeat(id, false, 1));
  }
  std::vector<BeatPoint> points{{"base", {0, 0}},
                                {"corner", {10, 0}},
                                {"left", {20, 0}},
                                {"right", {10, 10}}};
  std::vector<BeatLink> links{{"base", "corner", 1, true, false},
                              {"corner", "left", 1, true, false},
                              {"corner", "right", 1, true, false}};
  for (auto id : {"a", "b"}) {
    auto leg = s.routeBeat(id, points, links, "corner", true, 2);
    assert(leg && s.reachCheckpoint(id, leg->generation, {10, 0}, 3));
  }
  assert(s.publicMeeting("a", "corner", 4, "note", "crossing needed"));
  assert(s.incidents().at("note").anonymousConcern == "crossing needed");
  assert(s.recallCall("note", 0, 4));
  auto a = s.routeBeat("a", points, links, "left", true, 5);
  assert(a && s.routeBeat("b", points, links, "right", true, 5));
  assert(s.swapLegs("a", "b", links, 6));
  assert(s.officers().at("a").patrol->destination == "right");
  assert(!s.reachCheckpoint("a", a->generation, {20, 0}, 6));
  links[1].accessible = false;
  assert(
      s.directions("b", {10, 0}, points, links, {"left", "right"}, true)->id ==
      "right");
  assert(s.requestRest("a", 5, 4, 6, 7));
  assert(!s.routeBeat("a", points, links, "right", true, 7));
  assert(s.authorizeBreak("a", "b", 7, 3, 5));
  assert(s.updateStress("a", .8, 0, 7));
  assert(s.updateStress("a", .8, 0, 7));
  assert(s.officers().at("a").stress == 1.);
  assert(s.updateStress("a", 0, .25, 9));
  assert(s.officers().at("a").stress == .5);
  assert(!s.updateStress("a", 0, 1, 8));
  s.tick(10);
  assert(s.officers().at("a").patrol->restOwed == 3);
  assert(s.reconcileKit("a", {"aradio"}, 11));
  assert(!s.finishShift("a", 11));
  assert(s.restore(s.snapshot(11)));
  assert(s.officers().at("a").patrol->missingKit.at(0) == "acamera");
  assert(s.reconcileKit("a", {"aradio", "acamera"}, 12));
  assert(s.finishShift("a", 12));
  for (auto id : {"event", "other"})
    assert(s.reportIncident({id, IncidentKind::Disturbance, {1, 1}, 2, 13}));
  assert(s.linkDuplicate("event", "other", true, 13));
  assert(s.linkDuplicate("event", "other", false, 13));
  assert(s.linkDuplicate("event", "other", true, 13));
  auto linked = s.snapshot(13);
  assert(s.reviseCall("other", 1, 5, true, 13));
  assert(s.incidents().at("other").duplicateOf.empty());
  assert(s.dispatch(13).at(0).incidentId == "other");
  assert(s.restore(linked));
  assert(s.dispatch(13).size() == 1);
  assert(s.correctLocation("event", 1, {20, 20}, 14));
  assert(s.correctLocation("event", 2, {30, 30}, 14));
  assert(!s.readBackLocation("event", "b", 1, {20, 20}, 15));
  assert(!s.updateTravel({"event", "b", TravelEvent::Arrived, {30, 30}, 15}));
  assert(s.readBackLocation("event", "b", 2, {30, 30}, 15));
  assert(s.updateTravel({"event", "b", TravelEvent::Arrived, {30, 30}, 15}));
  assert(s.staffPost("event", "b", "ramp", "b", true, 16));
  assert(!s.staffPost("event", "b", "gate", "b", false, 16));
  using E = SceneWork::Evacuation;
  assert(s.evacuationCheck("event", "b", "unit", E::Pending, 17));
  assert(s.evacuationCheck("event", "b", "unit", E::Inaccessible, 18));
  assert(!s.resolveIncident("event", 18));
  assert(s.evacuationCheck("event", "b", "unit", E::NeedsRide, 19));
  assert(!s.resolveIncident("event", 19));
  assert(s.evacuationCheck("event", "b", "unit", E::Accounted, 20));
  assert(s.resolveIncident("event", 20));
  assert(s.incidents().at("other").state == IncidentState::Resolved);
  assert(s.restore(s.snapshot(20)));
  assert(s.reportIncident({"road", IncidentKind::Collision, {30, 30}, 1, 21}));
  assert(s.dispatch(21).size() == 1);
  assert(s.updateTravel({"road", "b", TravelEvent::Arrived, {30, 30}, 21}));
  assert(s.assessRoadParty("road", "b",
                           {"v1", "one", false, TowChoice::Declined}, 21));
  assert(s.assessRoadParty("road", "b",
                           {"v2", "two", false, TowChoice::Declined}, 21));
  assert(!s.exchangeCollision("road", "b", "outsider", true, 21));
  assert(s.exchangeCollision("road", "b", "one", true, 21)->at(0) == "v2");
  assert(s.resolveIncident("road", 22));
  assert(s.openInvestigation({"case", "pd", "Loss"}));
  assert(s.scheduleWitnessVisit("home", "case", "w", VisitPlace::Home, {30, 30},
                                23));
  assert(s.dispatch(23).size() == 1);
  assert(s.updateTravel({"home", "b", TravelEvent::Arrived, {30, 30}, 23}));
  assert(s.deferWitness("home", "b", "later", {30, 30}, 40, 24));
  assert(s.investigations().at("case").witnesses.empty());
  TrafficStop stop{"driver", "b", "car", {}, false, 25};
  stop.statedReason = "signal";
  assert(s.startTrafficStop(stop));
  assert(s.submitDocuments("driver", DocumentStatus::Presented, 26));
  assert(s.deliverWarning("driver", "b", 27));
  assert(s.recordTrafficAction("ticket", "driver", "b", TrafficAction::Citation,
                               "speed", 28, 10));
  assert(s.endTrafficStop("driver", 29));
  assert(!s.fileTrafficReport("archive/1", "b",
                              {{{"speed", "ticket"}}, {"license"}, 30}));
  assert(s.fileTrafficReport(
      "archive/1", "b",
      {{{"speed", "ticket"}, {"signal", "", true}}, {"license"}, 30}));
  assert(s.restore(s.snapshot(30)));
  assert(s.setConditions("b", {0, 1, 1}, {}, 31));
  assert(
      !s.observeActivity("b", "guest", ObservedActivity::Obstruction, 1., 31));
  assert(s.setConditions("b", {}, {}, 32));
  assert(
      s.observeActivity("b", "guest", ObservedActivity::Obstruction, 1., 32));
}
