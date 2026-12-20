#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
static void stolenVehicles() {
  InMemoryPersistence db;
  Simulation s(db);
  assert(s.addAgency({"pd", "Central", Service::Police, {{0, 0}, {200, 200}}}));
  assert(
      s.addAgency({"other", "Other", Service::Police, {{0, 0}, {200, 200}}}));
  assert(s.addOfficer({"second", "pd", "Patrol", {5, 0}}));
  assert(s.addOfficer({"first", "pd", "Patrol", {1, 0}}));
  assert(s.addOfficer({"far", "pd", "Patrol", {51, 0}}));
  assert(s.addOfficer({"outside", "other", "Patrol"}));
  assert(s.addOfficer({"off", "pd", "Patrol", {}, {}, UnitState::OffDuty}));
  assert(s.addOfficer({"busy", "pd", "Patrol"}));
  assert(s.startTrafficStop({"routine", "busy", "van"}));
  assert(s.openInvestigation({"theft", "pd", "Stolen vehicle"}));
  assert(s.addCamera({"cam", "pd", {}, 20, true, 80, 4}));
  PlateWatch w{"pd", "TQ", "theft", 0, 50};
  w.stolen = StolenVehicle{{"Aster", "Vale", ""}, 50, 15};
  assert(!s.watchPlate(w));
  w.stolen->description.color = "blue";
  assert(s.watchPlate(w));
  VehicleObservation camera{"unknown", "hidden", {1, 0}};
  camera.plateVisible = false;
  assert(s.captureVehicle("cam", "hidden", camera, "TQ", 1, 1));
  camera.plateVisible = true;
  assert(s.captureVehicle("cam", "blur", camera, "TQ", .3, 2));
  assert(s.radioHistory().empty());
  assert(s.captureVehicle("cam", "clip", camera, "TQ", .96, 3));
  assert(s.radioHistory().size() == 2);
  const auto msg = s.radioHistory().front();
  assert(msg.recipientId == "first" && msg.stolenAlert &&
         msg.stolenAlert->description == w.stolen->description);
  assert(s.stolenAlertsFor("second", 3).size() == 1);
  assert(s.stolenAlertsFor("outside", 3).empty());
  assert(s.knowledgeFor("first", "TQ", 3).empty());
  assert(!s.verifyPlate("cam", "clip", "first", "TQ", 3));
  auto forged = msg;
  forged.id = "fake";
  assert(!s.transmitRadio(forged));
  const auto saved = s.snapshot(3);
  auto bad = saved;
  bad.radioHistory.front().stolenAlert->siteId = "missing";
  assert(!s.restore(bad));
  assert(s.restore(saved));
  VehicleObservation obs{"car", "driver", {5, 0}};
  obs.plateFlagged = true;
  const auto decision = s.assessTrafficViolation(s.officers().at("first"), obs);
  assert(decision.followVehicle && decision.runPlate && !decision.initiateStop);
  obs.speedKph = 60;
  obs.postedLimitKph = 45;
  assert(s.assessTrafficViolation(s.officers().at("first"), obs).initiateStop);
  obs.speedKph = 40;
  const auto expected = w.stolen->description;
  auto attempt = [&](Tick now) {
    return s.startStolenVehicleStop(msg.id, "first", obs, "TQ", expected, now);
  };
  assert(!s.startStolenVehicleStop(msg.id, "second", obs, "TQ", expected, 4));
  obs.plateVisible = false;
  assert(!attempt(4));
  obs.plateVisible = true;
  obs.position = {17, 0};
  assert(!attempt(4));
  obs.position = {5, 0};
  assert(!s.startStolenVehicleStop(msg.id, "first", obs, "QT", expected, 4));
  assert(!s.startStolenVehicleStop(msg.id, "first", obs, "TQ",
                                   {"Other", "Vale", "blue"}, 4));
  assert(!s.startStolenVehicleStop(msg.id, "first", obs, "TQ",
                                   {"Aster", "Van", "blue"}, 4));
  assert(!s.startStolenVehicleStop(msg.id, "first", obs, "TQ",
                                   {"Aster", "Vale", "red"}, 4));
  assert(!s.trafficStops().contains("driver") &&
         s.investigations().at("theft").evidence.empty());
  assert(!attempt(50));
  assert(s.restore(saved));
  assert(s.clearPlateWatch("theft", "TQ", 4));
  assert(s.restore(s.snapshot(4)) && !attempt(5));
  assert(s.captureVehicle("cam", "recovered", camera, "TQ", 1, 6));
  assert(s.radioHistory().size() == 2);
  assert(s.restore(saved));
  assert(attempt(5));
  assert(s.trafficStops().at("driver").officerId == "first");
  assert(!s.trafficStops().at("driver").safeToRelease);
  assert(s.officers().at("first").autoRecording);
  assert(s.investigations().at("theft").evidence.size() == 1);
  assert(s.knowledgeFor("first", "TQ", 5).size() == 1);
  assert(s.knowledgeFor("second", "TQ", 5).empty());
  assert(s.knowledgeFor("first", "hidden", 5).empty());
  assert(s.restore(s.snapshot(5)));
  assert(s.stolenAlertsFor("second", 5).empty());
  assert(s.endTrafficStop("driver", 6));
  assert(!attempt(7));
  assert(!s.startStolenVehicleStop(saved.radioHistory.back().id, "second", obs,
                                   "TQ", expected, 7));
}

static void splitResponse(Simulation &s, const EntityId &id,
                          VehicleObservation car) {
  const auto before = s.snapshot(8);
  assert(s.orderVehicleExits(id, car, {"driver", "rear", "front"}, 8));
  assert(!s.reportOccupantFlight(id, "stranger", {51, 0}, 9));
  assert(s.reportOccupantFlight(id, "rear", {51, 0}, 9));
  assert(s.incidents().at(id).waitingForCover);
  assert(!s.reportOccupantFlight(id, "rear", {51, 0}, 9));
  assert(!s.beginFootPursuit(id, "rear", {51, 0}, true, 9));
  assert(s.addOfficer({"third", "pd", "Relief", {80, 0}}));
  assert(s.dispatch(10).size() == 1);
  assert(!s.beginFootPursuit(id, "rear", {54, 0}, true, 10));
  assert(s.updateTravel({id, "third", TravelEvent::Arrived, {55, 0}, 11}));
  assert(!s.beginFootPursuit(id, "rear", {56, 0}, false, 11));
  assert(s.beginFootPursuit(id, "rear", {56, 0}, true, 11) == "third");
  assert(s.officers().at("third").autoRecording);
  assert(!s.updateFootPursuit(id, "lead", {100, 0}, {101, 0}, 12));
  assert(s.updateFootPursuit(id, "third", {100, 0}, {101, 0}, 12));
  assert(!s.updateFootPursuit(id, "third", {90, 0}, {95, 0}, 11));
  assert(s.officers().at("backup").pursuitIncident.empty());
  assert(s.officers().at("lead").pursuitIncident.empty());
  const auto chase = s.snapshot(12);
  auto bad = chase;
  bad.incidents.front().flights.front().pursuer = "lead";
  assert(!s.restore(bad));
  assert(s.restore(chase));
  assert(s.reportOccupantFlight(id, "driver", {45, 0}, 13));
  assert(!s.beginFootPursuit(id, "driver", {46, 0}, true, 13));
  assert(s.incidents().at(id).follow->current == 2);
  assert(s.cancelVehicleFollow(id, 14));
  assert(s.officers().at("third").pursuitIncident.empty());
  assert(s.restore(s.snapshot(14)));
  assert(s.restore(chase));
  assert(s.updateTravel(
      {id, "backup", TravelEvent::OfficerDown, {45, 0}, 13, 0, "medical"}));
  assert(s.incidents().at(id).flights.front().state == FlightState::CalledOff);
  assert(!s.reportOccupantExited(id, "driver", 14));
  assert(s.restore(chase));
  assert(s.reportOccupantExited(id, "driver", 13));
  assert(s.confirmOccupantSecured(id, "driver", 14));
  assert(!s.reportOccupantFlight(id, "driver", {55, 0}, 14));
  assert(s.incidents().at(id).follow->current == 2);
  assert(s.reportOccupantExited(id, "front", 15));
  assert(s.confirmOccupantSecured(id, "front", 16));
  assert(s.incidents().at(id).follow->phase == FollowPhase::Clear);
  assert(!s.resolveIncident(id, 16));
  assert(s.finishFootPursuit(id, "rear", FlightState::LostSight, 17));
  assert(!s.updateFootPursuit(id, "third", {130, 0}, {140, 0}, 18));
  assert(s.incidents().at(id).flights.front().lastSeen.x == 101);
  assert(!s.resolveIncident(id, 18));
  assert(s.updateTravel({id, "third", TravelEvent::Arrived, {50, 0}, 20}));
  assert(s.resolveIncident(id, 20));
  assert(s.restore(s.snapshot(20)));
  assert(s.restore(before));
  assert(s.orderVehicleExits(id, car, {"driver", "rear"}, 8));
  assert(s.reportOccupantExited(id, "driver", 9));
  assert(s.reportOccupantFlight(id, "driver", {48, 0}, 10));
  assert(!s.confirmOccupantSecured(id, "driver", 10));
  assert(s.incidents().at(id).follow->current == 1);
  assert(s.finishFootPursuit(id, "driver", FlightState::LostSight, 11));
  assert(s.restore(before));
}

static void controlledStop() {
  InMemoryPersistence db;
  Simulation s(db);
  assert(s.addAgency({"pd", "Central", Service::Police, {{0, 0}, {200, 200}}}));
  assert(s.addOfficer({"lead", "pd", "Patrol", {1, 0}}));
  assert(s.openInvestigation({"theft", "pd", "Theft"}));
  assert(s.addCamera({"market", "pd", {}, 20, true}));
  PlateWatch watch{"pd", "TQ", "theft", 0, 100};
  VehicleDescription desc{"Aster", "Vale", "blue"};
  watch.stolen = StolenVehicle{desc, 50, 20};
  assert(s.watchPlate(watch));
  VehicleObservation car{"van", "driver", {4, 0}, 35, 50};
  assert(s.captureVehicle("market", "clip", car, "TQ", 1, 1));
  const auto id = s.stolenAlertsFor("lead", 1).at(0).id;
  assert(!s.beginStolenVehicleFollow(id, "lead", car, "XX", desc, 2));
  assert(s.beginStolenVehicleFollow(id, "lead", car, "TQ", desc, 2));
  assert(s.trafficStops().empty());
  assert(!s.startTrafficStop({"driver", "lead", "van"}));
  assert(!s.signalHighRiskStop(id, StopRisk::VisibleWeapon, true, 2));
  assert(s.requestCover(id, "lead", 3));
  assert(s.incidents().at(id).waitingForCover);
  assert(s.addOfficer({"backup", "pd", "Patrol", {10, 0}}));
  assert(s.dispatch(4).size() == 1);
  assert(s.trackVehicle(id, {2, 0}, car, 4));
  assert(!s.signalHighRiskStop(id, StopRisk::VisibleWeapon, true, 4));
  auto following = s.snapshot(4);
  assert(s.loseVehicle(id,"backup",.1,5));
  assert(s.radioHistory().back().status==TransmissionStatus::Interfered);
  assert(!s.trackVehicle(id,{2,0},car,6));
  assert(s.restore(s.snapshot(6)));
  assert(!s.reacquireVehicle(id,{2,0},car,"TQ",{"Aster","Vale","red"},7));
  assert(!s.reacquireVehicle(id,{2,0},car,"wrong",desc,7));
  assert(!s.trackVehicle(id,{2,0},car,7));
  assert(s.reacquireVehicle(id,{2,0},car,"TQ",desc,8));
  assert(s.loseVehicle(id,"backup",1,9));
  assert(s.radioHistory().back().status==TransmissionStatus::Delivered);
  assert(s.radioHistory().back().message.find("tick 8")!=std::string::npos);
  assert(s.restore(following));
  assert(s.neglectCall("lead", 5));
  assert(!s.officers().at("backup").response);
  assert(s.restore(following));
  assert(s.updateTravel({id, "lead", TravelEvent::Congestion, {2, 0}, 5, 2}));
  assert(!s.trackVehicle(id, {3, 0}, car, 6));
  assert(s.trackVehicle(id, {3, 0}, car, 7));
  assert(s.restore(following));
  assert(s.addOfficer({"relief", "pd", "Replacement", {16, 0}}));
  assert(s.updateTravel(
      {id, "backup", TravelEvent::Breakdown, {6, 0}, 5, 0, "tow"}));
  assert(s.officers().at("relief").response &&
         s.officers().at("relief").response->incidentId == id);
  assert(s.restore(following));
  assert(s.clearPlateWatch("theft", "TQ", 5));
  assert(!s.officers().at("lead").response &&
         !s.officers().at("backup").response);
  assert(s.restore(following));
  s.tick(100);
  assert(s.incidents().at(id).state == IncidentState::Resolved);
  assert(s.restore(following));
  assert(s.updateTravel(
      {id, "lead", TravelEvent::Breakdown, {2, 0}, 5, 0, "tow"}));
  assert(!s.officers().at("backup").response && !s.incidents().at(id).follow);
  assert(s.restore(following));
  assert(s.updateTravel({id, "backup", TravelEvent::Arrived, {4, 0}, 5}));
  car.position = {50, 0};
  assert(s.trackVehicle(id, {48, 0}, car, 6));
  assert(!s.signalHighRiskStop(id, StopRisk::VisibleWeapon, true, 6));
  assert(s.updateTravel({id, "backup", TravelEvent::Arrived, {45, 0}, 7}));
  assert(!s.signalHighRiskStop(id, StopRisk::VisibleWeapon, true, 7));
  assert(s.trackVehicle(id, {49, 0}, car, 7));
  assert(!s.signalHighRiskStop(id, StopRisk::None, true, 7));
  assert(!s.signalHighRiskStop(id, StopRisk::VisibleWeapon, false, 7));
  assert(s.signalHighRiskStop(id, StopRisk::VisibleWeapon, true, 7));
  assert(s.trafficStops().at("driver").documents ==
         DocumentStatus::NotRequested);
  assert(s.officers().at("lead").autoRecording);
  assert(!s.orderVehicleExits(id, car, {"driver", "passenger"}, 8));
  car.speedKph = 0;
  splitResponse(s, id, car);
  assert(!s.orderVehicleExits(id, car, {"driver", "driver"}, 8));
  assert(!s.orderVehicleExits(id, car, {"passenger", "driver"}, 8));
  std::vector<EntityId> commands;
  s.subscribe([&](const SimulationEvent &event) {
    if (event.kind == SimulationEventKind::OccupantExitOrdered)
      commands.push_back(event.secondaryId);
  });
  assert(s.orderVehicleExits(id, car, {"driver", "passenger"}, 8));
  assert(!s.resolveIncident(id, 8));
  assert(!s.reportOccupantExited(id, "passenger", 9));
  assert(!s.confirmOccupantSecured(id, "driver", 9));
  auto encounter = s.incidents().at(id).follow->encounter;
  auto response =
      s.updateApprehension(encounter, ComplianceSignal::Resisting, false, 9);
  assert(response && !response->defensiveFireAuthorized);
  assert(s.reportOccupantExited(id, "driver", 10));
  assert(!s.reportOccupantExited(id, "passenger", 10));
  assert(commands.size() == 1 && commands.front() == "driver");
  auto saved = s.snapshot(10);
  auto bad = saved;
  bad.incidents.front().follow->current = 99;
  assert(!s.restore(bad));
  assert(s.restore(saved));
  assert(s.confirmOccupantSecured(id, "driver", 11));
  assert(commands.size() == 2 && commands.back() == "passenger");
  assert(!s.confirmOccupantSecured(id, "driver", 11));
  assert(s.reportOccupantExited(id, "passenger", 12));
  assert(s.confirmOccupantSecured(id, "passenger", 13));
  assert(s.incidents().at(id).follow->phase == FollowPhase::Clear);
  assert(s.resolveIncident(id, 14));
  assert(s.endTrafficStop("driver", 15));
  assert(s.restore(s.snapshot(15)));
}

int main() {
  controlledStop();
  stolenVehicles();
  InMemoryPersistence db;
  Simulation s(db);
  assert(s.addAgency({"pd", "Central", Service::Police, {{0, 0}, {100, 100}}}));
  assert(
      s.addAgency({"other", "Other", Service::Police, {{0, 0}, {100, 100}}}));
  assert(s.addOfficer({"unit", "pd", "Patrol"}));
  assert(s.addOfficer({"peer", "pd", "Patrol"}));
  assert(s.addOfficer({"outside", "other", "Patrol"}));
  assert(s.openInvestigation({"case", "pd", "Missing vehicle"}));
  assert(!s.addCamera({"invalid", "pd", {}, 0, true}));
  assert(s.addCamera({"cam", "pd", {}, 20, true, 80, 4}));
  assert(s.addCamera({"video", "pd", {}, 20, false, 30, 1}));
  assert(!s.watchPlate({"other", "AZ", "case", 0, 50}));
  assert(s.watchPlate({"pd", "AZ", "case", 0, 50}));
  VehicleObservation v{"car", "secret", {25, 0}};
  assert(!s.captureVehicle("cam", "far", v, "AZ", 1, 1));
  v.position = {3, 4};
  v.plateVisible = false;
  assert(s.captureVehicle("cam", "hidden", v, "AZ", 1, 1));
  v.plateVisible = true;
  assert(s.captureVehicle("cam", "blur", v, "AZ", .4, 2));
  assert(s.captureVehicle("cam", "hit", v, "AZ", 1, 3));
  assert(!s.captureVehicle("cam", "hit", v, "AZ", 1, 3));
  assert(s.captureVehicle("video", "first", v, "AZ", 1, 3));
  assert(s.captureVehicle("video", "next", v, "AZ", 1, 4));
  auto feed = s.cameraFeed("cam", "unit", 4);
  assert(feed && feed->size() == 3 && feed->at(0).plate.empty() &&
         feed->at(1).plate.empty());
  assert(feed->back().investigationId == "case");
  assert(!s.cameraFeed("cam", "outside", 4));
  assert(!s.cameraFeed("cam", "player", 4));
  auto normal = s.cameraFeed("video", "unit", 4);
  assert(normal->size() == 1 && normal->front().plate.empty());
  assert(s.knowledgeFor("unit", "AZ", 4).empty());
  assert(!s.verifyPlate("cam", "hit", "outside", "AZ", 4));
  assert(!s.verifyPlate("cam", "hit", "unit", "AX", 4));
  assert(s.verifyPlate("cam", "hit", "unit", "AZ", 5));
  assert(!s.verifyPlate("cam", "hit", "unit", "AZ", 5));
  assert(s.investigations().at("case").evidence.size() == 1);
  assert(s.knowledgeFor("unit", "AZ", 5).size() == 1);
  assert(s.knowledgeFor("unit", "AZ", 4).empty());
  assert(s.knowledgeFor("peer", "AZ", 5).empty() &&
         s.knowledgeFor("unit", "secret", 5).empty());
  assert(s.assessThreat("unit", "AZ", 5).threshold == LegalThreshold::None);
  auto first = s.beginCameraPuzzle("cam", "player", 6);
  assert(first && !s.solveCameraPuzzle("cam", "intruder", first->symbols, 7));
  assert(!s.solveCameraPuzzle("cam", "player", {}, 7));
  assert(!s.beginCameraPuzzle("cam", "player", 8));
  auto p = s.beginCameraPuzzle("cam", "player", 22);
  assert(p && s.restore(s.snapshot(22)));
  assert(s.solveCameraPuzzle("cam", "player", p->symbols, 23));
  assert(!s.solveCameraPuzzle("cam", "player", p->symbols, 23));
  auto guest = s.cameraFeed("cam", "player", 24);
  assert(guest->back().investigationId.empty() &&
         guest->back().verifiedBy.empty());
  assert(!s.cameraFeed("video", "player", 24));
  assert(!s.cameraFeed("cam", "player", 53));
  assert(!s.interruptCamera("cam", "outside", 24));
  assert(s.interruptCamera("cam", "player", 24));
  assert(!s.captureVehicle("cam", "gap", v, "AZ", 1, 25));
  assert(s.restore(s.snapshot(25)));
  assert(s.captureVehicle("cam", "again", v, "AZ", 1, 32));
  assert(!s.verifyPlate("cam", "again", "unit", "AZ", 50));
  assert(!s.cameraFeed("cam", "player", 50));
  s.tick(120);
  assert(s.cameraFeed("cam", "unit", 120)->empty());
  assert(s.investigations().at("case").evidence.size() == 1);
  auto bad = s.snapshot(120);
  bad.cityCameras.sites.at("cam").site.radius = -1;
  assert(!s.restore(bad));
  assert(s.restore(s.snapshot(120)));
}
