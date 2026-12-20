#include "civic_sentinel/runtime.hpp"
#include <cassert>
using namespace civic_sentinel;
struct Adapter final : IExecutionAdapter {
  unsigned cancellations{};
  bool begin(const ExecutionRequest &) override { return true; }
  void cancel(const ExecutionRequest &) override { ++cancellations; }
};
int main() {
  InMemoryPersistence db;
  Simulation s(db);
  Adapter adapter;
  ActionRuntime run(adapter);
  assert(s.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  assert(s.addOfficer({"a", "pd", "Patrol", {1, 1}}));
  assert(s.recordEncounter({"a", "person", 1, "earlier"}));
  auto past = s.snapshot(1);
  assert(s.recordEncounter({"a", "person", 2, "later"}));
  assert(s.restore(past));
  assert(s.memoriesFor("a", "person").size() == 1);
  assert(s.recordEncounter({"a", "person", 3, "branch"}));
  assert(s.restore(s.snapshot(3)));
  assert(s.memoriesFor("a", "person").back().summary == "branch");
  assert(s.memoriesFor("a", "person").size() == 2);
  s.retainEvents(3);
  auto cursor = s.snapshot(3).cursor;
  assert(
      s.reportIncident({"notes", IncidentKind::Disturbance, {40, 40}, 1, 4}));
  assert(s.writeDraft("a", "notes", "private draft", 4));
  assert(run.submitPaperwork(
      s, "a", {"paper", {{ActionKind::Animation, "a", "hands", "write"}}}));
  assert(run.update(4));
  assert(s.reportIncident({"urgent", IncidentKind::Crime, {1, 1}, 5, 5}));
  auto visible = [](const SimulationEvent &e) {
    return e.primaryId == "urgent";
  };
  auto page = s.replayAfter(cursor, visible);
  assert(!page.gap && page.events.size() == 1 &&
         page.events[0].sequence == page.cursor);
  assert(s.replayAfter(page.cursor, visible).events.empty());
  assert(s.replayAfter(cursor, {}).events.empty());
  assert(s.dispatch(5).at(0).incidentId == "urgent");
  run.update(5);
  assert(adapter.cancellations == 1);
  assert(s.recallCall("notes", 0, 5));
  assert(s.replayAfter(cursor, visible).gap);
  auto generation = [&]() { return s.officers().at("a").movementGeneration; };
  assert(run.submitTravel(
      s, "a", {"run", {{ActionKind::Locomotion, "a", "hands", "run"}}}));
  assert(run.update(6));
  auto original = generation();
  assert(s.movementFailed("urgent", "a", original, MovementFailure::Blocked, 6,
                          1));
  TravelUpdate stale{"urgent", "a", TravelEvent::Arrived, {1, 1}, 6};
  stale.generation = original;
  assert(!s.updateTravel(stale));
  assert(!s.movementFailed("urgent", "a", original, MovementFailure::Blocked, 6,
                           1));
  run.update(6);
  assert(adapter.cancellations == 2);
  assert(s.movementFailed("urgent", "a", generation(), MovementFailure::Blocked,
                          7, 1));
  assert(!s.updateTravel({"urgent", "a", TravelEvent::Arrived, {1, 1}, 7}));
  assert(s.dispatch(7).empty());
  assert(s.restore(s.snapshot(7)));
  assert(!s.restoreMobility("a", "urgent", 6));
  assert(s.restoreMobility("a", "urgent", 8));
  assert(s.resumeDraft("a", 8));
  assert(s.officers().at("a").draft->state == DraftState::Archived);
  assert(s.officers().at("a").draft->body == "private draft");
  assert(s.writeDraft("a", "urgent", "new notes", 8));
  assert(s.officers().at("a").archivedDrafts.at(0).body == "private draft");
  assert(s.dispatch(9).size() == 1);
  assert(run.submitTravel(
      s, "a", {"retry", {{ActionKind::Locomotion, "a", "hands", "run"}}}));
  assert(run.update(9));
  assert(s.movementFailed("urgent", "a", generation(), MovementFailure::Injured,
                          10));
  run.update(10);
  assert(adapter.cancellations == 3);
  assert(s.memoriesFor("a", "person").size() == 2);
  assert(s.addOfficer({"b", "pd", "Backup", {1, 1}}));
  assert(s.dispatch(11).at(0).officerId == "b");
  assert(s.restore(s.snapshot(11)));
  assert(s.setConditions("b", {.7, .6, 1.5}, 21, 11));
  assert(s.officers().at("b").response->eta == 26);
  assert(s.setConditions("b", {}, 21, 11));
  assert(s.officers().at("b").response->eta == 21);
  assert(!s.setConditions("b", {2, 1, 1}, 21, 11));
  assert(s.openInvestigation({"z", "pd", "file"}));
  assert(s.openInvestigation({"a", "pd", "file"}));
  for (auto id : {"z", "a"})
    assert(s.scheduleCallback(id, {"one", "text", 13, 15}, 11));
  auto start = s.snapshot(11);
  std::vector<EntityId> order;
  s.subscribe([&](const auto &e) {
    if (e.kind == SimulationEventKind::CallbackReady)
      order.push_back(e.primaryId);
  });
  assert(s.advanceThrough(11, 20, 2) == 13);
  assert((order == std::vector<EntityId>{"a", "z"}));
  assert(s.advanceThrough(13, 20, 10) == 20);
  assert(s.investigations().at("a").callbacks.front().state ==
         CallbackState::Expired);
  assert(s.restore(start));
  order.clear();
  for (Tick t = 12; t <= 20; ++t)
    s.tick(t);
  assert((order == std::vector<EntityId>{"a", "z"}));
  assert(s.investigations().at("a").callbacks.front().state ==
         CallbackState::Expired);
}
