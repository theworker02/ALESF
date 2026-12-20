#include "civic_sentinel/runtime/stop_director.hpp"
#include <algorithm>
#include <cassert>

using namespace civic_sentinel;
using namespace civic_sentinel::high_risk;
using enum SimulationEventKind;
using enum TrafficCaseState;

int main() {
  InMemoryPersistence memory;
  Simulation city(memory);
  std::vector<SimulationEvent> events;
  city.subscribe([&](const auto &event) { events.push_back(event); });
  auto count = [&](SimulationEventKind kind) {
    return std::count_if(events.begin(), events.end(),
                         [&](auto &e) { return e.kind == kind; });
  };
  assert(city.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {50, 50}}}));
  assert(city.addOfficer({"A", "pd", "Lee"}));
  assert(city.openFineAccount("driver", 250));
  StopDirector d(city, "park", "A");
  Tick now = 1;
  auto approach = [&] {
    assert(d.beginRoutine({"vehicle", "driver", {}, 55, 40}, ++now));
    for (auto step :
         {"Verified", "Delivered", "SiteSafe", "Stopped", "Parked", "NoGlare",
          "DriverClear", "AtRear", "Observed", "Checked", "Heard", "Explained",
          "Heard", "Shown", "Presented", "Verified"})
      assert(d.advanceRoutine(step, ++now));
  };
  auto finish = [&] {
    for (auto step : {"Explained", "Returned", "Reentered"})
      assert(d.advanceRoutine(step, ++now));
  };
  approach();
  TicketTerms summons{"Central Court", "M-1", 120, true};
  assert(!d.advanceRoutine("Cite", now, "M", 100, summons));
  assert(!d.advanceRoutine("Summon", now, "M", 100));
  assert(!d.advanceRoutine("Summon", now, "M", 100,
                           TicketTerms{"Central Court", "M-1", now, true}));
  assert(city.trafficCases().empty());
  assert(d.advanceRoutine("Summon", now, "M", 100, summons));
  assert(d.routineSlots({{"venue", "wrong"}}).at("venue") == "Central Court");
  assert(count(CourtSummonsServed) == 1);
  finish();
  approach();
  assert(d.advanceRoutine("Cite", now, "T", 75,
                          TicketTerms{"Central Court", "T-1", 100, false, 2}));
  finish();
  assert((city.courtCalendar("driver") == std::vector<EntityId>{"T", "M"}));
  assert(city.courtCalendar("A").empty());
  assert(!city.payFine("driver", "M", "receipt", 100, now));
  assert(city.payFine("driver", "T", "part", 25, now));
  assert(!city.contestTicket("other", "T", now, 110));
  assert(city.contestTicket("T", "driver", now, 110));
  assert(!city.payFine("driver", "T", "later", 50, now));
  assert(!city.contestTicket("T", "driver", now, 115));
  assert(!city.checkInCourt("T", "driver", 109));
  assert(city.checkInCourt("T", "driver", 110));
  assert(city.rescheduleHearing("T", 110, 150, "Trial", true));
  assert(city.courtCalendar("A") == std::vector<EntityId>{"T"});
  assert(count(OfficerSummoned) == 1);
  city.processCourtDeadlines(115, 5);
  city.processCourtDeadlines(116, 5);
  assert(count(CourtReminder) == 1);
  assert(city.restore(city.snapshot(116)));
  city.processCourtDeadlines(121, 5);
  city.processCourtDeadlines(122, 5);
  assert(count(AppearanceMissed) == 1);
  assert(!city.checkInCourt("M", "driver", 122));
  assert(!city.decideTicket("M", Upheld, "Absent", 122));
  assert(city.rescheduleHearing("M", 122, 130, "Rescheduled", false));
  assert(city.checkInCourt("M", "driver", 130));
  assert(!city.checkInCourt("M", "driver", 130));
  assert(city.decideTicket("M", Upheld, "Sustained", 131));
  assert(city.payFine("driver", "M", "receipt", 100, 132));
  assert(city.fineBalance("driver") == 125);
  assert(city.checkInCourt("T", "driver", 150));
  assert(!city.decideTicket("T", Dismissed, "Too early", 150));
  assert(!city.checkInCourt("T", "stranger", 150));
  assert(city.startTrafficStop(
      {"second", "A", "other", DocumentStatus::NotRequested, false, 150}));
  assert(!city.checkInCourt("T", "A", 150));
  assert(city.endTrafficStop("second", 150));
  assert(!city.giveTestimony("T", "A", "Account", 150));
  city.processCourtDeadlines(151, 5);
  assert(city.checkInCourt("T", "A", 151));
  assert(city.attendingCourt("A"));
  assert(city.reportIncident({"waiting",IncidentKind::Crime,{1,1},3,151}));
  assert(city.dispatch(151).empty());
  assert(city.restore(city.snapshot(151)));
  assert(city.attendingCourt("A") && city.dispatch(151).empty());
  assert(city.giveTestimony("T", "A", "I observed the vehicle.", 151));
  assert(!city.giveTestimony("T", "A", "Replace", 151));
  assert(city.giveTestimony("T", "driver", "The posted limit changed.", 151));
  assert(count(TestimonyRecorded) == 2);
  assert(city.decideTicket("T", Dismissed, "Insufficient evidence", 151));
  assert(!city.attendingCourt("A"));
  assert(!city.decideTicket("T", Dismissed, "Replay", 151));
  assert(count(FineRefunded) == 1 && count(DismissalNotified) == 1);
  assert(city.fineBalance("driver") == 150);
  assert(city.dismissalNotices("driver").at(0).refunded == 25);
  assert(city.trafficRecord("driver") == std::vector<EntityId>{"M"});
  assert(city.courtCalendar("driver").empty());
  assert(city.restore(city.snapshot(151)));
  auto invalid = city.snapshot(151);
  invalid.trafficCases.at("T").court->hearings.back().officerAt = 0;
  assert(!city.restore(invalid));
  assert(city.fineBalance("driver") == 150);
  assert(city.startTrafficStop(
      {"second", "A", "other", DocumentStatus::NotRequested, false, 160}));
  assert(city.recordTrafficAction("late", "second", "A",
                                  TrafficAction::Citation, "speed", 160, 40,
                                  TicketTerms{"Central", "T", 170, false}));
  city.processCourtDeadlines(171, 1);
  assert(count(TicketOverdue) == 1);
  assert(!city.contestTicket("late", "second", 171, 180));
  assert(city.restore(city.snapshot(171)));
  Agency delivery{"service","Service",Service::Police,{{0,0},{50,50}}};
  delivery.policy.confirmTicketDelivery = true;
  assert(city.addAgency(delivery));
  assert(city.addOfficer({"B","service","Casey"}));
  assert(city.startTrafficStop({"third","B","car3",{},false,172}));
  assert(city.recordTrafficAction("deferred","third","B",TrafficAction::Citation,
                                  "speed",173,45,TicketTerms{"Room A","R",200,true}));
  assert(city.endTrafficStop("third",174));
  assert(city.restore(city.snapshot(174)));
  assert(city.courtCalendar("third").empty());
  assert(city.trafficCases().at("deferred").outstanding()==0);
  assert(!city.deliverTicket("deferred","wrong",175));
  assert(city.deliverTicket("deferred","third",176));
  assert(!city.deliverTicket("deferred","third",177));
  assert(city.trafficCases().at("deferred").outstanding()==45);
  city.processCourtDeadlines(195,5);
  assert(city.correctVenue("deferred",0,"Room B",196));
  assert(!city.correctVenue("deferred",0,"Room C",197));
  assert(count(VenueCorrected)==2);
  city.processCourtDeadlines(197,5);
  assert(events.back().kind==CourtReminder && events.back().detail=="Room B" &&
         events.back().noticeRevision==1);
  assert(city.restore(city.snapshot(197)));
}
