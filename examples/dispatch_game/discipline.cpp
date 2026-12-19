#include "civic_sentinel/simulation.hpp"
#include <iostream>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence memory;
  Simulation city(memory);
  city.subscribe([](const SimulationEvent &e) {
    if (e.kind == SimulationEventKind::DisciplineDecided ||
        e.kind == SimulationEventKind::SuspensionExpired ||
        e.kind == SimulationEventKind::OfficerArrested ||
        e.kind == SimulationEventKind::InternalAffairsFinding)
      std::cout << e.at << " " << e.primaryId << " " << e.secondaryId << " "
                << e.detail << '\n';
  });
  Agency pd{"metro", "Metro", Service::Police, {{0, 0}, {20, 20}}};
  pd.policy.discipline = {5, 2, 3};
  pd.policy.simulateBribeReview=true;
  Officer subject{"unit", "metro", "Patrol supervisor"};
  subject.rank = PoliceRank::Sergeant;
  subject.personality.corrupt = true;
  Officer command{"chief", "metro", "Command"};
  command.rank = PoliceRank::Chief;
  Officer ia{"ia", "metro", "Internal Affairs"};
  ia.internalAffairs = true;
  if (!city.addAgency(pd) || !city.addOfficer(subject) ||
      !city.addOfficer(command) || !city.addOfficer(ia) ||
      !city.addOfficer({"partner", "metro", "Witness"}) ||
      !city.addOfficer({"patrol", "metro", "Arresting officer", {8, 9}}) ||
      !city.startBodyCamera("partner", "shift", 0))
    return 1;

  for (Tick t : {1, 21, 41}) {
    auto driver = "driver-" + std::to_string(t);
    if (!city.startTrafficStop({driver, "unit", "car", {}, false, t}) ||
        !city.offerBribe(driver, t + 1,
                         {{"partner", .8, CameraView::ExchangeVisible}})
             .value_or(false))
      return 2;
    for (Tick now = t + 2; now <= t + 5; ++now)
      city.tick(now);
    // The host supplies a command finding after the administrative hearing.
    if (!city.decideDiscipline(city.referrals().back().caseId, "chief", true,
                               t + 6))
      return 3;
    city.tick(t + 11);
  }
  if (!city.officers().at("unit").terminated || !city.custodyRecords().empty())
    return 4;

  // Separate input from the game's fictional court and a confirmed location.
  Incident order{"serve", IncidentKind::Crime, {8, 9}, 3, 55};
  order.warrantId = "court-19";
  order.reviewCaseId = city.referrals().back().caseId;
  if (!city.reportIncident(order) || city.dispatch(55).size() != 1 ||
      !city.updateTravel(
          {"serve", "patrol", TravelEvent::Arrived, {8, 9}, 60}) ||
      !city.arrestOfficer(order.reviewCaseId, order.warrantId, "patrol",
                          "serve", 61) ||
      !city.transitionCustody("unit", CustodyState::Transporting, 62) ||
      !city.transitionCustody("unit", CustodyState::Booked, 70) ||
      !city.resolveIncident("serve", 71))
    return 5;
  std::cout << "70 unit booked\n";
}
