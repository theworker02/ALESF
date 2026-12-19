#include "civic_sentinel/core/simulation.hpp"
#include <cassert>
#include <limits>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence memory;
  Simulation city(memory);
  assert(city.addAgency({"pd", "Police", Service::Police, {{0, 0}, {20, 20}}}));
  assert(city.addAgency({"ems", "EMS", Service::Medical, {{0, 0}, {20, 20}}}));
  Officer foot{"foot", "pd", "Foot", {1, 1}};
  foot.hasVehicle = false;
  assert(city.addOfficer(foot));
  assert(city.reportIncident({"market", IncidentKind::Disturbance, {1, 1}}));
  assert(city.dispatch(1).size() == 1);
  auto arrive = [&](EntityId call, EntityId unit, Tick t) {
    return city.updateTravel({call, unit, TravelEvent::Arrived, {1, 1}, t})
        .has_value();
  };
  assert(arrive("market", "foot", 2));
  ConductReport r{"foot",
                  "guest",
                  3,
                  Conduct::LoudSpeech,
                  KnowledgeSource::DirectObservation,
                  1,
                  true};
  auto review = [&]() { return city.reviewConduct("market", r); };
  assert(review() == Disposition::RequestQuiet);
  assert(!review());
  r.at = 4;
  r.conduct = Conduct::UnreasonableNoise;
  assert(review() == Disposition::Warn);
  auto saved = city.snapshot(4);
  assert(city.restore(saved));
  r.at = 5;
  assert(review() == Disposition::Cite);
  r.at = 6;
  r.source = KnowledgeSource::Witness;
  r.conduct = Conduct::Assault;
  assert(review() == Disposition::Investigate);
  r.at = 7;
  r.source = KnowledgeSource::DirectObservation;
  r.confidence = .3;
  assert(review() == Disposition::Investigate);
  r.at = 8;
  r.confidence = 1;
  r.elementsVerified = false;
  assert(review() == Disposition::Investigate);
  r.at = 9;
  r.elementsVerified = true;
  assert(review() == Disposition::CustodyEligible);
  assert(city.custodyRecords().empty());
  r.at = 10;
  r.conduct = Conduct::Peaceful;
  assert(review() == Disposition::NoAction);
  r.at = 11;
  r.confidence = std::numeric_limits<double>::quiet_NaN();
  assert(!review());

  assert(city.addOfficer({"backup", "pd", "B", {2, 2}}));
  assert(city.addOfficer({"medic", "ems", "M", {1, 1}}));
  assert(city.reportIncident({"other", IncidentKind::Crime, {4, 4}, 5, 10}));
  TravelUpdate down{"market", "foot", TravelEvent::OfficerDown, {1, 1}, 11,
                    0,        "aid"};
  auto sent = city.updateTravel(down);
  assert(sent && sent->size() == 2 && !city.updateTravel(down));
  assert(city.officers().at("foot").state == UnitState::OutOfService);
  assert(city.incidents().at("aid").parentIncidentId == "market");
  assert(city.incidents().at("other").assignedOfficerIds.empty());
  assert(!city.returnToService("foot", {}, 12));
  assert(arrive("aid", "backup", 12) && arrive("aid", "medic", 12));
  assert(!city.resolveIncident("aid", 12));
  assert(city.restore(city.snapshot(12)));
  assert(city.addOfficer({"free", "pd", "F", {3, 3}}));
  auto work = city.dispatch(13);
  assert(work.size() == 1 && work.front().incidentId == "other");
  Officer lead{"lead", "pd", "Lead", {4, 4}};
  lead.supervisor = true;
  assert(city.addOfficer(lead));
  assert(city.reportIncident(
      {"later", IncidentKind::TrafficViolation, {5, 5}, 1, 14}));
  assert(city.dispatch(14).at(0).incidentId == "aid");
  assert(city.officers().at("free").response->incidentId == "other");
  assert(!city.resolveIncident("aid", 14));
  assert(arrive("aid", "lead", 15));
  assert(city.resolveIncident("aid", 16));
  assert(city.dispatch(16).size() == 2);
  assert(city.returnToService("foot", {3, 3}, 17));
  assert(city.incidents().at("market").reviews.size() == 8);
  assert(city.incidents().at("later").assignedOfficerIds.size() == 1);

  // Only a supervisor is free. Command cannot fill two jobs, and a
  // subsequent medical request remains pending until an ambulance is free.
  Simulation district(memory);
  Agency policy{"local", "District", Service::Police, {{0, 0}, {20, 20}}};
  policy.policy.allowNoiseCustody = true;
  policy.policy.allowViolenceCustody = false;
  assert(district.addAgency(policy));
  assert(district.addOfficer({"unit", "local", "Patrol", {1, 1}}));
  assert(district.reportIncident({"plaza", IncidentKind::Disturbance, {1, 1}}));
  assert(district.dispatch(1).size() == 1);
  assert(district.updateTravel(
      {"plaza", "unit", TravelEvent::Arrived, {1, 1}, 2}));
  ConductReport noise{"unit",
                      "visitor",
                      3,
                      Conduct::UnreasonableNoise,
                      KnowledgeSource::DirectObservation,
                      1,
                      true};
  assert(!district.beginReviewedCustody("plaza", noise));
  assert(!district.beginReviewedCustody("plaza", noise));
  noise.at = 4;
  assert(district.beginReviewedCustody("plaza", noise));
  assert(district.custodyRecords().at("visitor").state ==
         CustodyState::Contact);
  assert(district.transitionCustody("visitor", CustodyState::Released, 5));
  noise = {"unit",
           "second",
           6,
           Conduct::PublicFight,
           KnowledgeSource::DirectObservation,
           1,
           true};
  assert(!district.beginReviewedCustody("plaza", noise));
  lead.agencyId = "local";
  assert(district.addOfficer(lead));
  assert(district
             .updateTravel({"plaza",
                            "unit",
                            TravelEvent::OfficerDown,
                            {1, 1},
                            7,
                            0,
                            "rescue"})
             ->size() == 1);
  assert(district.updateTravel(
      {"rescue", "lead", TravelEvent::Arrived, {1, 1}, 8}));
  assert(district.addAgency(
      {"hospital", "EMS", Service::Medical, {{0, 0}, {20, 20}}}));
  assert(district.addOfficer({"ambulance", "hospital", "EMS", {1, 1}}));
  assert(district.dispatch(9).size() == 1);
  assert(district.updateTravel(
      {"rescue", "ambulance", TravelEvent::Arrived, {1, 1}, 10}));
  assert(!district.resolveIncident("rescue", 10));
  assert(district.addOfficer({"patrol", "local", "P", {1, 1}}));
  assert(district.dispatch(11).at(0).incidentId == "rescue");
  assert(district.updateTravel(
      {"rescue", "patrol", TravelEvent::Arrived, {1, 1}, 12}));
  assert(district.resolveIncident("rescue", 12));
}
