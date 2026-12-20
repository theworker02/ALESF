#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
namespace {
void setup(Simulation &s, unsigned percent) {
  Agency pd{"pd", "Metro", Service::Police, {{0, 0}, {50, 50}}};
  pd.policy.auditPercent = percent;
  assert(s.addAgency(pd));
  assert(s.addOfficer({"lead", "pd", "Lead"}));
}
Officer supervisor(EntityId id) {
  Officer u{id, "pd", "Supervisor"};
  u.rank = PoliceRank::Sergeant;
  return u;
}
void driverRequest() {
  InMemoryPersistence db;
  Simulation s(db);
  setup(s, 0);
  Officer peer{"peer", "pd", "Peer"};
  peer.supervisor = true;
  assert(s.addOfficer(peer));
  assert(s.startTrafficStop(
      {"driver", "lead", "car", DocumentStatus::NotRequested, false, 3}));
  assert(!s.requestSupervisor("other", 4));
  assert(!s.requestSupervisor("driver", 2));
  assert(!s.trafficStops().at("driver").supervisorRequested);
  assert(!s.requestSupervisor("driver", 4));
  assert(s.trafficStops().at("driver").supervisorRequested);
  assert(s.restore(s.snapshot(4)));
  auto senior = supervisor("senior");
  senior.personality.negotiation = 1;
  assert(s.addOfficer(senior));
  assert(s.addOfficer(supervisor("junior")));
  s.setRouteCost(
      [](const Officer &, const Incident &, Tick now) -> std::optional<double> {
        if (now < 6)
          return std::nullopt;
        return 1.;
      });
  s.tick(5);
  assert(s.trafficStops().at("driver").supervisorId.empty());
  s.tick(6);
  assert(s.trafficStops().at("driver").supervisorId == "senior");
  assert(!s.arriveTrafficSupervisor("driver", "junior", 7));
  assert(s.arriveTrafficSupervisor("driver", "senior", 7));
  assert(!s.arriveTrafficSupervisor("driver", "senior", 7));
  assert(s.officers().at("senior").autoRecording);
  assert(s.restore(s.snapshot(7)));
  assert(s.endTrafficStop("driver", 8));
  assert(s.officers().at("senior").state == UnitState::Available);
  assert(s.snapshot(8).recordings.size() == 2);
  assert(s.cameraAudits().empty());
  assert(!s.requestSupervisor("driver", 9));
}
void overlap() {
  InMemoryPersistence db;
  Simulation s(db);
  setup(s, 0);
  assert(s.reportIncident({"call", IncidentKind::Crime, {1, 1}, 3, 1}));
  s.planPursuit({"call", "lead"});
  assert(s.officers().at("lead").recordingId.empty());
  assert(s.startTrafficStop(
      {"driver", "lead", "car", DocumentStatus::NotRequested, false, 2}));
  auto id = s.officers().at("lead").recordingId;
  assert(!id.empty());
  assert(s.beginPursuit({"call", "lead"}, 3));
  assert(s.endTrafficStop("driver", 4));
  assert(s.restore(s.snapshot(4)));
  assert(s.beginCustody({"driver", "lead", "call", CustodyState::Contact, 5}));
  assert(s.endPursuit("lead", 6));
  assert(s.transitionCustody("driver", CustodyState::Surrendered, 7));
  assert(s.transitionCustody("driver", CustodyState::Detained, 8));
  assert(s.officers().at("lead").recordingId == id);
  assert(s.transitionCustody("driver", CustodyState::Released, 9));
  assert(s.snapshot(9).recordings.size() == 1);
  assert(s.beginPursuit({"call", "lead"}, 10));
  assert(s.officers().at("lead").autoRecording);
  assert(s.endPursuit("lead", 11));
  assert(s.importCustody({"other", "lead", "call", CustodyState::Detained, 12}));
  assert(s.officers().at("lead").autoRecording);
  assert(s.transitionCustody("other", CustodyState::Released, 13));
  assert(s.startBodyCamera("lead", "manual", 14));
  assert(s.startTrafficStop(
      {"driver", "lead", "car", DocumentStatus::NotRequested, false, 15}));
  assert(s.endTrafficStop("driver", 16));
  assert(s.officers().at("lead").recordingId == "manual");
}
void audit(bool flag) {
  InMemoryPersistence db;
  Simulation s(db);
  setup(s, 100);
  assert(s.startTrafficStop({"driver", "lead", "car"}));
  assert(s.endTrafficStop("driver", 1));
  assert(s.cameraAudits().size() == 1);
  auto id = s.cameraAudits()[0].id;
  auto clip = s.cameraAudits()[0].clip.recordingId;
  assert(s.attachFootage(id, VideoSource::Body, clip, "lead", 2, 2));
  s.tick(3);
  assert(s.cameraAudits()[0].supervisorId.empty());
  assert(s.addOfficer(supervisor("boss")));
  Officer ia{"ia", "pd", "IA"};
  ia.internalAffairs = true;
  assert(s.addOfficer(ia));
  s.tick(4);
  assert(!s.openFootage(id, "ia", clip, 5));
  assert(!s.openFootage(id, "lead", clip, 5));
  assert(s.openFootage(id, "boss", clip, 5));
  auto corrupt = s.snapshot(5);
  corrupt.audits.front().supervisorId = "lead";
  assert(!s.restore(corrupt));
  s.setFrameReader(
      [](const auto &, const auto &, size_t) -> std::optional<VideoFrame> {
        return VideoFrame{1, 1, {0, 0, 0, 255}};
      });
  for (unsigned i = 0; i < 2; ++i) {
    assert(s.readFootageFrame(id, "boss", clip, 6 + i));
    assert(!s.recordVideoFinding(id, "boss", clip, VideoFinding::Supports,
                                 "skip", 8));
    assert(s.confirmFramePresented(id, "boss", clip, i, 6 + i));
    assert(s.restore(s.snapshot(6 + i)));
  }
  assert(s.referrals().empty());
  assert(s.recordVideoFinding(id, "boss", clip,
                              flag ? VideoFinding::Supports
                                   : VideoFinding::Contradicts,
                              flag ? "Possible payment" : "Routine stop", 8,
                              Misconduct::BribeAccepted));
  assert(s.restore(s.snapshot(8)));
  assert(s.officers().at("boss").state == UnitState::Available);
  assert(s.referrals().size() == (flag ? 1 : 0));
  if (!flag)
    return;
  s.tick(9);
  const auto &r = s.referrals()[0];
  assert(r.caseId == s.cameraAudits()[0].referralId);
  assert(r.investigatorId == "ia" && !r.clips[0].framesRead);
  assert(!s.finishInquiry(r.caseId, "ia", true, "skipped", 10));
  assert(s.openFootage(r.caseId, "ia", clip, 10));
  assert(s.restore(s.snapshot(10)));
}
} // namespace
static std::vector<EntityId> sample() {
  InMemoryPersistence db;
  Simulation s(db);
  setup(s, 50);
  for (Tick i = 0; i < 64; i += 2) {
    assert(s.startTrafficStop({"driver", "lead", "car", {}, false, i}));
    assert(s.endTrafficStop("driver", i + 1));
  }
  std::vector<EntityId> ids;
  for (const auto &audit : s.cameraAudits())
    ids.push_back(audit.clip.recordingId);
  assert(!ids.empty() && ids.size() < 32);
  return ids;
}
int main() {
  assert(sample() == sample());
  driverRequest();
  overlap();
  audit(false);
  audit(true);
}
