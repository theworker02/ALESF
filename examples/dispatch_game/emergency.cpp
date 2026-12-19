#include "civic_sentinel/core/simulation.hpp"
#include <iostream>

using namespace civic_sentinel;

int main() {
  InMemoryPersistence memory;
  Simulation city(memory);
  city.subscribe([](const SimulationEvent &e) {
    std::cout << e.at << " " << e.primaryId << " " << e.secondaryId << " "
              << e.detail << '\n';
  });
  if (!city.addAgency({"pd", "Police", Service::Police, {{0, 0}, {30, 30}}}) ||
      !city.addAgency(
          {"ems", "Medical", Service::Medical, {{0, 0}, {30, 30}}}) ||
      !city.addOfficer({"A", "pd", "Patrol", {1, 1}}) ||
      !city.reportIncident({"plaza", IncidentKind::Disturbance, {1, 1}}) ||
      city.dispatch(0).size() != 1 ||
      !city.updateTravel({"plaza", "A", TravelEvent::Arrived, {1, 1}, 1}))
    return 1;

  ConductReport observation{
      "A", "guest", 2, Conduct::LoudSpeech, KnowledgeSource::DirectObservation,
      1};
  if (city.reviewConduct("plaza", observation) != Disposition::RequestQuiet)
    return 2;

  Officer lead{"S", "pd", "Supervisor", {10, 10}};
  lead.supervisor = true;
  if (!city.addOfficer(lead) ||
      !city.addOfficer({"B", "pd", "Backup", {2, 2}}) ||
      !city.addOfficer({"M", "ems", "Medic", {5, 5}}))
    return 3;

  // Independent confirmed medical event. No assumption about the guest.
  auto aid = city.updateTravel(
      {"plaza", "A", TravelEvent::OfficerDown, {1, 1}, 3, 0, "aid"});
  if (!aid || aid->size() != 3 ||
      !city.reportIncident(
          {"collision", IncidentKind::Collision, {12, 12}, 4, 4}) ||
      !city.dispatch(4).empty())
    return 4;
  if (!city.addOfficer({"C", "pd", "Next shift", {11, 11}}))
    return 5;
  auto next = city.dispatch(5);
  if (next.size() != 1 || next.front().incidentId != "collision")
    return 6;
  for (const auto &task : *aid)
    if (!city.updateTravel(
            {"aid", task.officerId, TravelEvent::Arrived, {1, 1}, 10}))
      return 7;
  if (!city.resolveIncident("aid", 11))
    return 8;
  auto replacement = city.dispatch(11);
  return replacement.size() == 1 && replacement.front().incidentId == "plaza" &&
                 city.officers().at("A").state == UnitState::OutOfService
             ? 0
             : 9;
}
