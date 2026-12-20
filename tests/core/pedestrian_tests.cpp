#include "civic_sentinel/runtime/stop_director.hpp"
#include <cassert>
#include <set>
using namespace civic_sentinel;
using namespace civic_sentinel::high_risk;

static void contactContinuity() {
  struct Adapter final : IExecutionAdapter {
    unsigned cancelled{};
    bool begin(const ExecutionRequest &) override { return true; }
    void cancel(const ExecutionRequest &) override { ++cancelled; }
  } adapter;
  InMemoryPersistence db;
  Simulation city(db);
  ActionRuntime runtime(adapter);
  assert(city.addAgency({"p","Police",Service::Police,{{0,0},{50,50}}}));
  assert(city.addOfficer({"officer","p","Officer"}));
  StopDirector d(city,"contact","officer");
  auto ask = [&](Tick now) {
    assert(d.beginPedestrian("guest",now));
    for (auto event : {"Approach","Clear","Introduced","Interested","Name"})
      assert(d.advancePedestrian(event,now));
    assert(d.compareIdentities({"one","two"},now));
  };
  ask(1);
  assert(!d.corroborateIdentity("two",false,1));
  assert(d.advancePedestrian("Decline",1));
  assert(d.confirmedIdentity().empty());
  assert(d.advancePedestrian("Clear",2));
  ask(3);
  assert(!d.corroborateIdentity("three",true,3));
  assert(d.corroborateIdentity("two",true,3));
  assert(d.confirmedIdentity()=="two");
  assert(!d.advancePedestrian("Detain",3,"damage",10));
  assert(city.shareKnowledge({"officer","guest",KnowledgeSource::Dispatch,"offense:damage",1,4,30}));
  assert(d.advancePedestrian("Detain",4,"damage",10));
  assert(d.animate(runtime,State::LE_PED_NOTICE,"officer","notice"));
  assert(runtime.update(4));
  assert(city.reportIncident({"urgent",IncidentKind::Crime,{2,2},5,5}));
  assert(city.dispatch(5).empty());
  assert(city.officers().at("officer").state==UnitState::PedestrianStop);
  auto held = city.snapshot(6);
  assert(d.advancePedestrian("Disproved",6));
  assert(!runtime.update(6) && adapter.cancelled==2);
  assert(city.dispatch(6).size()==1);

  InMemoryPersistence replayDb;
  Simulation replay(replayDb);
  assert(replay.restore(held));
  StopDirector resumed(replay,"contact","officer");
  assert(resumed.resumePedestrian(7) && resumed.pedestrianDetained());
  assert(resumed.current(Layer::Pedestrian)==State::LE_PED_NOTICE);
  assert(resumed.confirmedIdentity()=="two");
  assert(replay.dispatch(9).empty());
  replay.tick(10);
  assert(resumed.current(Layer::Pedestrian)==State::LE_PED_RELEASE);
  assert(resumed.advancePedestrian("Closed",10));
  assert(replay.dispatch(10).size()==1);
  assert(replay.memoriesFor("officer","guest").size()==1);
  Simulation expired(replayDb);
  assert(expired.restore(held));
  StopDirector stale(expired,"contact","officer");
  assert(!stale.resumePedestrian(12));
  assert(expired.officers().at("officer").state==UnitState::Available);
}

// Relative seconds from NYC CCRB 202300835, BR 16. Replay clock only.
// The voluntary game branch deliberately diverges at departure.
static void departureReplay(Simulation &city) {
  StopDirector session(city, "market", "A");
  assert(session.beginPedestrian("walker", 30));
  assert(session.advancePedestrian("Approach", 42));
  assert(session.advancePedestrian("Clear", 50));
  assert(session.advancePedestrian("Refresh", 53));
  assert(session.advancePedestrian("Refresh", 60));
  assert(session.advancePedestrian("Leave", 230));
  assert(
      !session.advancePedestrian("Detain", 233, "supervisor requested", 800));
  assert(!session.pedestrianDetained());
  assert(session.advancePedestrian("Clear", 233));
  for (Tick time : {249, 800, 988}) {
    assert(!session.advancePedestrian("Refresh", time));
    assert(session.current(Layer::Pedestrian) == State::Done);
  }
  assert(city.memoriesFor("A", "walker").empty());
}

int main() {
  contactContinuity();
  using enum State;
  InMemoryPersistence store;
  Simulation city(store);
  assert(city.addAgency({"P", "Metro", Service::Police, {{0, 0}, {50, 50}}}));
  assert(city.addOfficer({"A", "P", "Lee"}));
  assert(city.addOfficer({"B", "P", "Bo"}));
  departureReplay(city);
  StopDirector d(city, "contact", "A");
  auto layer = Layer::Pedestrian;
  auto state = [&] { return d.current(layer); };
  std::set<std::string_view> ids;
  for (auto &row : pedestrianCatalog) {
    assert(lookup(row.state) == &row && ids.insert(row.id).second);
    assert(!row.basis.empty() && !row.sources.empty());
    assert(!d.enter(row.state, row.role));
    for (auto edge : row.guards)
      if (!edge.guard.empty())
        assert(edge.target == Done || lookup(edge.target));
  }
  assert(ids.size() == 25);
  assert(!d.beginPedestrian("A", 1));
  assert(d.beginPedestrian("visitor", 1));
  assert(!d.beginRoutine({"veh", "driver", {}, 70, 50}, 2));
  assert(!d.observe(layer, "Approach"));
  assert(!d.advancePedestrian("Detain", 1, "hunch", 20));
  assert(d.advancePedestrian("Approach", 1));
  assert(d.react(layer, Signal::ON_ACTIVE_RESISTANCE_OR_FLIGHT));
  assert(!d.protectivePosture() && state() == LE_PED_DECLINE);
  assert(d.advancePedestrian("Clear", 2));
  assert(city.memoriesFor("A", "visitor").empty());
  assert(city.shareKnowledge({"B", "visitor", KnowledgeSource::Dispatch,
                              "offense:reported damage", 1, 1, 30}));
  assert(
      city.shareKnowledge({"A", "visitor", KnowledgeSource::DirectObservation,
                           "danger:visible weapon threat", 1, 1, 10}));
  assert(d.beginPedestrian("visitor", 3));
  assert(!d.advancePedestrian("Safety", 3, "visible weapon threat"));
  assert(!d.advancePedestrian("Detain", 3, "reported damage", 20));
  assert(city.shareKnowledge({"A", "visitor", KnowledgeSource::Dispatch,
                              "offense:reported damage", .9, 5, 15}));
  assert(!d.advancePedestrian("Detain", 4, "reported damage", 20));
  assert(d.advancePedestrian("Detain", 5, "reported damage", 20));
  assert(d.pedestrianDetained() &&
         !d.advancePedestrian("Safety", 5, "reported damage"));
  assert(!d.advancePedestrian("Safety", 5, "no basis"));
  assert(d.advancePedestrian("Safety", 6, "visible weapon threat"));
  assert(!d.advancePedestrian("Explained", 5));
  assert(d.advancePedestrian("Explained", 7) && state() == LE_PED_FRISK);
  assert(d.advancePedestrian("Refresh", 11) && state() == LE_PED_WITHDRAW);
  assert(!d.advancePedestrian("Safety", 12, "visible weapon threat"));
  assert(d.advancePedestrian("Refresh", 16) && state() == LE_PED_RELEASE);
  assert(!d.pedestrianDetained());
  assert(d.advancePedestrian("Refresh", 17));
  assert(d.advancePedestrian("Closed", 17));
  assert(city.memoriesFor("A", "visitor").size() == 1);
  assert(city.memoriesFor("B", "visitor").empty());
  assert(d.beginPedestrian("other", 18));
  assert(city.shareKnowledge({"A", "other", KnowledgeSource::DirectObservation,
                              "offense:missing item", .01, 18, 50}));
  assert(city.shareKnowledge({"A", "other", KnowledgeSource::WitnessInterview,
                              "offense:missing item", 1, 18, 50}));
  assert(!d.advancePedestrian("Detain", 18, "missing item", 25));
  assert(d.advancePedestrian("Leave", 18) && state() == Done);
  assert(city.shareKnowledge({"A", "guest", KnowledgeSource::Dispatch,
                              "offense:broken window", .9, 20, 100}));
  for (auto event : {"Disproved", "Refresh"}) {
    Tick start = event == std::string_view("Refresh") ? 23 : 21;
    assert(d.beginPedestrian("guest", start));
    if (start == 23) {
      assert(!d.advancePedestrian("Detain", start, "broken window", 30));
      assert(
          city.shareKnowledge({"A", "guest", KnowledgeSource::DirectObservation,
                               "offense:broken window", .9, start, 100}));
    }
    assert(d.advancePedestrian("Detain", start, "broken window", 30));
    assert(d.react(layer, Signal::ON_PASSIVE_RESISTANCE) &&
           !d.protectivePosture());
    assert(d.advancePedestrian(event,
                               event == std::string_view("Refresh") ? 30 : 22));
    assert(!d.pedestrianDetained() && state() == LE_PED_RELEASE);
    assert(d.advancePedestrian("Closed",
                               event == std::string_view("Refresh") ? 30 : 22));
  }
}
