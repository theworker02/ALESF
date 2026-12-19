#include "civic_sentinel/simulation.hpp"
#include <cassert>
#include <limits>
using namespace civic_sentinel;
namespace {
void setup(Simulation &city, DisciplinePolicy policy = {5, 2, 3}) {
  Agency pd{"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}};
  pd.policy.discipline = policy;
  pd.policy.simulateBribeReview=true;
  assert(city.addAgency(pd));
  Officer subject{"subject", "pd", "Subject"};
  subject.personality.corrupt = true;
  subject.rank = PoliceRank::Sergeant;
  subject.supervisor = true;
  Officer chief{"chief", "pd", "Chief"};
  chief.rank = PoliceRank::Chief;
  Officer ia{"ia", "pd", "Investigator"};
  ia.internalAffairs = true;
  assert(city.addOfficer(subject));
  assert(city.addOfficer(chief));
  assert(city.addOfficer(ia));
  assert(city.addOfficer({"witness", "pd", "Witness"}));
  assert(city.addOfficer({"patrol", "pd", "Patrol", {10, 10}}));
  assert(city.addVehicle({"unit", "pd", "subject"}));
  assert(city.startBodyCamera("witness", "shift", 0));
}
EntityId review(Simulation &s, Tick t,
                CameraView view = CameraView::ExchangeVisible) {
  assert(s.startTrafficStop({"driver", "subject", "car", {}, false, t}));
  assert(s.offerBribe("driver", t + 1, {{"witness", .9, view}}).value());
  for (Tick i = t + 2; i <= t + 5; ++i)
    s.tick(i);
  return s.referrals().back().caseId;
}
void scene(Simulation &s, Tick now, const EntityId &caseId,
           const EntityId &warrant) {
  Incident call{"crime", IncidentKind::Crime, {10, 10}, 3, now};
  call.reviewCaseId = caseId;
  assert(!s.reportIncident(call));
  call.warrantId = warrant;
  assert(s.reportIncident(call));
  call.id = "duplicate";
  assert(!s.reportIncident(call));
  assert(s.dispatch(now).at(0).officerId == "patrol");
}
} // namespace
int main() {
  {
    InMemoryPersistence store;
    Simulation city(store);
    setup(city);
    assert(!city.layOffOfficer("subject","patrol",LayoffReason::FundingCut,1));
    assert(city.startTrafficStop({"person","subject","van",{},false,1}));
    assert(!city.layOffOfficer("subject","chief",LayoffReason::ReducedWork,2));
    assert(city.endTrafficStop("person",3));
    assert(city.layOffOfficer("subject","chief",LayoffReason::FundingCut,4));
    assert(!city.recallOfficer("subject","chief",3));
    assert(!city.setEmergencyLights("subject","unit",true,5));
    assert(city.restore(city.snapshot(5)));
    city.tick(100);
    const auto &u=city.officers().at("subject");
    assert(u.laidOff() && u.state==UnitState::OffDuty && !u.canSupervise());
    assert(!u.terminated && u.discipline.empty());
    city.setRouteCost([](const Officer &officer, const Incident &, Tick) -> std::optional<double> {
      if (officer.id=="subject") return 1.;
      return std::nullopt;
    });
    assert(city.reportIncident({"layoff-test", IncidentKind::Crime, {}, 2, 100}));
    assert(city.dispatch(100).empty());
    auto bad=city.snapshot(100);
    for(auto &officer:bad.officers)
      if(officer.id=="subject") officer.layoffs.back().commander="missing";
    assert(!city.restore(bad));
    assert(city.recallOfficer("subject","chief",101));
    assert(!city.recallOfficer("subject","chief",102));
    assert(city.restore(city.snapshot(102)));
    assert(city.officers().at("subject").state==UnitState::Available);
    assert(city.officers().at("subject").canSupervise());
    assert(city.dispatch(103).front().officerId=="subject");
  }
  InMemoryPersistence db;
  Simulation s(db);
  setup(s);
  auto weak = review(s, 0, CameraView::Obstructed);
  assert(!s.decideDiscipline(weak, "chief", true, 6));
  assert(s.decideDiscipline(weak, "chief", false, 6) ==
         DisciplineAction::NotSustained);
  auto first = review(s, 7);
  assert(!s.decideDiscipline(first, "subject", true, 13));
  assert(!s.decideDiscipline(first, "ia", true, 13));
  assert(!s.decideDiscipline(first, "chief", true, 11));
  assert(!s.decideDiscipline(first, "chief", true,
                             std::numeric_limits<Tick>::max()));
  assert(s.startBodyCamera("subject", "officer-camera", 13));
  assert(s.decideDiscipline(first, "chief", true, 13) ==
         DisciplineAction::Suspension);
  assert(s.officers().at("subject").discipline.back().priorSustained == 0);
  assert(!s.setEmergencyLights("subject", "unit", true, 14));
  assert(!s.startTrafficStop({"new", "subject", "car", {}, false, 14}));
  assert(s.restore(s.snapshot(14)));
  s.tick(17);
  assert(s.officers().at("subject").state == UnitState::OffDuty);
  s.tick(18);
  assert(s.officers().at("subject").state == UnitState::Available);
  assert(!s.decideDiscipline(first, "chief", true, 18));
  auto second = review(s, 19);
  assert(s.decideDiscipline(second, "chief", true, 25) ==
         DisciplineAction::Demotion);
  assert(s.officers().at("subject").rank == PoliceRank::SeniorCorporal);
  assert(!s.officers().at("subject").canSupervise());
  auto third = review(s, 26);
  assert(s.decideDiscipline(third, "chief", true, 32) ==
         DisciplineAction::Termination);
  assert(s.custodyRecords().empty());
  auto bad = s.snapshot(32);
  for (auto &u : bad.officers)
    if (u.id == "subject")
      u.terminated = false;
  assert(!s.restore(bad));
  assert(s.restore(s.snapshot(32)));
  s.tick(500);
  assert(s.officers().at("subject").terminated);
  assert(!s.pressOfficerPanic("distress", "subject", {}, 501));
  scene(s, 502, third, "order");
  assert(!s.arrestOfficer(third, "order", "patrol", "crime", 502));
  assert(
      s.updateTravel({"crime", "patrol", TravelEvent::Arrived, {10, 10}, 503}));
  assert(!s.arrestOfficer(third, "", "patrol", "crime", 503));
  assert(!s.arrestOfficer(third, "wrong", "patrol", "crime", 503));
  assert(!s.arrestOfficer(weak, "order", "patrol", "crime", 503));
  assert(!s.beginCustody({"subject", "patrol", "crime"}));
  assert(s.arrestOfficer(third, "order", "patrol", "crime", 503));
  assert(!s.arrestOfficer(third, "order", "patrol", "crime", 503));
  assert(!s.resolveIncident("crime", 504));
  assert(s.transitionCustody("subject", CustodyState::Transporting, 505));
  assert(s.transitionCustody("subject", CustodyState::Booked, 506));
  assert(s.resolveIncident("crime", 507));
  assert(s.restore(s.snapshot(507)));
  assert(s.officers().at("subject").terminated &&
         s.officers().at("subject").inCustody);
  Simulation overlap(db);
  setup(overlap);
  auto linked = review(overlap, 0);
  assert(overlap.decideDiscipline(linked, "chief", true, 6) ==
         DisciplineAction::Suspension);
  scene(overlap, 7, linked, "W2");
  assert(overlap.updateTravel(
      {"crime", "patrol", TravelEvent::Arrived, {10, 10}, 8}));
  assert(overlap.arrestOfficer(linked, "W2", "patrol", "crime", 9));
  overlap.tick(11);
  assert(overlap.officers().at("subject").state == UnitState::OffDuty);
  assert(overlap.transitionCustody("subject", CustodyState::Released, 12));
  assert(overlap.officers().at("subject").state == UnitState::Available);
  assert(overlap.restore(overlap.snapshot(12)));
  Simulation strict(db);
  setup(strict, {5, 1, 1});
  auto serious = review(strict, 0);
  assert(strict.decideDiscipline(serious, "chief", true, 6) ==
         DisciplineAction::Termination);
}
