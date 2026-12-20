#include "civic_sentinel/core/officer_shift.hpp"
#include "civic_sentinel/runtime/stop_director.hpp"
#include <cassert>
#include <set>
using namespace civic_sentinel;
using namespace civic_sentinel::high_risk;

struct Capture : IExecutionAdapter {
  std::set<std::string> clips;
  bool begin(const ExecutionRequest &r) override {
    return clips.insert(r.action.assetKey).second;
  }
  void cancel(const ExecutionRequest &r) override {
    clips.erase(r.action.assetKey);
  }
};

void runtime() {
  std::set<std::string_view> ids;
  for (const auto &row : catalog) {
    assert(ids.insert(row.id).second && lookup(row.state) == &row);
    assert(row.voice.pauseSeconds >= 1.5 && row.voice.pauseSeconds <= 4);
    assert(row.audio.local3D != row.audio.radio && !row.sources.empty());
    assert(!next(row.state, "") && !next(row.state, "invented"));
    for (auto target : row.reactions)
      assert(lookup(target));
    for (const auto &edge : row.guards)
      if (!edge.guard.empty())
        assert(next(row.state, edge.guard) == edge.target);
  }
  assert(ids.size() == 25);
  auto pose =
      solveArm({0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 8, 0}, {1, 0, 0}, 1);
  assert(pose && std::abs(pose->hand[13] - 2) < .001);
  assert(!solveArm({}, {}, {}, {}, {}, 1));
  InMemoryPersistence store;
  Simulation s(store);
  assert(s.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  assert(s.addOfficer({"A", "pd", "Lead"}));
  assert(s.addOfficer({"B", "pd", "Cover", {12, 0}}));
  assert(s.addCamera({"cam", "pd", {}, 20, true}));
  assert(s.openInvestigation({"case", "pd", "Theft"}));
  VehicleDescription desc{"Aster", "Vale", "blue"};
  PlateWatch watch{"pd", "TQ", "case", 0, 500};
  watch.stolen = StolenVehicle{desc, 20, 20};
  VehicleObservation car{"car", "driver", {2, 0}};
  assert(s.watchPlate(watch) &&
         s.captureVehicle("cam", "clip", car, "TQ", 1, 1));
  auto id = s.stolenAlertsFor("A", 2).at(0).id;
  assert(s.beginStolenVehicleFollow(id, "A", car, "TQ", desc, 2));
  StopDirector d(s, id, "A");
  for (const auto &b : catalog) {
    assert(d.enter(b.state, b.role));
    assert(d.current(b.layer) == b.state);
  }
  assert(!d.enter(State::LE_TRAFFIC_WATCH_SCENE, Role::CONTACT_OFFICER));
  Capture capture;
  ActionRuntime actions(capture);
  assert(d.animate(actions, State::LE_TRAFFIC_KEY_RADIO, "A", "ptt"));
  assert(actions.update() && capture.clips.size() == 2);
  auto synth = [](std::string_view, Voice, unsigned) {
    return std::vector<float>(800, .25f);
  };
  auto follow = State::LE_TRAFFIC_FOLLOW_OBSERVED;
  assert(!d.speak(follow, {}, 0, 8000, synth, 0));
  Slots slots{{"unit_id", "A"}, {"direction", "north"}, {"street", "Market"}};
  auto line = d.speak(follow, slots, 1, 8000, synth, 0, false, true);
  assert(line && line->line.route.openMic && line->line.route.local3D);
  assert(line->localPcm == std::vector<float>(800, .25f));
  assert(line->pcm.front() != line->localPcm.front());
  for (float sample : line->pcm)
    assert(std::isfinite(sample) && std::abs(sample) <= 1);
  assert(line && line->line.startsMs == 180 && line->line.endsMs == 320);
  assert(line->line.voice.rate > 1.08 && line->pcm.size() == 1120);
  assert(d.queueCover(*line, 0));
  assert(!d.deliverCover(1069, 3, true) && !s.officers().at("B").response);
  assert(!d.deliverCover(1070, 3, false) && !s.officers().at("B").response);
  assert(!d.speak(follow, slots, 0, 8000, synth, 1100));
  line = d.speak(follow, slots, 0, 8000, synth, 2400);
  assert(line && line->localPcm.empty() && !line->line.route.openMic);
  assert(line && d.queueCover(*line, 2400));
  assert(d.deliverCover(3470, 4, true));
  assert(!d.deliverCover(3470, 4, true));
  assert(s.updateTravel({id, "B", TravelEvent::Arrived, {5, 0}, 5}));
  assert(s.trackVehicle(id, {}, car, 5));
  assert(d.signal(StopRisk::ViolentThreat, true, 5));
  assert(d.observe(Layer::Coordination, "RolesConfirmed"));
  assert(d.exits(car, {"driver"}, 6));
  auto resist = d.respond(ComplianceSignal::Resisting, {}, 7);
  assert(resist && !resist->defensiveFireAuthorized && d.protectivePosture());
  assert(d.respond(ComplianceSignal::Surrendering, {}, 8));
  assert(!d.protectivePosture());
  assert(!d.respond(ComplianceSignal::Resisting, {}, 7));
  assert(d.react(Layer::Assessment, Signal::ON_IMMINENT_LETHAL_THREAT));
  assert(d.protectivePosture());
  assert(d.react(Layer::Assessment, Signal::ON_COMPLY) &&
         !d.protectivePosture());
}

Tick play(OfficerShift &shift) {
  Tick at = 0;
  while (auto p = shift.prompt()) {
    at = p->opens;
    assert(shift.press(p->symbol, at) ==
           (p->step == p->count ? SkillResult::Passed : SkillResult::Continue));
  }
  return at;
}
void routineStops() {
  InMemoryPersistence store;
  Simulation city(store);
  assert(
      city.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  assert(city.addOfficer({"A", "pd", "Lee"}));
  StopDirector d(city, "stop", "A");
  Tick now = 1;
  VehicleObservation car{"car", "driver", {}, 40, 50};
  assert(!d.beginRoutine(car, now));
  car.speedKph = 60;
  ViolationSource source{"radar","local-speed",0,0,.9,.8};
  assert(!d.beginRoutine(car,source,now));
  source.maxAge = 100;
  source.confidence = .7;
  assert(!d.beginRoutine(car,source,now));
  source.confidence = .9;
  std::set<State> visited;
  auto step = [&](std::string_view guard) {
    auto state = d.current(Layer::Routine);
    visited.insert(state);
    assert(!d.observe(Layer::Routine, guard));
    assert(!d.advanceRoutine(guard, 0));
    assert(d.advanceRoutine(guard, ++now, "ticket", 100));
  };
  for (bool cite : {false, true}) {
    assert(d.beginRoutine(car,source,++now));
    step("Verified");
    assert(!d.advanceRoutine("SiteSafe", now));
    step("Delivered");
    step("SiteSafe");
    assert(d.reportPullOver({{10,0},true,false,false},++now));
    assert(!d.advanceRoutine("Stopped",now));
    assert(city.officers().at("A").pursuitIncident.empty());
    assert(d.reportPullOver({{20,0},true,true,true},++now));
    for (auto g :
         {"Stopped", "Parked", "NoGlare",
          "DriverClear", "Blocked", "PassengerClear", "AtRear", "Observed",
          "Checked", "Heard", "Explained", "Distress", "Ready"})
      step(g);
    assert(city.trafficStops().at("driver").documents ==
           DocumentStatus::NotRequested);
    step("Heard");
    assert(city.trafficStops().at("driver").documents ==
           DocumentStatus::Requested);
    for (auto g : {"Wallet", "Separated", "Shown", "Presented", "Mismatch"})
      step(g);
    assert(!d.advanceRoutine("Cleared", now));
    for (auto g : {"Retry", "Shown", "Presented"})
      step(g);
    using enum DocumentCheck;
    assert(d.verifyDocuments({Valid,Unknown,NotRequired},++now));
    assert(!d.advanceRoutine("Verified",now));
    assert(!d.advanceRoutine("Mismatch",now));
    assert(city.restore(city.snapshot(now)));
    assert(d.verifyDocuments({Valid,Valid,NotRequired},++now));
    step("Verified");
    assert(!d.advanceRoutine("Cite", now));
    step(cite ? "Cite" : "Warn");
    step("Explained");
    if (!cite) assert(!city.deliverWarning("driver","A",now));
    assert(!d.advanceRoutine("Reentered", now));
    step("Returned");
    step("Reentered");
    assert(city.trafficStops().at("driver").ended);
    assert(city.trafficRecord("driver").size() == size_t(cite));
    assert(city.restore(city.snapshot(now)));
    const auto &audit = city.stopHistory().back().roadside;
    assert(audit.warningAt.has_value() == !cite);
    assert(audit.source && audit.source->speedKph==60 && audit.source->rule=="local-speed");
    assert(audit.pullOver && audit.pullOver->position.x==20);
    assert(audit.checks && audit.checks->cleared());
  }
  assert(visited.size() == 25);
  assert(d.beginRoutine(car, ++now));
  step("Verified");
  step("Delivered");
  step("SiteSafe");
  assert(city.endTrafficStop("driver", ++now));
  assert(d.current(Layer::Routine) == State::Done &&
         !d.advanceRoutine("Stopped", now));
}
int main() {
  routineStops();
  runtime();
  InMemoryPersistence store;
  Simulation s(store);
  assert(s.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  assert(s.addOfficer({"A", "pd", "Patrol"}));
  OfficerShift p(s, "A");
  assert(!OfficerShift(s, "civilian").onDuty());
  assert(!p.begin(DutyTask::BlendIn, "", "npc", 1));
  assert(s.addIdentity({"A", "pd", "", "", true, true}));
  assert(p.begin(DutyTask::BlendIn, "", "npc", 2));
  assert(p.press(0, 2) == SkillResult::Missed);
  assert(p.suspicion("npc") == .5 && p.suspicion("other") == 0);
  assert(p.begin(DutyTask::BlendIn, "", "npc", 3));
  assert(p.poll(p.prompt()->closes + 1) == SkillResult::Expired);
  assert(!p.begin(DutyTask::BlendIn, "", "npc", 40));
  assert(s.restore(s.snapshot(40)));
  assert(OfficerShift(s, "A").suspicion("npc") == 1.);
  assert(p.begin(DutyTask::BlendIn, "", "other", 40));
  assert(p.blendIn(play(p)));
  assert(s.openInvestigation({"case", "pd", "Theft"}));
  assert(s.scheduleWitnessVisit("visit", "case", "w", VisitPlace::Home, {2, 0},
                                100));
  assert(s.dispatch(100).size() == 1);
  assert(s.updateTravel({"visit", "A", TravelEvent::Arrived, {2, 0}, 102}));
  assert(p.begin(DutyTask::Interview, "visit", "w", 103));
  WitnessContact c;
  c.choice = WitnessChoice::Decline;
  assert(p.interview(c, play(p)) == VisitOutcome::Declined);
  assert(s.reportIncident({"fight", IncidentKind::Crime, {1, 0}, 3, 200}));
  assert(s.dispatch(200).size() == 1);
  assert(s.updateTravel({"fight", "A", TravelEvent::Arrived, {1, 0}, 202}));
  assert(!p.contact("fight", {"A", "x", 203, Conduct::LoudSpeech,
                              KnowledgeSource::DirectObservation, 1, true}));
  assert(p.contact("fight", {"A", "x", 204, Conduct::Assault,
                             KnowledgeSource::DirectObservation, 1, true}));
  assert(!p.begin(DutyTask::Restraint, "fight", "x", 205));
  assert(s.transitionCustody("x", CustodyState::Surrendered, 206));
  assert(p.begin(DutyTask::Restraint, "fight", "x", 207));
  assert(p.press((p.prompt()->symbol + 1) % 4, p.prompt()->opens) ==
         SkillResult::Missed);
  assert(!p.detain(225) &&
         s.custodyRecords().at("x").state == CustodyState::Surrendered);
  assert(p.begin(DutyTask::Restraint, "fight", "x", 226));
  auto t = play(p);
  assert(p.detain(t) && !p.detain(t));
  assert(s.custodyRecords().at("x").state == CustodyState::Detained);
  assert(s.restore(s.snapshot(t)));
}
