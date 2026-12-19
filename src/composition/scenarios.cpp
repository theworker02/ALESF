#include "civic_sentinel/scenarios.hpp"

namespace civic_sentinel {
namespace {
Agency policeAgency() {
  return {"metro-police",
          "Metro Public Safety",
          Service::Police,
          {{-200, -200}, {200, 200}},
          {},
          48,
          24};
}
Officer patrolOfficer() {
  return {"officer-rivera",
          "metro-police",
          "Alex Rivera",
          {0, 0},
          {.6, .45, .7, .8, .65}};
}
} // namespace

ScenarioDefinition ScenarioLibrary::openWorldResponse() {
  ScenarioDefinition scenario{"open-world-response", "Open-world response",
                              "Open-world action and role-playing games"};
  scenario.agencies.push_back(policeAgency());
  scenario.officers.push_back(patrolOfficer());
  scenario.incidents.push_back({"collision-01",
                                IncidentKind::Collision,
                                {36, 12},
                                3,
                                0,
                                IncidentState::Reported,
                                true,
                                true,
                                true});
  scenario.vehicles.push_back({"unit-12", "metro-police", "officer-rivera"});
  return scenario;
}

ScenarioDefinition ScenarioLibrary::stealthInvestigation() {
  ScenarioDefinition scenario{
      "stealth-investigation", "Stealth investigation",
      "Stealth, social-deduction, and infiltration games"};
  scenario.agencies.push_back(policeAgency());
  scenario.officers.push_back(patrolOfficer());
  scenario.incidents.push_back({"theft-01", IncidentKind::Crime, {12, -4}, 2});
  scenario.investigations.push_back(
      {"case-01", "metro-police", "Property theft"});
  scenario.identities.push_back(
      {"operative", "", "metro-police", "Visitor", false, false});
  return scenario;
}

ScenarioDefinition ScenarioLibrary::publicSafetyShift() {
  ScenarioDefinition scenario{"public-safety-shift", "Public safety shift",
                              "Emergency-service and civic simulation games"};
  scenario.agencies.push_back(policeAgency());
  scenario.agencies.push_back({"metro-fire",
                               "Metro Fire & Rescue",
                               Service::Fire,
                               {{-200, -200}, {200, 200}},
                               {},
                               36,
                               12});
  scenario.agencies.push_back({"metro-ems",
                               "Metro Medical",
                               Service::Medical,
                               {{-200, -200}, {200, 200}},
                               {},
                               30,
                               14});
  scenario.officers.push_back(patrolOfficer());
  scenario.incidents.push_back({"medical-01",
                                IncidentKind::MedicalEmergency,
                                {-25, 18},
                                4,
                                0,
                                IncidentState::Reported,
                                true,
                                false,
                                true});
  return scenario;
}

ScenarioLoadResult ScenarioLibrary::load(Simulation &simulation,
                                         const ScenarioDefinition &scenario) {
  ScenarioLoadResult result;
  auto fail = [&](std::string message) {
    result.error = std::move(message);
    return result;
  };
  for (const auto &agency : scenario.agencies) {
    if (!simulation.addAgency(agency))
      return fail("Could not add agency: " + agency.id);
    ++result.agenciesLoaded;
  }
  for (const auto &officer : scenario.officers) {
    if (!simulation.addOfficer(officer))
      return fail("Could not add officer: " + officer.id);
    ++result.officersLoaded;
  }
  for (const auto &identity : scenario.identities)
    if (!simulation.addIdentity(identity))
      return fail("Could not add identity: " + identity.actorId);
  for (const auto &vehicle : scenario.vehicles)
    if (!simulation.addVehicle(vehicle))
      return fail("Could not add vehicle: " + vehicle.id);
  for (const auto &incident : scenario.incidents) {
    if (!simulation.reportIncident(incident))
      return fail("Could not report incident: " + incident.id);
    ++result.incidentsLoaded;
  }
  for (const auto &investigation : scenario.investigations) {
    if (!simulation.openInvestigation(investigation))
      return fail("Could not open investigation: " + investigation.id);
    ++result.investigationsLoaded;
  }
  result.success = true;
  return result;
}
} // namespace civic_sentinel
