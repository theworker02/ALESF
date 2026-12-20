#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence db;
  Simulation city(db);
  assert(
      city.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  assert(city.addOfficer({"a", "pd", "Alex", {0, 0}}));
  assert(city.addOfficer({"b", "pd", "Blake", {0, 0}}));
  assert(city.addVehicle({"car", "pd", "a"}));
  assert(city.prepareShift("a", 1));
  assert(city.prepareShift("b", 1));
  assert(city.brief("a", {"alert", "Follow up", 1}, 1));
  assert(city.brief("a", {"alert", "", 2, false, true}, 2));
  assert(!city.acknowledgeBrief("a", "alert", 1, 2));
  assert(city.knowledgeFor("a", "subject", 2).empty());
  assert(city.brief("a", {"closure", "Lane closed", 1}, 2));
  assert(city.checkOutKit("a", "radio", "camera", 2));
  assert(!city.checkOutKit("b", "camera", "other", 2));
  assert(city.checkOutKit("b", "radioB", "cameraB", 2));
  assert(city.inspectCruiser("a", "car", false, false, 2));
  assert(!city.startBeat("a", false, 2));
  assert(city.acknowledgeBrief("a", "closure", 1, 3));
  assert(!city.startBeat("a", true, 3));
  assert(city.startBeat("a", false, 3));
  assert(!city.setEmergencyLights("a", "car", true, 3));
  assert(city.startBeat("b", false, 3));
  auto saved = city.snapshot(3);
  assert(city.restore(saved));
  saved.officers[1].patrol->radio = saved.officers[0].patrol->radio;
  assert(!city.restore(saved));
  std::vector<BeatPoint> points{
      {"base", {0, 0}}, {"ramp", {10, 0}}, {"end", {20, 0}}};
  std::vector<BeatLink> links{{"base", "end", 1, true, false, false},
                              {"base", "ramp", 2, true, true},
                              {"ramp", "end", 2, true, true}};
  auto stair = city.routeBeat("a", points, links, "end", false, 4);
  auto ramp = city.routeBeat("a", points, links, "end", true, 5);
  assert(stair && stair->next.id == "end" && ramp && ramp->next.id == "ramp");
  assert(!city.reachCheckpoint("a", stair->generation, {20, 0}, 5));
  assert(!city.reachCheckpoint("a", ramp->generation, {1, 0}, 5));
  assert(city.reachCheckpoint("a", ramp->generation, {10, 0}, 6));
  assert(city.officers().at("a").position.x == 10);
  auto first =
      city.observeActivity("a", "guest", ObservedActivity::Obstruction, .8, 7);
  auto other = city.observeActivity("a", "unknown",
                                    ObservedActivity::Obstruction, .8, 7);
  assert(first && other && first->suspicion == other->suspicion);
  assert(city.memoriesFor("a", "guest").size() == 1);
  assert(city.knowledgeFor("a", "guest", 7).empty());
  Incident urgent{"urgent", IncidentKind::Crime, {10, 0}, 5, 8};
  urgent.requiresLights = true;
  assert(city.reportIncident(urgent));
  assert(city.dispatch(8).empty());
  assert(city.finishShift("a", 8));
  assert(city.prepareShift("a", 9));
  assert(city.checkOutKit("a", "radio", "camera", 9));
  assert(city.inspectCruiser("a", "car", true, true, 9));
  assert(city.startBeat("a", true, 9));
  auto drive = city.routeBeat("a", points, links, "end", false, 10);
  assert(drive && drive->driving);
  std::swap(links.back().from, links.back().to);
  assert(!city.routeBeat("a", points, links, "end", false, 10));
  assert(!city.reachCheckpoint("a", drive->generation, {20, 0}, 10));
  std::swap(links.back().from, links.back().to);
  auto active = city.routeBeat("a", points, links, "end", false, 10);
  assert(active && city.dispatch(10).at(0).officerId == "a");
  assert(city.recallCall("urgent", 0, 11));
  assert(!city.reachCheckpoint("a", active->generation, {20, 0}, 12));

  int recalls = 0;
  city.subscribe([&](const auto &e) {
    if (e.kind == SimulationEventKind::BreakEnded && e.detail == "recalled")
      ++recalls;
  });
  assert(!city.authorizeBreak("a", "a", 13, 10, 4));
  assert(city.authorizeBreak("a", "b", 13, 10, 4));
  assert(city.restore(city.snapshot(13)));
  urgent.id = "next";
  urgent.severity = 2;
  urgent.reportedAt = 14;
  assert(city.reportIncident(urgent));
  assert(city.dispatch(14).empty());
  assert(city.reviseCall("next", 1, 4, false, 15));
  assert(!city.reviseCall("next", 1, 5, false, 15));
  assert(city.dispatch(15).at(0).officerId == "a");
  assert(recalls == 1 && city.referrals().empty());
  assert(!city.recallCall("next", 0, 15));
  assert(city.recallCall("next", 1, 16));
  assert(!city.updateTravel({"next", "a", TravelEvent::Arrived, {10, 0}, 17}));
  assert(city.authorizeBreak("a", "b", 17, 2));
  city.tick(19);
  assert(city.officers().at("a").state == UnitState::Available && recalls == 1);

  assert(city.reportIncident({"scene", IncidentKind::Crime, {10, 0}, 2, 20}));
  assert(city.dispatch(20).at(0).officerId == "a");
  assert(city.updateTravel({"scene", "a", TravelEvent::Arrived, {10, 0}, 21}));
  assert(city.requestRelief("scene", "a", "Wait for the witness", 22));
  assert(city.dispatch(22).at(0).officerId == "b");
  assert(!city.acceptRelief("scene", "b", 22, 22));
  assert(city.updateTravel({"scene", "b", TravelEvent::Arrived, {10, 0}, 23}));
  assert(city.declineRelief("scene", "b", 22, 23));
  assert(city.sceneLead("scene") == "a");
  assert(city.requestRelief("scene", "a", "Revised handoff", 24));
  assert(city.restore(city.snapshot(24)));
  assert(!city.acceptRelief("scene", "b", 22, 25));
  assert(city.acceptRelief("scene", "b", 24, 25));
  assert(city.sceneLead("scene") == "b");
  assert(city.finishShift("a", 26));
  assert(city.requestSpecialist("scene", "b", "language", 26));
  assert(city.dispatch(26).empty() && !city.resolveIncident("scene", 26));
  Officer interpreter{"i", "pd", "Interpreter", {1, 1}};
  interpreter.qualifications = {"language"};
  assert(city.addOfficer(interpreter));
  assert(city.dispatch(27).at(0).officerId == "i");
  assert(city.updateTravel({"scene", "i", TravelEvent::Arrived, {10, 0}, 28}));
  assert(city.reviseCall("scene", 1, 5, true, 29));
  assert(!city.recallCall("scene", 1, 29));
  assert(!city.resolveIncident("scene", 29));
  assert(city.addAgency(
      {"ems", "Medical", Service::Medical, {{0, 0}, {100, 100}}}));
  assert(city.addOfficer({"medic", "ems", "Medic"}));
  assert(city.dispatch(30).at(0).officerId == "medic");
  assert(city.dispatch(30).empty());
  assert(
      city.updateTravel({"scene", "medic", TravelEvent::Arrived, {10, 0}, 31}));
  assert(city.resolveIncident("scene", 32));
  assert(city.restore(city.snapshot(32)));

  assert(city.addAgency(
      {"county", "County", Service::Police, {{0, 0}, {100, 100}}}));
  assert(city.addOfficer({"z", "county", "Relief", {90, 90}}));
  assert(city.reportIncident({"cross", IncidentKind::Crime, {10, 0}, 2, 33}));
  assert(city.dispatch(33).at(0).officerId == "b");
  assert(city.updateTravel({"cross", "b", TravelEvent::Arrived, {10, 0}, 34}));
  assert(city.shareKnowledge({"b", "person", KnowledgeSource::DirectObservation,
                              "private", 1, 34, 80}));
  assert(city.requestRelief("cross", "b", "Public summary", 35, "county"));
  assert(city.dispatch(35).at(0).officerId == "z");
  assert(city.updateTravel({"cross", "z", TravelEvent::Arrived, {10, 0}, 36}));
  assert(city.acceptRelief("cross", "z", 35, 36));
  assert(city.sceneLead("cross") == "z");
  assert(city.knowledgeFor("z", "person", 36).empty());
  assert(city.resolveIncident("cross", 37));

  for (bool reverse : {false, true}) {
    Simulation otherCity(db);
    assert(otherCity.addAgency(
        {"pd", "Metro", Service::Police, {{0, 0}, {30, 30}}}));
    for (auto key : {"a", "b", "desk", "backup"})
      assert(otherCity.addOfficer({key, "pd", key}));
    Incident check{"pair", IncidentKind::Crime, {1, 1}};
    check.safety = {true, 2, 2, 2, "desk", "backup"};
    assert(otherCity.reportIncident(check));
    assert(otherCity.dispatch(1).size() == 2);
    for (auto id : {reverse ? "a" : "b", reverse ? "b" : "a"})
      assert(otherCity.updateTravel(
          {"pair", id, TravelEvent::Arrived, {1, 1}, 2}));
    assert(otherCity.sceneLead("pair") == "a");
    otherCity.tick(4);
    RadioTransmission reply{.id = "primary",
                            .senderId = "a",
                            .recipientId = "desk",
                            .message = "OK",
                            .signalQuality = .1,
                            .sentAt = 4,
                            .statusForIncident = "pair"};
    assert(otherCity.transmitRadio(reply));
    otherCity.tick(6);
    reply.id = "secondary";
    reply.recipientId = "backup";
    reply.sentAt = 6;
    reply.signalQuality = reverse ? 1. : .1;
    assert(otherCity.transmitRadio(reply));
    otherCity.tick(8);
    assert(otherCity.officers().at("a").response->check.overdue == !reverse);
    assert(otherCity.officers().at("b").response->check.attempts == 2);
    assert(otherCity.officers().at("b").response->check.overdue);
  }
}
