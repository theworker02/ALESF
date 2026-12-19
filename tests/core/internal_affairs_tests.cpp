#include "civic_sentinel/simulation.hpp"
#include <cassert>
#include <limits>
using namespace civic_sentinel;
namespace {
Officer officer(EntityId id, bool supervisor = false, bool ia = false) {
  Officer u{id, "pd", id};
  u.personality.corrupt = id == "subject";
  u.rank = supervisor ? PoliceRank::Sergeant : PoliceRank::PoliceOfficer;
  u.internalAffairs = ia;
  return u;
}
void setup(Simulation &city) {
  Agency pd{"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}};
  pd.policy.simulateBribeReview=true;
  pd.policy.autoRecord=false; // This suite supplies explicit recording handles.
  assert(city.addAgency(pd));
  assert(city.addOfficer(officer("subject", true, true)));
  assert(city.addOfficer(officer("witness", true, true)));
  assert(city.startTrafficStop({"driver", "subject", "car"}));
}
} // namespace
int main() {
  InMemoryPersistence db;
  Simulation city(db);
  setup(city);
  assert(city.startBodyCamera("witness", "clip-A", 1));
  assert(!city.startBodyCamera("witness", "clip-B", 1));
  assert(!city.startBodyCamera("subject", "clip-A", 1));
  assert(city.startBodyCamera("subject", "clip-B", 1));
  assert(!city.offerBribe("driver", 2, {{"subject", 1}}).has_value());
  assert(
      !city.offerBribe("driver", 2,
                       {{"witness", std::numeric_limits<double>::quiet_NaN()}})
           .has_value());
  assert(!city.offerBribe("driver", 2, {{"witness", 1}, {"witness", 1}})
              .has_value());
  assert(city.referrals().empty() && !city.trafficStops().at("driver").ended);
  assert(city.offerBribe("driver", 2,
                         {{"witness", .9, CameraView::ExchangeVisible},
                          {"subject", 0, CameraView::Obstructed}})
             .value());
  assert(!city.stopBodyCamera("subject", 1));
  assert(city.stopBodyCamera("subject", 3));
  assert(city.stopBodyCamera("witness", 3));
  assert(!city.startBodyCamera("subject", "clip-A", 4));
  assert(city.memoriesFor("witness", "subject").size() == 1);
  city.tick(4);
  assert(city.investigations().empty());
  assert(city.referrals().front().stage == ReviewStage::AwaitingSupervisor);
  assert(city.addOfficer(officer("boss", true, true)));
  city.tick(5);
  auto id = city.referrals().front().caseId;
  assert(city.investigations().at(id).witnesses.at(0).witnessId == "witness");
  assert(city.investigations().at(id).evidence.empty());
  city.tick(6);
  assert(city.referrals().front().stage == ReviewStage::AwaitingInvestigator);
  assert(city.addOfficer(officer("reviewer", false, true)));
  city.tick(7);
  assert(city.officers().at("reviewer").state == UnitState::Assigned);
  city.tick(8);
  city.tick(8);
  assert(city.investigations().at(id).evidence.size() == 1);
  auto snapshot = city.snapshot(8);
  const double clearConfidence = city.investigations().at(id).leadConfidence;
  assert(clearConfidence > .9 && clearConfidence <= 1);
  Simulation resumed(db);
  assert(resumed.restore(snapshot));
  snapshot.referrals[0].investigatorId = "subject";
  assert(!resumed.restore(snapshot));
  resumed.tick(9);
  assert(resumed.investigations().at(id).evidence.size() == 2);
  assert(resumed.investigations().at(id).leadConfidence == clearConfidence);
  resumed.tick(10);
  assert(resumed.officers().at("reviewer").state == UnitState::Available);
  assert(resumed.referrals().front().stage == ReviewStage::Corroborated);
  assert(resumed.investigations().at(id).state == IncidentState::Resolved);
  assert(resumed.restore(resumed.snapshot(11)));
  resumed.tick(12);
  assert(resumed.investigations().at(id).evidence.size() == 2);

  Simulation media(db);
  setup(media);
  assert(media.addOfficer(officer("mgr", true)));
  assert(media.addOfficer(officer("ia", false, true)));
  assert(media.startBodyCamera("witness", "archive", 1));
  int requests = 0;
  media.setFootageReviewer([&](const EntityId &, const EntityId &investigator,
                               const BodyCameraClip &clip,
                               Tick eventTick) -> std::optional<CameraView> {
    assert(investigator == "ia" && eventTick == 2 &&
           clip.recordingId == "archive");
    ++requests;
    return std::nullopt;
  });
  assert(media
             .offerBribe("driver", 2,
                         {{"witness", .8, CameraView::ExchangeVisible}})
             .value());
  for (Tick t = 3; t <= 5; ++t)
    media.tick(t);
  assert(requests == 1);
  Simulation reload(db);
  assert(reload.restore(media.snapshot(5)));
  reload.tick(6);
  assert(!reload.referrals()[0].clips[0].reviewedAt);
  reload.setFootageReviewer([](const auto &, const auto &, const auto &, Tick) {
    return CameraView::None;
  });
  reload.tick(7);
  reload.tick(8);
  assert(reload.referrals()[0].stage == ReviewStage::Inconclusive);
  assert(reload.investigations()
             .at(reload.referrals()[0].caseId)
             .evidence.empty());

  for (int scenario = 0; scenario < 3; ++scenario) {
    Simulation s(db);
    setup(s);
    assert(s.addOfficer(officer("boss", true)));
    assert(s.addOfficer(officer("reviewer", false, true)));
    if (scenario != 0)
      assert(s.startBodyCamera("witness", "B", 1));
    assert(s.offerBribe("driver", 2,
                        {{"witness", scenario == 2 ? 0. : .8,
                          scenario == 1 ? CameraView::Obstructed
                                        : CameraView::ExchangeVisible}})
               .value());
    if (!scenario)
      assert(s.startBodyCamera("witness", "late", 3));
    for (Tick t = 3; t < 10; ++t)
      s.tick(t);
    const auto &r = s.referrals().at(0);
    if (scenario == 2) {
      assert(r.stage == ReviewStage::AuditOnly && s.investigations().empty());
    } else {
      assert(r.stage == ReviewStage::Inconclusive);
      assert(r.clips.size() == static_cast<std::size_t>(scenario));
      assert(s.investigations().at(r.caseId).leadConfidence == .8);
    }
  }
}
