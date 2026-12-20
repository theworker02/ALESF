#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence db;
  Simulation s(db);
  for (auto [name, role] : {std::pair{"pd", Service::Police},
                            {"ems", Service::Medical},
                            {"tow", Service::Towing}}) {
    assert(s.addAgency({name, name, role, {{0, 0}, {100, 100}}}));
    assert(s.addOfficer({name, name, name, {1, 1}}));
  }
  auto start = [&](const EntityId &id, IncidentKind kind, Tick now) {
    assert(s.reportIncident({id, kind, {2, 2}, 2, now}));
    assert(s.dispatch(now).at(0).officerId == "pd");
    assert(s.updateTravel({id, "pd", TravelEvent::Arrived, {2, 2}, now}));
  };
  start("collision", IncidentKind::Collision, 1);
  assert(!s.assessRoadParty("collision", "ems", {"van"}, 2));
  assert(s.assessRoadParty("collision", "pd",
                           {"van", "", false, TowChoice::Requested}, 2));
  assert(s.assessRoadParty("collision", "pd",
                           {"car", "driver", true, TowChoice::NotNeeded}, 2));
  assert(s.dispatch(3).size() == 2);
  assert(s.restore(s.snapshot(3)));
  assert(s.incidents().at("collision").road->parties[0].driver.empty());
  assert(!s.resolveIncident("collision", 3));
  for (auto id : {"ems", "tow"})
    assert(s.updateTravel({"collision", id, TravelEvent::Arrived, {2, 2}, 4}));
  assert(s.resolveIncident("collision", 5));

  start("flat", IncidentKind::Breakdown, 6);
  assert(s.assessRoadParty("flat", "pd", {"sedan", "guest"}, 6));
  assert(!s.resolveIncident("flat", 6));
  assert(s.directTraffic("flat", "pd", "lane1", "east", false, false, 7));
  assert(s.assessRoadParty("flat", "pd",
                           {"sedan", "guest", false, TowChoice::Declined}, 7));
  assert(s.dispatch(7).empty());
  assert(!s.resolveIncident("flat", 7));
  assert(s.directTraffic("flat", "pd", "lane1", "west", true, false, 8));
  assert(s.incidents().at("flat").road->authorizedFlow.empty());
  assert(!s.directTraffic("flat", "pd", "lane1", "", true, true, 8));
  assert(s.restore(s.snapshot(8)));
  assert(s.directTraffic("flat", "pd", "lane1", "", false, true, 9));
  assert(s.resolveIncident("flat", 10));

  using enum AssessmentOutcome;
  start("driving", IncidentKind::TrafficViolation, 11);
  DrivingInquiry inquiry{"driver"};
  auto review = [&](Tick now) {
    return s.assessDriving("driving", "pd", inquiry, now);
  };
  inquiry.communicationBarrier = true;
  assert(review(12) == Adapt);
  inquiry.communicationBarrier = false;
  assert(review(13) == Explain);
  inquiry.choice = AssessmentChoice::Accepted;
  assert(review(14) == Deferred);
  inquiry.drivingObserved = true;
  inquiry.mobilityBarrier = true;
  assert(review(15) == Adapt);
  inquiry.mobilityBarrier = false;
  inquiry.choice = AssessmentChoice::Unable;
  assert(review(16) == Deferred);
  inquiry.choice = AssessmentChoice::Accepted;
  assert(review(17) == PolicyReview);
  inquiry.choice = AssessmentChoice::Declined;
  assert(review(18) == Declined);
  assert(!review(19));
  inquiry.symptoms = true;
  assert(review(20) == Medical);
  assert(s.custodyRecords().empty() && s.trafficCases().empty());
  assert(s.dispatch(20).at(0).officerId == "ems");
  assert(s.restore(s.snapshot(20)));
  assert(s.updateTravel({"driving", "ems", TravelEvent::Arrived, {2, 2}, 21}));
  assert(!s.resolveIncident("driving", 21));
  assert(s.acceptCare("driving", "ems", 22));
  assert(s.resolveIncident("driving", 23));

  Agency highway{"hp", "Highway", Service::Police, {{0, 0}, {100, 100}}};
  highway.policy.pursuitApprovalWindow = 5;
  assert(s.addAgency(highway));
  assert(s.addOfficer({"lead", "hp", "Lead"}));
  Officer supervisor{"supervisor", "hp", "Supervisor"};
  supervisor.rank = PoliceRank::Sergeant;
  assert(s.addOfficer(supervisor));
  assert(s.reportIncident(
      {"flight", IncidentKind::TrafficViolation, {1, 1}, 3, 24}));
  PursuitContext ctx{"flight", "lead"};
  assert(!s.beginPursuit(ctx, 24));
  assert(s.proposePursuit(ctx, 24));
  assert(!s.reviewPursuit("lead", "lead", 24, PursuitReview::Approved, 25));
  assert(
      s.reviewPursuit("lead", "supervisor", 24, PursuitReview::Deferred, 25));
  assert(!s.beginPursuit(ctx, 25));
  assert(s.reviseCall("flight", 1, 4, true, 26));
  assert(
      !s.reviewPursuit("lead", "supervisor", 24, PursuitReview::Approved, 26));
  assert(s.proposePursuit(ctx, 27));
  assert(s.reviewPursuit("lead", "supervisor", 27, PursuitReview::Denied, 27));
  assert(!s.beginPursuit(ctx, 28));
  assert(s.proposePursuit(ctx, 29));
  assert(
      s.reviewPursuit("lead", "supervisor", 29, PursuitReview::Approved, 30));
  assert(s.restore(s.snapshot(30)));
  assert(!s.beginPursuit(ctx, 34));
  assert(s.proposePursuit(ctx, 35));
  assert(
      s.reviewPursuit("lead", "supervisor", 35, PursuitReview::Approved, 36));
  auto changed = ctx;
  changed.activeThreatToOthers = true;
  assert(!s.beginPursuit(changed, 36));
  assert(s.beginPursuit(ctx, 36));
  assert(s.endPursuit("lead", 37));
  assert(!s.beginPursuit(ctx, 37));
}
