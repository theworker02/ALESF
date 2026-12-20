#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
namespace {
void setup(Simulation &s, DisciplinePolicy p = {20, 2, 3}) {
  Agency agency{"pd", "Metro", Service::Police, {{0, 0}, {40, 40}}};
  agency.policy.discipline = p;
  assert(s.addAgency(agency));
  Officer unit{"unit", "pd", "Patrol", {10, 10}};
  unit.rank = PoliceRank::Sergeant;
  assert(s.addOfficer(unit));
  Officer chief{"chief", "pd", "Chief"};
  chief.rank = PoliceRank::Chief;
  assert(s.addOfficer(chief));
  Officer judge{"judge", "pd", "Judge"};
  judge.rank = PoliceRank::Captain;
  assert(s.addOfficer(judge));
  Officer investigator{"ia", "pd", "Investigator"};
  investigator.internalAffairs = true;
  assert(s.addOfficer(investigator));
  assert(s.addOfficer({"peer", "pd", "Peer", {9, 9}}));
}
} // namespace
int main() {
  InMemoryPersistence db;
  Simulation s(db);
  setup(s);
  assert(s.startBodyCamera("unit", "bwc", 1));
  assert(s.stopBodyCamera("unit", 5));
  assert(s.fileComplaint("victim", "unit", Misconduct::ExcessiveForce,
                         "Excessive restraint", 3, 6));
  s.tick(7);
  s.tick(8);
  auto id = s.referrals().back().caseId;
  assert(s.requestPreservation(id,"bwc",8));
  assert(!s.requestPreservation(id,"bwc",8));
  assert(s.requestPreservation(id,"absent",8));
  assert(s.unavailableFootage(id,"absent","recorder offline",8));
  assert(!s.attachFootage(id,VideoSource::Security,"absent","shop",1,9));
  assert(!s.attachFootage(id, VideoSource::Body, "late", "unit", 2, 9));
  assert(s.attachFootage(id, VideoSource::Body, "bwc", "unit", 2, 9));
  assert(s.referrals().back().holds.front().retained);
  assert(!s.referrals().back().holds.back().retained);
  assert(s.restore(s.snapshot(9)));
  assert(s.attachFootage(id, VideoSource::Security, "security", "shop", 1, 9));
  s.tick(50);
  assert(s.referrals().back().stage == ReviewStage::Reviewing);
  assert(!s.finishInquiry(id, "ia", true, "Without review", 51));
  assert(!s.openFootage(id, "unit", "bwc", 51));
  assert(!s.openFootage(id, "chief", "bwc", 51));
  assert(s.openFootage(id, "ia", "bwc", 51));
  assert(!s.readFootageFrame(id, "ia", "bwc", 51));
  assert(!s.recordVideoFinding(id, "ia", "bwc", VideoFinding::Supports,
                               "skipped", 52));
  s.setFrameReader([](const auto &, const auto &,
                      std::size_t i) -> std::optional<VideoFrame> {
    return VideoFrame{1, 1, {static_cast<unsigned char>(i), 0, 0, 255}};
  });
  assert(!s.readFootageFrame(id, "peer", "bwc", 52));
  assert(s.readFootageFrame(id, "ia", "bwc", 52)->rgba[0] == 0);
  assert(!s.confirmFramePresented(id, "peer", "bwc", 0, 52));
  assert(!s.confirmFramePresented(id, "ia", "bwc", 1, 52));
  assert(s.confirmFramePresented(id, "ia", "bwc", 0, 52));
  assert(!s.readFootageFrame(id, "ia", "bwc", 52));
  assert(s.restore(s.snapshot(52)));
  assert(s.readFootageFrame(id, "ia", "bwc", 53)->rgba[0] == 1);
  assert(!s.recordVideoFinding(id, "ia", "bwc", VideoFinding::Supports,
                               "unshown", 54));
  assert(s.confirmFramePresented(id, "ia", "bwc", 1, 53));
  assert(s.recordVideoFinding(id, "ia", "bwc", VideoFinding::Supports,
                              "Force visible", 54));
  assert(!s.finishInquiry(id, "ia", true, "unseen clip", 55));
  assert(s.openFootage(id, "ia", "security", 55));
  assert(s.readFootageFrame(id, "ia", "security", 55));
  assert(s.confirmFramePresented(id, "ia", "security", 0, 55));
  assert(s.recordVideoFinding(id, "ia", "security", VideoFinding::Unclear,
                              "obstructed", 56));
  assert(s.finishInquiry(id, "ia", true, "Reviewed both angles", 57));
  assert(s.decideDiscipline(id, "chief", true, 58) ==
         DisciplineAction::Suspension);
  assert(!s.fileAppeal("peer", id, "invalid", 59));
  assert(s.fileAppeal("unit", id, "additional context", 59));
  assert(!s.resolveAppeal("unit", id, "chief", AppealStatus::Overturned,
                          "conflict", 60));
  assert(s.restore(s.snapshot(60)));
  assert(s.resolveAppeal("unit", id, "judge", AppealStatus::Overturned,
                         "Appeal granted", 61));
  assert(s.officers().at("unit").state == UnitState::Available);
  assert(s.restore(s.snapshot(61)));
  assert(s.reportIncident({"dispatch", IncidentKind::Crime, {10, 10}, 3, 62}));
  assert(s.dispatch(62).front().officerId == "unit");
  assert(s.submitArrivalReport("unit", false, 63));
  assert(s.submitArrivalReport("unit", true, 64));
  assert(s.referrals().back().reason == Misconduct::FalseReport);
  assert(s.neglectCall("unit", 65));
  assert(s.incidents().at("dispatch").assignedOfficerIds.front() == "peer");
  assert(s.referrals().back().reason == Misconduct::DutyNeglect);
  s.tick(66);
  s.tick(67);
  auto second = s.referrals()[1].caseId;
  assert(s.finishInquiry(second, "ia", true, "Dispatch mismatch", 68));
  assert(s.decideDiscipline(second, "chief", true, 69) ==
         DisciplineAction::Suspension);
  assert(s.officers().at("unit").discipline.back().priorSustained == 0);
  assert(s.restore(s.snapshot(69)));

  assert(s.fileAppeal("unit", second, "contested", 70));
  assert(s.resolveAppeal("unit", second, "judge", AppealStatus::Upheld,
                         "confirmed", 71));
  assert(s.officers().at("unit").restricted());
  assert(s.restore(s.snapshot(72)));
  Simulation force(db);
  setup(force);
  assert(force.reportIncident({"call", IncidentKind::Crime, {10, 10}}));
  assert(force.beginApprehension({"contact", "unit", "subject", "call",
                                  ApprehensionState::Locating, 3}));
  assert(force.updateApprehension("contact", ComplianceSignal::Surrendering,
                                  false, 1));
  assert(!force.reportExcessiveForce("contact", "unit", "conflict", 2));
  assert(force.reportExcessiveForce("contact", "peer",
                                    "Reported excessive restraint", 2));
  assert(force.endApprehension("contact", 3));
  force.tick(4);
  force.tick(5);
  auto keyForce = force.referrals().front().caseId;
  assert(!force.finishInquiry(keyForce, "ia", true, "uncorroborated", 6));
  assert(
      force.finishInquiry(keyForce, "ia", false, "insufficient evidence", 6));
  assert(force.restore(force.snapshot(6)));
  for (auto policy : {DisciplinePolicy{5, 1, 2}, DisciplinePolicy{5, 1, 1}}) {
    Simulation x(db);
    setup(x, policy);
    assert(x.startBodyCamera("unit", "clip", 1));
    assert(x.startTrafficStop({"a", "unit", "car",{},false,1}));
    assert(x.stopBodyCamera("unit", 2, true));
    assert(x.referrals().empty());
    assert(x.startBodyCamera("unit", "clip2", 3));
    assert(x.stopBodyCamera("unit", 4));
    assert(x.endTrafficStop("a", 5));
    x.tick(6);
    x.tick(7);
    auto key = x.referrals().front().caseId;
    assert(x.finishInquiry(key, "ia", true, "Reviewed deactivation log", 8));
    assert(x.decideDiscipline(key, "chief", true, 9));
    assert(!x.officers().at("unit").canSupervise());
    assert(x.fileAppeal("unit", key, "approved exception", 10));
    assert(x.resolveAppeal("unit", key, "judge", AppealStatus::Overturned,
                           "confirmed", 11));
    assert(x.restore(x.snapshot(11)));
    assert(x.officers().at("unit").canSupervise());
  }
}
