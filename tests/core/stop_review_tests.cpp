#include "civic_sentinel/simulation.hpp"
#include <cassert>
using namespace civic_sentinel;
namespace {
struct Scene {
  InMemoryPersistence db;
  Simulation city{db};
  Scene(bool linked = false, bool camera = true, bool history = false) {
    Agency pd{"pd", "City", Service::Police, {{0, 0}, {10, 10}}};
    pd.policy.autoRecord = camera;
    pd.policy.auditPercent = 0;
    assert(city.addAgency(pd));
    assert(city.addOfficer({"unit", "pd", "Patrol"}));
    if (history) {
      assert(city.startBodyCamera("unit", "shift", 0));
      for (const auto *reason :
           {"Speed", "Red light", "Lane change", "Stop sign"}) {
        TrafficStop stop{"driver", "unit", "previous"};
        stop.statedReason = reason;
        bool arrested = stop.statedReason == "Lane change";
        if (arrested) {
          stop.civilianId = "prior";
          assert(city.reportIncident(
              {"old", IncidentKind::TrafficViolation, {}, 1}));
          assert(city.dispatch(0).size() == 1);
          assert(
              city.updateTravel({"old", "unit", TravelEvent::Arrived, {}, 0}));
        }
        assert(city.startTrafficStop(stop));
        assert(city.recordTrafficAction(reason, stop.civilianId, "unit",
                                        TrafficAction::Citation, reason, 0,
                                        200));
        assert(!city.recordTrafficAction(reason, stop.civilianId, "unit",
                                         TrafficAction::Citation, reason, 0));
        if (arrested) {
          assert(!city.recordTrafficAction("arrest", "prior", "unit",
                                           TrafficAction::Arrest, reason, 0));
          assert(city.importCustody(
              {"prior", "unit", "old", CustodyState::Detained, 0}));
          assert(city.recordTrafficAction("arrest", "prior", "unit",
                                          TrafficAction::Arrest, reason, 0,
                                          100));
          assert(
              city.transitionCustody("prior", CustodyState::Transporting, 0));
          assert(city.transitionCustody("prior", CustodyState::Booked, 0));
          assert(city.resolveIncident("old", 0));
        }
        assert(city.endTrafficStop(stop.civilianId, 0));
      }
      assert(city.stopBodyCamera("unit", 0, true));
    }
    if (linked) {
      assert(city.reportIncident(
          {"minor", IncidentKind::TrafficViolation, {}, 1}));
      assert(city.dispatch(0).size() == 1);
      assert(city.updateTravel({"minor", "unit", TravelEvent::Arrived, {}, 1}));
    }
    Officer boss{"boss", "pd", "Supervisor"};
    boss.rank = PoliceRank::Sergeant;
    assert(city.addOfficer(boss));
    if (history) {
      assert(city.startTrafficStop({"peer", "boss", "sedan", {}, false, 1}));
      assert(city.endTrafficStop("peer", 1));
    }
    assert(city.startTrafficStop({"driver", "unit", "car", {}, false, 2}));
    assert(city.requestSupervisor("driver", 3) == "boss");
    assert(!city.hearStopAccount("driver", "boss", "driver",
                                 StopGrounds::Disputes, "Early", 3));
    assert(city.arriveTrafficSupervisor("driver", "boss", 4));
  }
};
void remedies(Simulation &s, const EntityId &id, Tick now) {
  assert(s.openFineAccount("prior", 250));
  assert(!s.openFineAccount("prior", 500));
  assert(s.openFineAccount("driver", 100));
  assert(!s.payFine("driver", "Lane change", "wrong", 10, now));
  assert(!s.payFine("driver", "Speed", "too much", 101, now));
  assert(s.payFine("driver", "Speed", "paid", 50, now));
  assert(s.payFine("prior", "Lane change", "first", 75, now));
  assert(!s.payFine("prior", "Lane change", "first", 75, now));
  assert(!s.payFine("prior", "Lane change", "over", 126, now));
  assert(s.payFine("prior", "Lane change", "second", 25, now));
  assert(s.payFine("prior", "arrest", "third", 100, now));
  assert(s.fineBalance("prior") == 50 && s.trafficRecord("prior").size() == 2);
  assert(s.dismissalNotices("prior").empty());
  Officer commander{"command", "pd", "IA command"};
  commander.internalAffairs = true;
  commander.rank = PoliceRank::Captain;
  assert(s.addOfficer(commander));
  Officer reviewer{"review", "pd", "Independent reviewer"};
  reviewer.rank = PoliceRank::Chief;
  reviewer.trafficReviewAuthority = true;
  assert(s.addOfficer(reviewer));
  assert(!s.suspendForPattern(id, "ia", "Conflict", now));
  assert(!s.suspendForPattern(id, "review", "No IA authority", now));
  assert(!s.suspendForPattern(id, "command", "Too early", now - 1));
  assert(s.suspendForPattern(id, "command", "Repeated false grounds", now));
  assert(!s.suspendForPattern(id, "command", "Duplicate", now));
  assert(s.officers().at("unit").state == UnitState::OffDuty);
  auto until = s.officers().at("unit").suspendedUntil;
  assert(until > now);
  assert(!s.startTrafficStop({"new", "unit", "car", {}, false, now}));
  assert(s.restore(s.snapshot(now)));
  assert(!s.reopenTrafficCase(id, "command", "Speed", "Not investigator", now));
  for (auto key : {"Speed", "Lane change", "arrest", "Stop sign"}) {
    assert(s.reopenTrafficCase(id, "ia", key, "Review original evidence", now));
    assert(
        s.investigations().at(s.trafficCases().at(key).investigationId).state ==
        IncidentState::Active);
    assert(!s.reopenTrafficCase(id, "ia", key, "Duplicate", now));
  }
  assert(s.restore(s.snapshot(now)));
  auto dismiss = TrafficCaseState::Dismissed;
  assert(!s.resolveTrafficCase("Speed", "review", dismiss, "Contrary evidence",
                               now));
  assert(!s.resolveTrafficCase("Stop sign", "review", dismiss,
                               "Missing footage", now));
  assert(s.resolveTrafficCase("Speed", "review", TrafficCaseState::Upheld,
                              "Supported by video", now));
  assert(
      !s.resolveTrafficCase("arrest", "command", dismiss, "No authority", now));
  assert(!s.resolveTrafficCase("arrest", "review", dismiss, " ", now));
  assert(s.resolveTrafficCase("Lane change", "review", dismiss,
                              "Incorrect driver", now));
  assert(s.fineBalance("prior") == 150 && s.fineBalance("driver") == 50);
  assert(s.trafficCases().at("Lane change").outstanding() == 0);
  assert(s.trafficRecord("prior") == std::vector<EntityId>{"arrest"});
  assert(!s.payFine("prior", "Lane change", "late", 1, now));
  assert(s.dismissalNotices("driver").empty());
  auto notice = s.dismissalNotices("prior").front();
  assert(notice.refunded == 100 && !notice.read &&
         notice.caseId == "Lane change");
  assert(!s.acknowledgeDismissal("driver", "Lane change"));
  assert(s.acknowledgeDismissal("prior", "Lane change"));
  assert(!s.acknowledgeDismissal("prior", "Lane change"));
  assert(s.custodyRecords().at("prior").state == CustodyState::Booked);
  // Branch from an already released booking and add a separate detention.
  auto booked = s.snapshot(now);
  auto noPayment = booked;
  noPayment.trafficCases.at("arrest").payments.clear();
  assert(s.restore(noPayment));
  assert(s.resolveTrafficCase("arrest", "review", dismiss, "Unpaid", now));
  assert(s.fineBalance("prior") == 250 &&
         s.trafficCases().at("arrest").refunded() == 0);
  auto released = booked;
  released.custody.front().state = CustodyState::Released;
  assert(s.restore(released));
  assert(s.reportIncident({"separate", IncidentKind::Crime, {}, 2, now}));
  assert(s.importCustody(
      {"prior", "boss", "separate", CustodyState::Detained, now}));
  assert(s.restore(s.snapshot(now)));
  assert(s.resolveTrafficCase("arrest", "review", dismiss, "Prior case only",
                              now));
  assert(s.custodyRecords().at("prior").incidentId == "separate");
  assert(s.custodyRecords().at("prior").state == CustodyState::Detained);
  assert(s.trafficCases().at("arrest").archivedCustody->state ==
         CustodyState::Released);
  assert(s.restore(s.snapshot(now)));
  assert(s.restore(booked));
  assert(s.resolveTrafficCase("arrest", "review", dismiss,
                              "Only basis discredited", now));
  assert(!s.resolveTrafficCase("arrest", "review", dismiss, "Duplicate", now));
  assert(s.custodyRecords().at("prior").state == CustodyState::Released);
  assert(s.restore(s.snapshot(now)));
  assert(s.fineBalance("prior") == 250 && s.trafficRecord("prior").empty());
  assert(s.dismissalNotices("prior").size() == 2);
  assert(s.trafficCases().at("Lane change").noticeRead);
  auto corruptPayments = s.snapshot(now);
  corruptPayments.trafficCases.at("Lane change").payments.front().amount = 300;
  assert(!s.restore(corruptPayments));
  auto bad = s.snapshot(now);
  bad.trafficCases.at("arrest").reviewerId = "unit";
  assert(!s.restore(bad));
  bad = s.snapshot(now);
  bad.custody.front().state = CustodyState::Booked;
  assert(!s.restore(bad));
  auto prior = s.snapshot(now);
  s.tick(until);
  assert(s.officers().at("unit").state == UnitState::Available);
  assert(s.restore(prior));
  assert(s.fileAppeal("unit", id, "New evidence", now + 1));
  assert(s.resolveAppeal("unit", id, "review", AppealStatus::Overturned,
                         "Policy error", now + 2));
  assert(s.restore(s.snapshot(now + 2)));
  assert(s.officers().at("unit").state == UnitState::Available);
  assert(s.trafficCases().at("arrest").state == dismiss);
  assert(s.trafficCases().at("Lane change").state == dismiss);
}
void reviewHistory(Simulation &s, const EntityId &id) {
  assert(!s.beginPatternReview(id, "boss", 24));
  assert(!s.beginPatternReview(id, "ia", 21));
  assert(s.beginPatternReview(id, "ia", 24));
  assert(!s.beginPatternReview(id, "ia", 24));
  assert(s.officers().at("ia").state == UnitState::Assigned);
  assert(s.stopHistory().size() == 7);
  auto items = s.patternReviews().back().stops;
  assert(items.size() == 4 && s.patternReviews().back().summary().pending == 4);
  assert(!s.finishPatternReview(id, "ia", "Too early", 25));
  auto corrupt = s.snapshot(25);
  corrupt.patternReviews.front().stops.front().archiveIndex = 4;
  assert(!s.restore(corrupt));
  auto clean = s.snapshot(25);
  for (const auto &item : items)
    assert(s.noteMissingHistory(item.id, "ia", "Expired", 25));
  assert(!s.patternReviews().front().summary().repeated());
  assert(s.finishPatternReview(id, "ia", "No retained video", 26));
  assert(!s.reopenTrafficCase(id, "ia", "Speed", "Insufficient evidence", 26));
  assert(s.restore(clean));
  assert(!s.noteMissingHistory(items[3].id, "boss", "Expired", 25));
  assert(s.noteMissingHistory(items[3].id, "ia", "Expired", 25));
  assert(
      !s.attachFootage(items[3].id, VideoSource::Body, "shift", "unit", 1, 25));
  Tick now = 26;
  for (unsigned i = 0; i < 3; ++i) {
    auto key = items[i].id;
    const auto archived = s.stopHistory().at(items[i].archiveIndex);
    assert(archived.driverId == (i == 2 ? "prior" : "driver") &&
           archived.vehicleId == "previous");
    assert(archived.officerId == "unit" && !archived.statedReason.empty());
    assert(!s.attachFootage(key, VideoSource::Body, "shift", "boss", 2, now));
    assert(s.attachFootage(key, VideoSource::Body, "shift", "unit", 2, now));
    assert(!s.openFootage(key, "unit", "shift", now));
    assert(s.openFootage(key, "ia", "shift", now++));
    s.setFrameReader([archived](const auto &source, const auto &recording,
                                size_t) -> std::optional<VideoFrame> {
      if (source != archived.id || recording != "shift")
        return std::nullopt;
      return VideoFrame{1, 1, {1, 2, 3, 255}};
    });
    for (unsigned frame = 0; frame < 2; ++frame) {
      assert(s.readFootageFrame(key, "ia", "shift", now));
      assert(!s.recordVideoFinding(key, "ia", "shift", VideoFinding::Supports,
                                   "Skipped", now + 1));
      assert(s.confirmFramePresented(key, "ia", "shift", frame, now));
      assert(s.restore(s.snapshot(now++)));
    }
    auto finding = i == 0   ? VideoFinding::Contradicts
                   : i == 1 ? VideoFinding::Unclear
                            : VideoFinding::Supports;
    assert(s.recordVideoFinding(key, "ia", "shift", finding,
                                archived.statedReason, now++));
  }
  auto summary = s.patternReviews().front().summary();
  assert(summary.repeated() && summary.supporting == 1 &&
         summary.contradicting == 1 && summary.unclear == 1 &&
         summary.unavailable == 1 && !summary.pending);
  assert(!s.finishPatternReview(id, "boss", "Unauthorized", now));
  assert(s.finishPatternReview(id, "ia", "One prior concern requires follow-up",
                               now));
  assert(s.restore(s.snapshot(now)));
  assert(s.officers().at("ia").state == UnitState::Available);
  assert(!s.beginPatternReview(id, "ia", now));
  assert(s.referrals().size() == 1 &&
         s.officers().at("unit").discipline.empty());
  remedies(s, id, now);
}
void investigate(Simulation &s, const EntityId &video, bool linked) {
  const auto source = s.trafficStops().at("driver").review->id;
  const auto refer = [&](const EntityId &actor, std::string basis) {
    return s.releaseAndReferFalseStop("driver", actor, "No violation observed",
                                      std::move(basis), 13);
  };
  assert(!refer("unit", "Unauthorized"));
  assert(!refer("boss", "  "));
  assert(s.setStopSafeToRelease("driver", false, 12));
  assert(!refer("boss", "Documents still held"));
  assert(!s.trafficStops().at("driver").ended && s.referrals().empty());
  assert(s.setStopSafeToRelease("driver", true, 13));
  const auto id =
      refer("boss", "Officer acknowledged green before claiming red");
  assert(id && !refer("boss", "Duplicate"));
  assert(s.trafficStops().at("driver").ended);
  assert(s.trafficStops().at("driver").review->referralId == *id);
  assert(s.restore(s.snapshot(13)));
  assert(s.referrals().size() == 1);
  const auto &entry = s.referrals().front();
  assert(entry.stage == ReviewStage::AwaitingInvestigator);
  assert(entry.reason == Misconduct::FalseReport && !entry.recordSupports);
  assert(entry.officerId == "unit" && entry.supervisorId == "boss");
  assert(entry.incidentId == (linked ? "minor" : ""));
  assert(entry.stopSource->reviewId == source &&
         entry.stopSource->footageNotes == "Green light");
  assert(entry.clips.front().recordingId == video &&
         !entry.clips.front().finding);
  assert(entry.clips.front().frameCount == 2 &&
         !entry.clips.front().framesRead);
  auto bad = s.snapshot(13);
  bad.referrals.front().clips.clear();
  assert(!s.restore(bad));
  s.tick(14);
  assert(s.referrals().front().investigatorId.empty());
  assert(s.startTrafficStop({"driver", "unit", "other", {}, false, 15}));
  assert(s.endTrafficStop("driver", 16));
  assert(s.restore(s.snapshot(16)));
  const auto &accounts = s.investigations().at(*id).witnesses;
  assert(accounts.size() == 2);
  assert(accounts[0].witnessId == "driver" &&
         accounts[0].account == "The light was green" &&
         accounts[0].recordedAt == 5);
  assert(accounts[1].witnessId == "unit" &&
         accounts[1].account == "I saw red" && accounts[1].recordedAt == 11);
  Officer ia{"ia", "pd", "Investigator"};
  ia.internalAffairs = true;
  assert(s.addOfficer(ia));
  s.tick(17);
  assert(!s.beginPatternReview(*id, "ia", 17));
  assert(!s.openFootage(*id, "boss", video, 18));
  assert(s.openFootage(*id, "ia", video, 18));
  assert(!s.finishInquiry(*id, "ia", true, "Supervisor already viewed", 19));
  for (unsigned i = 0; i < 2; ++i) {
    assert(s.readFootageFrame(*id, "ia", video, 19 + i));
    assert(s.confirmFramePresented(*id, "ia", video, i, 19 + i));
    assert(s.restore(s.snapshot(19 + i)));
  }
  assert(s.recordVideoFinding(
      *id, "ia", video, linked ? VideoFinding::Supports : VideoFinding::Unclear,
      "Independent review", 21));
  if (!linked)
    assert(!s.finishInquiry(*id, "ia", true, "Cannot establish intent", 22));
  assert(s.finishInquiry(*id, "ia", linked, "IA assessment", 22));
  assert(s.officers().at("unit").discipline.empty());
  assert(!s.decideDiscipline(*id, "boss", true, 23));
  assert(s.restore(s.snapshot(23)));
  if (linked)
    reviewHistory(s, *id);
  else
    assert(!s.beginPatternReview(*id, "ia", 24));
}
void review(bool release, bool linked, bool refer = false) {
  Scene scene(linked, true, refer);
  auto &s = scene.city;
  auto id = s.trafficStops().at("driver").review->id;
  auto video = s.officers().at("unit").recordingId;
  assert(!s.hearStopAccount("driver", "unit", "driver", StopGrounds::Supports,
                            "unauthorized", 5));
  assert(!s.hearStopAccount("driver", "boss", "stranger", StopGrounds::Disputes,
                            "unknown", 5));
  assert(s.hearStopAccount("driver", "boss", "driver", StopGrounds::Disputes,
                           "The light was green", 5));
  assert(!s.hearStopAccount("driver", "boss", "driver", StopGrounds::Supports,
                            "overwrite", 5));
  assert(!s.attachFootage(id, VideoSource::Body, video, "boss", 2, 6));
  assert(!s.attachFootage(id, VideoSource::Body, "wrong", "unit", 2, 6));
  assert(s.attachFootage(id, VideoSource::Body, video, "unit", 2, 6));
  assert(!s.noteMissingStopFootage("driver", "boss", "skip", 6));
  assert(!s.openFootage(id, "unit", video, 7));
  assert(s.openFootage(id, "boss", video, 7));
  s.setFrameReader([id, video](const auto &key, const auto &clip,
                               size_t) -> std::optional<VideoFrame> {
    if (key != id || clip != video)
      return std::nullopt;
    return VideoFrame{1, 1, {1, 2, 3, 255}};
  });
  for (unsigned i = 0; i < 2; i++) {
    assert(s.readFootageFrame(id, "boss", video, 8 + i));
    assert(!s.recordVideoFinding(id, "boss", video, VideoFinding::Supports,
                                 "skipped", 11));
    assert(s.confirmFramePresented(id, "boss", video, i, 8 + i));
    assert(s.restore(s.snapshot(8 + i)));
  }
  assert(s.recordVideoFinding(id, "boss", video,
                              release ? VideoFinding::Contradicts
                                      : VideoFinding::Supports,
                              release ? "Green light" : "Red light", 10));
  assert(s.officers().at("unit").recordingId == video);
  assert(!s.decideStop("driver", "boss", StopDecision::Release,
                       "missing account", 11));
  assert(!s.releaseAndReferFalseStop("driver", "boss", "No violation",
                                     "Missing account", 11));
  assert(s.hearStopAccount("driver", "boss", "unit", StopGrounds::Supports,
                           "I saw red", 11));
  assert(!s.decideStop("driver", "unit", StopDecision::TakeOver, "unauthorized",
                       12));
  assert(!s.decideStop("driver", "boss", StopDecision::Release, "stale", 10));
  auto decision = s.assessStop("driver", "boss", 12);
  assert(decision ==
         (release ? StopDecision::Release : StopDecision::TakeOver));
  if (refer) {
    if (linked)
      assert(s.decideStop("driver", "boss", StopDecision::TakeOver,
                          "Review paperwork", 12));
    investigate(s, video, linked);
    return;
  }
  if (!release)
    assert(!s.releaseAndReferFalseStop("driver", "boss", "No violation",
                                       "Footage supports stop", 12));
  assert(s.decideStop("driver", "boss", *decision,
                      "Reviewed both statements and recording", 12));
  assert(s.restore(s.snapshot(12)));
  if (!release) {
    assert(s.trafficStops().at("driver").officerId == "boss");
    assert(s.officers().at("boss").state == UnitState::TrafficStop);
    assert(s.officers().at("unit").recordingId.empty());
    assert(!s.decideStop("driver", "boss", StopDecision::TakeOver, "duplicate",
                         13));
    assert(s.submitDocuments("driver", DocumentStatus::Presented, 13));
    assert(!s.decideStop("driver", "boss", StopDecision::Release, "papers held",
                         14));
    assert(s.setStopSafeToRelease("driver", true, 14));
    assert(s.decideStop("driver", "boss", StopDecision::Release,
                        "Warning issued", 15));
  }
  assert(s.trafficStops().at("driver").ended);
  assert(s.officers().at("boss").state == UnitState::Available);
  assert(s.officers().at("unit").state == UnitState::Available);
  assert(
      !s.decideStop("driver", "boss", StopDecision::Release, "duplicate", 16));
  assert(s.restore(s.snapshot(16)));
  auto bad = s.snapshot(16);
  bad.trafficStops.front().review->clip.framesRead = 0;
  assert(!s.restore(bad));
  assert(s.referrals().empty());
}
void missing() {
  Scene scene(false, false);
  auto &s = scene.city;
  assert(s.hearStopAccount("driver", "boss", "unit", StopGrounds::Unsure,
                           "Unsure", 5));
  assert(s.hearStopAccount("driver", "boss", "driver", StopGrounds::Declined,
                           "Declined to speak", 6));
  assert(!s.assessStop("driver", "boss", 7));
  assert(s.noteMissingStopFootage("driver", "boss", "No camera issued", 7));
  assert(s.assessStop("driver", "boss", 8) == StopDecision::TakeOver);
  assert(s.reportIncident({"crime", IncidentKind::Crime, {}, 3, 8}));
  assert(
      s.importCustody({"driver", "unit", "crime", CustodyState::Detained, 9}));
  assert(!s.decideStop("driver", "boss", StopDecision::Release, "unsafe", 10));
}
} // namespace
int main() {
  Scene legacy;
  auto save = legacy.city.snapshot(4);
  save.version = 10;
  save.trafficStops.front().review.reset();
  save.trafficStops.front().startedAt = 0;
  save.trafficStops.front().initialRecording.clear();
  assert(legacy.city.restore(save));
  assert(legacy.city.trafficStops().at("driver").review);
  assert(
      legacy.city.noteMissingStopFootage("driver", "boss", "Legacy stop", 5));
  for (bool linked : {false, true}) {
    review(true, linked, true);
    review(true, linked);
    review(false, linked);
  }
  missing();
}
