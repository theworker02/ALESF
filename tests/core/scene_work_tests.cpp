#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence db;
  Simulation s(db);
  for (auto [name, role] : {std::pair{"pd", Service::Police},
                            {"ems", Service::Medical},
                            {"fire", Service::Fire}}) {
    assert(s.addAgency({name, name, role, {{0, 0}, {100, 100}}}));
    assert(s.addOfficer({name, name, name, {1, 1}}));
  }
  auto arrive = [&](EntityId id, EntityId actor, Tick t) {
    assert(s.updateTravel({id, actor, TravelEvent::Arrived, {1, 1}, t}));
  };
  auto start = [&](EntityId id, IncidentKind kind, Tick t) {
    Incident c{id, kind, {1, 1}, 1, t};
    c.requiresFire = kind == IncidentKind::Fire;
    assert(s.reportIncident(c));
    assert(!s.dispatch(t).empty());
    arrive(id, "pd", t);
  };
  assert(s.addBusiness({"shop", BusinessKind::Store, {1, 1}}));
  assert(s.pressBusinessPanic("panic", "shop", 1));
  assert(!s.alarmCallback("panic", "shop", false, false, 2));
  assert(s.alarmCallback("panic", "shop", true, true, 2));
  assert(!s.confirmFalseAlarm("panic", 3));
  assert(s.restore(s.snapshot(3)));
  s.dispatch(3);
  arrive("panic", "pd", 4);
  assert(s.resolveIncident("panic", 4));
  assert(s.pressBusinessPanic("false", "shop", 5));
  assert(s.alarmCallback("false", "shop", true, false, 5));
  start("loss", IncidentKind::Crime, 6);
  assert(s.reportProperty("loss", "pd", {"case", "one", "ring", "gold", 6}));
  assert(!s.reportProperty("loss", "pd", {"case", "one", "ring", "gold", 6}));
  assert(s.reportProperty("loss", "pd", {"case", "two", "ring", "brass", 7}));
  assert(s.investigations().at("case").leadConfidence == 0);
  assert(s.resolveIncident("loss", 7));

  start("noise", IncidentKind::Disturbance, 8);
  ConductReport r{
      "pd", "one", 8, Conduct::LoudSpeech, KnowledgeSource::DirectObservation,
      1,    true};
  assert(s.assessNoise("noise", r, 8, 8) == Disposition::RequestQuiet);
  r.conduct = Conduct::UnreasonableNoise;
  r.at = 9;
  assert(s.assessNoise("noise", r, 9, 9) == Disposition::Warn);
  r.at = 10;
  assert(s.assessNoise("noise", r, 9, 10) == Disposition::Investigate);
  assert(s.incidents().at("noise").reviews.size() == 2);
  assert(s.separateParty("noise", {"one", "pd", false, false, 10}));
  assert(s.separateParty("noise", {"two", "pd", true, true, 10}));
  assert(s.incidents().at("noise").work->parties.size() == 2);
  assert(!s.startAid("noise", "pd", false, true, 11));
  assert(s.startAid("noise", "pd", true, true, 11) == 1);
  assert(s.dispatch(11).size() == 1);
  arrive("noise", "ems", 12);
  assert(!s.acceptCare("noise", "ems", 12));
  assert(s.finishAid("noise", "pd", 1, false, true, 12));
  assert(s.incidents().at("noise").work->aid.back().result ==
         AidResult::Interrupted);
  assert(s.startAid("noise", "pd", true, true, 13) == 2);
  assert(!s.finishAid("noise", "pd", 1, true, true, 13));
  assert(s.restore(s.snapshot(13)));
  assert(s.finishAid("noise", "pd", 2, true, true, 14));
  assert(s.acceptCare("noise", "ems", 14));
  assert(s.resolveIncident("noise", 14));

  start("smoke", IncidentKind::Fire, 15);
  assert(!s.transferFireLead("smoke", "pd", "fire", "west", 15));
  arrive("smoke", "fire", 16);
  assert(s.transferFireLead("smoke", "pd", "fire", "west", 16));
  assert(s.requestCare("smoke", "pd", 17));
  assert(s.dispatch(17).size() == 1);
  arrive("smoke", "ems", 17);
  assert(s.acceptCare("smoke", "ems", 17));
  assert(!s.logAccess("smoke", "pd", "visitor", true, false, 17));
  assert(s.logAccess("smoke", "pd", "visitor", true, true, 18));
  assert(!s.resolveIncident("smoke", 18));
  assert(s.logAccess("smoke", "pd", "visitor", false, false, 19));
  assert(!s.logAccess("smoke", "pd", "visitor", false, false, 19));
  assert(s.resolveIncident("smoke", 20));

  start("contact", IncidentKind::HostageSituation, 21);
  assert(s.connectNegotiator("contact", "pd", 0, 21));
  assert(s.proposeCommitment("contact", "pd", 1, "call again", 22));
  assert(s.answerCommitment("contact", "pd", 1, true, 23));
  assert(s.proposeCommitment("contact", "pd", 1, "not confirmed", 24));
  assert(s.endDialogue("contact", "pd", 1, false, 25));
  assert(!s.resolveIncident("contact", 25));
  assert(s.restore(s.snapshot(25)));
  assert(s.connectNegotiator("contact", "pd", 1, 26));
  assert(!s.answerCommitment("contact", "pd", 1, true, 26));
  assert(s.incidents().at("contact").work->commitments.size() == 1);
  assert(s.endDialogue("contact", "pd", 2, true, 27));
  assert(s.resolveIncident("contact", 27));

  start("line", IncidentKind::Disturbance, 28);
  assert(s.restrictPath("line", "pd", "road", "utility", 28));
  assert(!s.clearPath("line", "other", "road", 29));
  assert(s.updateTravel(
      {"line", "pd", TravelEvent::OfficerDown, {1, 1}, 30, 0, "down"}));
  assert(s.pathRestricted("road"));
  assert(!s.clearPath("line", "utility", "road", 30));
  assert(s.incidents().at("line").work->guard.empty());
  assert(s.restore(s.snapshot(30)));
  assert(s.addOfficer({"backup", "pd", "Backup", {1, 1}}));
  assert(s.addOfficer({"extra", "pd", "Extra", {1, 1}}));
  assert(s.addOfficer({"third", "pd", "Third", {1, 1}}));
  s.dispatch(31);
  const auto actor = s.incidents().at("line").assignedOfficerIds.at(0);
  assert(!s.acceptGuard("line", actor, 31));
  arrive("line", actor, 32);
  assert(s.acceptGuard("line", actor, 32));
  assert(!s.resolveIncident("line", 32));
  assert(s.clearPath("line", "utility", "road", 33));
  assert(!s.pathRestricted("road"));
  assert(s.resolveIncident("line", 34));
  auto bad = s.snapshot(34);
  assert(s.restore(bad));
  for (auto &c : bad.incidents)
    if (c.id == "smoke")
      c.work->access.pop_back();
  assert(!s.restore(bad));
}
