#include "civic_sentinel/simulation.hpp"
#include <cassert>
#include <limits>
using namespace civic_sentinel;
int main() {
  InMemoryPersistence db;
  Simulation s(db);
  assert(s.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  assert(s.addAgency({"ems", "Medic", Service::Medical, {{0, 0}, {100, 100}}}));
  assert(s.addBusiness({"cafe", BusinessKind::Restaurant, {1, 1}}));
  assert(s.addBusiness({"mall", BusinessKind::Store, {2, 2}}));
  assert(s.addOfficer({"a", "pd", "A", {1, 1}}));
  assert(s.addOfficer({"closed", "pd", "C", {}, {}, UnitState::OffDuty}));
  assert(s.addOfficer({"medic", "ems", "M"}));
  assert(s.startTrafficStop({"driver", "a", "sedan"}));
  assert(s.reportIncident({"routine", IncidentKind::Disturbance, {2, 2}}));
  assert(s.dispatch(1).empty());
  assert(!s.pressBusinessPanic("bogus", "none", 1));
  assert(s.pressBusinessPanic("alarm", "cafe", 2));
  assert(!s.pressBusinessPanic("alarm2", "cafe", 2));
  assert(s.trafficStops().at("driver").divertedTo == "alarm");
  assert(!s.submitDocuments("driver", DocumentStatus::Presented, 3));
  assert(s.officers().at("a").response->incidentId == "alarm");
  assert(s.confirmFalseAlarm("alarm", 3));
  assert(s.officers().at("a").response->incidentId == "routine");
  assert(s.updateTravel({"routine", "a", TravelEvent::Arrived, {1, 1}, 4}));
  assert(s.resolveIncident("routine", 4));
  assert(s.startTrafficStop({"driver", "a", "sedan", {}, false, 5}));
  assert(s.submitDocuments("driver", DocumentStatus::Presented, 6));
  assert(s.pressBusinessPanic("shop", "mall", 7));
  assert(!s.trafficStops().at("driver").ended);
  assert(s.setStopSafeToRelease("driver", true, 8));
  assert(s.dispatch(8).size() == 1);
  assert(!s.closeDeferredReport("a","shop","driver",8,"released",8));
  assert(s.confirmFalseAlarm("shop", 9));
  assert(s.restore(s.snapshot(9)));
  assert(s.closeDeferredReport("a","shop","driver",8,"released",9));
  assert(!s.closeDeferredReport("a","shop","driver",8,"repeat",9));
  assert(s.trafficStops().at("driver").ended);

  assert(s.addOfficer({"b", "pd", "B", {2, 2}}));
  assert(s.addOfficer({"busy", "pd", "Busy", {5, 5}}));
  assert(s.startTrafficStop({"two", "b", "truck", {}, false, 10}));
  assert(s.startTrafficStop({"risk", "busy", "car", {}, false, 10, false}));
  assert(!s.pressOfficerPanic("bad", "closed", {}, 11));
  assert(!s.pressOfficerPanic("bad", "medic", {}, 11));
  assert(s.pressOfficerPanic("help", "a", {1, 2}, 11));
  assert(!s.pressOfficerPanic("dupe", "a", {}, 11));
  assert(s.radioHistory().size() == 2);
  assert(s.radioHistory()[0].recipientId == "b" &&
         s.radioHistory()[1].recipientId == "busy");
  assert(s.radioHistory()[0].distressIncident == "help");
  assert(s.radioHistory()[0].priority == TransmissionPriority::Emergency);
  assert(!s.officers().at("a").response);
  assert(!s.trafficStops().at("risk").ended);
  assert(s.trafficStops().at("two").ended);
  assert(s.incidents().at("help").assignedOfficerIds.size() == 1);
  auto save = s.snapshot(11);
  assert(s.restore(save));
  save.radioHistory[0].distressIncident = "missing";
  assert(!s.restore(save));
  assert(s.addOfficer({"late", "pd", "L"}));
  assert(s.dispatch(12).at(0).officerId == "late");
  assert(s.updateTravel({"help", "b", TravelEvent::Arrived, {1, 2}, 13}));
  assert(!s.confirmFalseAlarm("help", 13));
  assert(s.updateTravel({"help", "late", TravelEvent::Arrived, {1, 2}, 13}));
  assert(s.resolveIncident("help", 14));
  assert(s.officers().at("a").distressId.empty());

  Simulation p(db);
  assert(p.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  Officer funny{"fun", "pd", "Patrol"};
  funny.personality.demeanor = Demeanor::Humorous;
  funny.personality.corrupt = true;
  assert(p.addOfficer(funny));
  std::string line;
  p.subscribe([&](const SimulationEvent &e) {
    if (e.kind == SimulationEventKind::OfficerDialogue)
      line = e.detail;
  });
  assert(p.startTrafficStop({"visitor", "fun", "van"}));
  assert(line.find("paperwork") != std::string::npos);
  assert(p.offerBribe("visitor", 1).value());
  assert(p.trafficStops().at("visitor").ended);
  assert(!p.offerBribe("visitor", 1));
  Officer lead{"lead", "pd", "Supervisor"};
  lead.rank = PoliceRank::Sergeant;
  lead.personality.experience = 1;
  lead.personality.neglectsDuty = true;
  assert(p.addOfficer(lead));
  assert(p.idleOfficer("lead", 2, 10));
  assert(p.idleOfficer("fun", 2, 10));
  assert(p.reportIncident({"low", IncidentKind::Disturbance, {}}));
  assert(p.dispatch(3).at(0).officerId == "fun");
  assert(p.reportIncident({"low2", IncidentKind::Disturbance, {}}));
  assert(p.dispatch(4).empty());
  assert(p.pressOfficerPanic("alert", "fun", {}, 5));
  assert(p.officers().at("lead").response->incidentId == "alert");
  assert(p.officers().at("lead").activity == DutyActivity::Patrol);
  assert(p.addIdentity({"civilian", "", "pd", "Lieutenant"}));
  assert(p.addCivilianVehicle("coupe", "civilian"));
  assert(p.attemptImpersonation("civilian", "coupe", "target",
                                {1, 0, 1, 1, 0, 0}, "silent", {1, 1}, 6)
             ->outcome == ComplianceOutcome::Comply);
  assert(!p.incidents().contains("silent"));
  assert(p.attemptImpersonation("civilian", "coupe", "target",
                                {0, 1, 0, 0, 1, 1}, "caller", {1, 1}, 6)
             ->outcome == ComplianceOutcome::SeekHelp);
  assert(p.incidents().at("caller").assignedOfficerIds.empty());
  assert(!p.startTrafficStop({"target", "civilian", "coupe"}));
  assert(!p.setSiren("civilian", "coupe", SirenMode::Wail, 6));
  assert(!p.setEmergencyLights("civilian", "coupe", true, 6));
  assert(!p.pressOfficerPanic("fake", "civilian", {}, 6));
  VehicleClaimObservation view{"fun", "civilian", "coupe", 7, 1, 0, true, true};
  auto patrol = p.observeOfficerClaim(view);
  assert(patrol->identityDisputed);
  view.observerId = "lead";
  assert(p.observeOfficerClaim(view)->confidence > patrol->confidence);
  view.visibility = 0;
  assert(!p.observeOfficerClaim(view)->identityDisputed);
  assert(p.addIdentity({"plain", "pd", "pd", "Officer", true, true}));
  assert(p.addCivilianVehicle("sedan", "plain"));
  view = {"lead", "plain", "sedan", 8, 1, 0, true, true, true};
  assert(!p.observeOfficerClaim(view)->identityDisputed);
  assert(p.restore(p.snapshot(9)));
  assert(p.referrals().size() == 2);
  assert(!p.vehicles().at("coupe").emergencyCompatible);
  assert(p.memoriesFor("fun", "civilian").size() == 1);

  Simulation linked(db);
  assert(linked.addAgency({"pd", "PD", Service::Police, {{0, 0}, {100, 100}}}));
  assert(linked.addOfficer({"a", "pd", "Patrol"}));
  assert(
      linked.reportIncident({"minor", IncidentKind::TrafficViolation, {}, 1}));
  assert(linked.dispatch(0).size() == 1);
  assert(linked.updateTravel({"minor", "a", TravelEvent::Arrived, {}, 1}));
  assert(linked.startTrafficStop({"one", "a", "van", {}, false, 1}));
  assert(linked.reportIncident({"crime", IncidentKind::Crime, {}, 5, 2}));
  assert(linked.dispatch(2).size() == 1);
  assert(linked.incidents().at("minor").state == IncidentState::Resolved);
  assert(linked.officers().at("a").response->incidentId == "crime");

  Simulation shifts(db);
  assert(
      shifts.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {10, 10}}}));
  Officer unit{"day", "pd", "Day"};
  unit.personality.idleInterval = 10;
  unit.personality.idleDuration = 4;
  unit.personality.neglectsDuty = true;
  assert(shifts.addOfficer(unit));
  shifts.tick(10);
  shifts.tick(10);
  assert(shifts.referrals().size() == 1);
  assert(shifts.restore(shifts.snapshot(11)));
  assert(shifts.officers().at("day").activity == DutyActivity::NeglectingDuty);
  shifts.tick(14);
  assert(shifts.officers().at("day").activity == DutyActivity::Patrol);
  assert(shifts.startTrafficStop({"visitor", "day", "bike", {}, false, 15}));
  assert(shifts.offerBribe("visitor", 16) == false);
  assert(!shifts.trafficStops().at("visitor").ended);
  assert(shifts.pressOfficerPanic("assist", "day", {2, 2}, 17));
  assert(shifts.incidents().at("assist").assignedOfficerIds.empty());
  assert(!shifts.trafficStops().at("visitor").ended);
  assert(shifts.confirmFalseAlarm("assist", 18));
  assert(
      shifts.reportIncident({"pending", IncidentKind::Disturbance, {}, 2, 19}));
  for (Tick t = 80; t < 100; ++t)
    shifts.tick(t);
  assert(shifts.incidents().at("pending").severity == 3);
  assert(shifts.dispatch(100).empty());
  assert(!shifts.trafficStops().at("visitor").ended);
}
