#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
int main() {
  InMemoryPersistence db;
  Simulation s(db);
  unsigned reminders = 0;
  s.subscribe([&](const auto &e) {
    if (e.kind == SimulationEventKind::WelfareDue)
      ++reminders;
  });
  assert(s.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  for (auto id : {"a", "b"})
    assert(s.addOfficer({id, "pd", id, {1, 1}}));
  Incident c{"call", IncidentKind::Crime, {1, 1}, 2, 1};
  c.safety.requirePair = true;
  assert(s.reportIncident(c));
  assert(s.dispatch(1).size() == 2);
  for (auto id : {"a", "b"})
    assert(s.updateTravel({"call", id, TravelEvent::Arrived, {1, 1}, 2}));
  Officer boss{"boss", "pd", "Supervisor"};
  boss.rank = PoliceRank::Sergeant;
  assert(s.addOfficer(boss));
  for (auto name : {"car", "second"}) {
    EmergencyVehicle car{name, "pd", "b"};
    car.custodySeats = {"rear"};
    assert(s.addVehicle(car));
  }
  auto detained = [&](EntityId id, Tick t) {
    assert(s.beginCustody({id, "a", "call", CustodyState::Contact, t}));
    assert(s.explainGrounds(id, "confirmed match", 10, t));
    assert(s.clarifyGrounds(id, Understanding::NeedsInterpreter, t));
    assert(!s.transitionCustody(id, CustodyState::Surrendered, t));
    assert(s.proposeSurrender(id, "wait", t));
    assert(!s.answerSurrender(id, "wait", true, t));
    assert(s.answerSurrender(id, "wait", false, t));
    assert(s.clarifyGrounds(id, Understanding::Rephrase, t));
    assert(s.clarifyGrounds(id, Understanding::Understood, t));
    assert(s.proposeSurrender(id, "stay here", t));
    assert(s.answerSurrender(id, "stay here", true, t));
    assert(s.handoffCustody(id, "a", "b", t));
    assert(s.custodyRecords().at(id).procedure->agreement == "stay here");
    assert(!s.verifyRestraint(id, false, true, true, t));
    assert(!s.transitionCustody(id, CustodyState::Detained, t));
    assert(s.verifyRestraint(id, true, true, true, t));
  };
  detained("one", 3);
  assert(s.reviseSearchPolicy("pd", 1, {"bag"}, {"phone"}, 4));
  assert(!s.inventoryProperty("one", {"phone", "bag", {}, 1}, 4));
  assert(s.inventoryProperty("one", {"keys", "bag", {}, 1}, 4));
  assert(s.reviseSearchPolicy("pd", 2, {"coat"}, {}, 5));
  assert(!s.inventoryProperty("one", {"wallet", "bag", {}, 1}, 5));
  assert(!s.inventoryProperty("one", {"wallet", "bag", {}, 2}, 5));
  assert(s.openInvestigation({"case", "pd", "Theft"}));
  assert(s.collectExhibit("case", {"ring", "b", "coat", 5}));
  assert(s.inventoryProperty("one", {"ring", "coat", "case", 2}, 5));
  assert(!s.offerReceipt("one", 1, true, 5));
  assert(s.offerReceipt("one", 2, false, 5));
  assert(s.transitionCustody("one", CustodyState::Released, 6));
  assert(!s.transitionCustody("one", CustodyState::Released, 6));
  auto &p = *s.custodyRecords().at("one").procedure;
  assert(!p.signedReceipt && p.property[0].returned && !p.property[1].returned);
  assert(!s.submitCustodyReview("one", "boss", "", "", 7));
  assert(s.submitCustodyReview("one", "boss", "", "camera offline", 7));
  assert(!s.decideCustodyReview("one", "a", "done", 7));
  assert(s.decideCustodyReview("one", "boss", "follow up", 8));
  detained("two", 9);
  detained("three", 9);
  for (auto id : {"two", "three"})
    assert(s.offerReceipt(id, 0, true, 9));
  assert(!s.transitionCustody("two", CustodyState::Transporting, 10));
  assert(!s.boardTransport("two", "car", "rear", false, 10));
  assert(s.boardTransport("two", "car", "rear", true, 10));
  assert(!s.boardTransport("three", "car", "rear", true, 10));
  assert(s.transitionCustody("three", CustodyState::Released, 11));
  s.tick(19);
  assert(reminders == 1);
  assert(s.restore(s.snapshot(19)));
  s.tick(20);
  assert(reminders == 1);
  assert(!s.acceptBooking("two", "facility", true, true, 0, true, 20));
  assert(s.checkDetainee("two", "b", WelfareResponse::Well, 20));
  assert(s.disruptTransport("two", "car", 21));
  assert(s.restore(s.snapshot(21)));
  assert(!s.acceptBooking("two", "facility", true, true, 0, true, 21));
  assert(s.boardTransport("two", "second", "rear", true, 22));
  assert(!s.transitionCustody("two", CustodyState::Booked, 22));
  assert(!s.acceptBooking("two", "facility", true, true, 0, false, 22));
  assert(s.acceptBooking("two", "facility", true, true, 0, true, 23));
  assert(s.resolveIncident("call", 24));
  assert(s.restore(s.snapshot(24)));
  auto bad = s.snapshot(24);
  for (auto &r : bad.custody)
    if (r.civilianId == "two")
      r.procedure->legs.back().seat = "bad";
  assert(!s.restore(bad));
}
