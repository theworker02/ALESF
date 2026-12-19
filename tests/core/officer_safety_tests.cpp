#include "civic_sentinel/core/simulation.hpp"
#include <cassert>
#include <limits>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence memory;
  Simulation city(memory);
  assert(city.addAgency({"pd", "City", Service::Police, {{0, 0}, {20, 20}}}));
  assert(city.addAgency(
      {"county", "County", Service::Police, {{25, 25}, {40, 40}}}));
  assert(city.addOfficer({"a", "pd", "A", {1, 1}}));
  assert(city.addOfficer({"desk", "pd", "Radio", {}, {}, UnitState::OffDuty}));
  Incident call{"shop", IncidentKind::Disturbance, {2, 2}};
  call.safety = {false, 10, 3, 3, "desk"};
  auto bad = call;
  bad.safety.retryInterval = 0;
  assert(!city.reportIncident(bad));
  assert(city.reportIncident(call));
  assert(city.dispatch(0).size() == 1);
  city.tick(100);
  assert(!city.officers().at("a").response->check.attempts);
  assert(city.updateTravel({"shop", "a", TravelEvent::Arrived, {2, 2}, 101}));
  std::vector<SimulationEventKind> events;
  city.subscribe([&](const auto &e) { events.push_back(e.kind); });
  city.tick(110);
  assert(events.empty());
  city.tick(111);
  city.tick(111);
  assert(events.size() == 1 &&
         events.back() == SimulationEventKind::StatusCheckRequested);
  RadioTransmission reply{.id = "weak",
                          .senderId = "a",
                          .recipientId = "desk",
                          .message = "All clear",
                          .signalQuality = .1,
                          .sentAt = 112,
                          .statusForIncident = "shop"};
  assert(city.transmitRadio(reply));
  assert(city.radioHistory().back().status == TransmissionStatus::Interfered);
  assert(city.addOfficer({"b", "county", "B", {30, 30}}));
  reply.id = "other";
  reply.recipientId = "b";
  reply.signalQuality = 1;
  assert(city.transmitRadio(reply));
  city.tick(114);
  assert(city.officers().at("a").response->check.attempts == 2);
  auto save = city.snapshot(114);
  assert(city.restore(save));
  city.tick(200); // One actual retry, even after a large time jump.
  assert(city.officers().at("a").response->check.attempts == 3);
  assert(!city.officers().at("b").response);
  city.tick(203);
  assert(city.officers().at("a").response->check.overdue);
  assert(city.officers().at("b").response->incidentId == "shop");
  assert(city.incidents().at("shop").assignedOfficerIds.size() == 2);
  assert(!city.verifyPartner("shop", "b", "a", 204));
  assert(city.updateTravel({"shop", "b", TravelEvent::Arrived, {2, 2}, 205}));
  assert(!city.resolveIncident("shop", 205));
  assert(!city.verifyPartner("shop", "a", "a", 205));
  assert(city.verifyPartner("shop", "b", "a", 205));
  assert(city.resolveIncident("shop", 206));

  call.id = "paired";
  call.safety = {true};
  assert(city.reportIncident(call));
  city.setRouteCost([](const Officer &unit, const Incident &,
                       Tick now) -> std::optional<double> {
    if (unit.id == "b" && now < 210)
      return std::nullopt;
    return 1;
  });
  assert(city.dispatch(207).empty());
  assert(city.incidents().at("paired").waitingForCover);
  assert(!city.officers().at("a").response);
  const auto previous = events.size();
  assert(city.dispatch(208).empty() && events.size() == previous);
  assert(city.dispatch(210).size() == 2);
  assert(!city.incidents().at("paired").waitingForCover);
  assert(city.updateTravel({"paired", "a", TravelEvent::Arrived, {2, 2}, 211}));
  assert(city.updateTravel(
      {"paired", "b", TravelEvent::Breakdown, {5, 5}, 212, 0, "tow"}));
  assert(!city.resolveIncident("paired", 212));
  assert(city.addOfficer({"c", "pd", "C", {0, 0}}));
  assert(city.dispatch(213).at(0).officerId == "c");
  assert(city.updateTravel({"paired", "c", TravelEvent::Arrived, {2, 2}, 214}));
  assert(city.resolveIncident("paired", 215));

  call.id = "late";
  call.safety = {false, 4, 2, 1, "desk"};
  assert(city.reportIncident(call));
  city.setRouteCost(
      [](const Officer &unit, const Incident &, Tick) -> std::optional<double> {
        if (unit.id == "a")
          return 1;
        return std::nullopt;
      });
  assert(city.dispatch(220).size() == 1);
  assert(city.updateTravel({"late", "a", TravelEvent::Arrived, {2, 2}, 221}));
  city.tick(225);
  city.tick(227);
  assert(city.incidents().at("late").waitingForCover);
  reply.id = "good";
  reply.recipientId = "desk";
  reply.statusForIncident = "late";
  reply.sentAt = 228;
  assert(city.transmitRadio(reply));
  assert(!city.incidents().at("late").waitingForCover);
  assert(!city.transmitRadio(reply));
  assert(!city.requestCover("late", "c", 229));
  assert(city.requestCover("late", "a", 229));
  assert(!city.requestCover("late", "a", 229));
  assert(!city.resolveIncident("late", 229));
  city.setRouteCost({});
  assert(city.dispatch(230).size() == 1);
  assert(city.dispatch(231).empty());
  assert(city.updateTravel({"late", "c", TravelEvent::Arrived, {2, 2}, 231}));
  city.tick(235);
  city.tick(237);
  assert(city.incidents().at("late").waitingForCover);
  assert(!city.verifyPartner("late", "c", "a", 237));
  assert(city.addOfficer({"d", "county", "D", {25, 25}}));
  assert(city.dispatch(238).at(0).officerId == "d");
  assert(city.dispatch(238).empty());
  assert(city.updateTravel({"late", "d", TravelEvent::Arrived, {2, 2}, 239}));
  assert(city.verifyPartner("late", "d", "a", 239));
  assert(!city.resolveIncident("late", 239));
  assert(city.verifyPartner("late", "d", "c", 239));
  assert(city.resolveIncident("late", 240));
}
