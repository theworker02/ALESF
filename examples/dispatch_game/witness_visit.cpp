#include "civic_sentinel/simulation.hpp"
#include <iostream>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence db;
  Simulation city(db);
  city.subscribe([](const SimulationEvent &e) {
    if (e.kind == SimulationEventKind::OfficerDialogue ||
        e.kind == SimulationEventKind::WitnessDialogue ||
        e.kind == SimulationEventKind::WitnessVisitCompleted ||
        e.kind == SimulationEventKind::ResponseArrived)
      std::cout << e.at << " | " << e.primaryId << " | " << e.detail << "\n";
  });
  if (!city.addAgency(
          {"pd", "Central", Service::Police, {{0, 0}, {500, 500}}}) ||
      !city.addOfficer({"Patrol-7", "pd", "Officer Rivera", {1, 0}}) ||
      !city.openInvestigation({"case-42", "pd", "Hit and run"}))
    return 1;
  auto visit = [&](EntityId id, VisitPlace place, Position location, Tick due,
                   WitnessContact contact) {
    if (!city.scheduleWitnessVisit(id, "case-42", "Maya", place, location, due))
      return VisitOutcome::Cancelled;
    const auto units = city.dispatch(due);
    if (units.size() != 1)
      return VisitOutcome::Cancelled;
    const auto officer = units.front().officerId;
    if (!city.updateTravel(
            {id, officer, TravelEvent::Arrived, location, due + 5}))
      return VisitOutcome::Cancelled;
    return city.interviewWitness(id, officer, contact, due + 6)
        .value_or(VisitOutcome::Cancelled);
  };
  WitnessContact maya;
  maya.distress = .8;
  if (visit("crossing", VisitPlace::Scene, {8, 0}, 1, maya) !=
      VisitOutcome::Reschedule)
    return 2;
  // The example host supplies an agreed address and the witness's own
  // perceptions.
  maya.distress = .1;
  maya.account =
      "A dark truck turned left after the crash. I couldn't see the plate.";
  if (visit("home", VisitPlace::Home, {130, 85}, 80, maya) !=
      VisitOutcome::Statement)
    return 3;
  maya.account = "Thinking back, I saw a roof rack. It might have been an SUV.";
  maya.reliability = .45;
  if (visit("callback", VisitPlace::Station, {40, 30}, 160, maya) !=
      VisitOutcome::Revised)
    return 4;
  const auto &file = city.investigations().at("case-42");
  std::cout << file.witnesses.size()
            << " accounts retained from one witness.\n";
  return file.witnesses.size() == 2 && file.leadConfidence == .45 ? 0 : 5;
}
