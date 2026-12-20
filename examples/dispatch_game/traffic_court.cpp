#include "civic_sentinel/runtime/stop_director.hpp"
#include <iostream>
#include <stdexcept>
using namespace civic_sentinel;
using namespace civic_sentinel::high_risk;

int main(int argc, char **argv) try {
  std::string choice;
  if (argc == 2)
    choice = argv[1];
  else {
    std::cout << "Choose pay, contest or summons > ";
    std::cin >> choice;
  }
  if (choice != "pay" && choice != "contest" && choice != "summons")
    return 2;
  auto require = [](bool ok) {
    if (!ok)
      throw std::runtime_error("Court action rejected");
  };
  InMemoryPersistence memory;
  Simulation city(memory);
  require(city.addAgency(
      {"pd", "Turnaquil Police", Service::Police, {{0, 0}, {50, 50}}}));
  require(city.addOfficer({"P14", "pd", "Lee"}));
  require(city.openFineAccount("driver", 200));
  StopDirector director(city, "market", "P14");
  Tick now = 1;
  require(director.beginRoutine({"car", "driver", {}, 62, 50}, now));
  for (auto event :
       {"Verified", "Delivered", "SiteSafe", "Stopped", "Parked", "NoGlare",
        "PassengerClear", "AtRear", "Observed", "Checked", "Heard", "Explained",
        "Heard", "Shown", "Presented", "Verified"})
    require(director.advanceRoutine(event, ++now));
  bool mandatory = choice == "summons";
  require(director.advanceRoutine(
      mandatory ? "Summon" : "Cite", ++now, "C-27", 80,
      TicketTerms{"Turnaquil Municipal Court", "TR-14", 100, mandatory, 5}));
  auto &ticket = city.trafficCases().at("C-27");
  auto &docket = *ticket.court;
  std::cout << ticket.id << " / " << ticket.grounds << " / "
            << docket.terms.offenseCode << " / " << ticket.fine << " credits\n"
            << docket.terms.venue
            << (mandatory ? " | appearance required at " : " | respond by ")
            << docket.dueAt() << "\n";
  for (auto event : {"Explained", "Returned", "Reentered"})
    require(director.advanceRoutine(event, ++now));
  if (choice == "pay") {
    require(city.payFine("driver", "C-27", "receipt", 80, 40));
  } else {
    if (!mandatory)
      require(city.contestTicket("C-27", "driver", 40, 100));
    city.processCourtDeadlines(95, 5);
    require(city.checkInCourt("C-27", "driver", 101));
    require(city.rescheduleHearing("C-27", 102, 130,
                                   "Officer testimony requested", true));
    require(city.courtCalendar("P14").size() == 1);
    std::cout << "Officer P14 summoned for trial at " << docket.dueAt() << "\n";
    require(city.checkInCourt("C-27", "driver", 130));
    require(city.checkInCourt("C-27", "P14", 131));
    require(city.giveTestimony("C-27", "driver", "I passed a new speed sign.",
                               132));
    require(city.giveTestimony(
        "C-27", "P14", "The reading was taken near the junction.", 133));
    // The example host supplies a ruling. The SDK enforces attendance and
    // applies it.
    require(city.decideTicket(
        "C-27",
        mandatory ? TrafficCaseState::Upheld : TrafficCaseState::Dismissed,
        mandatory ? "Location verified" : "Location not established", 134));
    std::cout << docket.ruling << "\n";
  }
  std::cout << "Outstanding " << ticket.outstanding() << " | balance "
            << city.fineBalance("driver").value() << "\n";
  require(ticket.outstanding() == (mandatory ? 80u : 0u));
  require(city.restore(city.snapshot(140)));
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << "\n";
  return 1;
}
