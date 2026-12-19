#include "civic_sentinel/core/officer_shift.hpp"
#include <chrono>
#include <iostream>
#include <thread>
using namespace civic_sentinel;
using namespace std::chrono;
int main(int argc, char **argv) {
  const bool verify = argc == 2 && std::string_view(argv[1]) == "--verify";
  const bool untimed = argc == 2 && std::string_view(argv[1]) == "--untimed";
  InMemoryPersistence db;
  Simulation city(db);
  if (!city.addAgency(
          {"pd", "Central", Service::Police, {{0, 0}, {100, 100}}}) ||
      !city.addOfficer({"player", "pd", "Patrol"}) ||
      !city.addIdentity({"player", "pd", "", "", true, true}) ||
      !city.openInvestigation({"case", "pd", "Assault"}))
    return 1;
  OfficerShift player(city, "player", {4, 12, 5, untimed, 41});
  Tick now = 1;
  auto check = [&](DutyTask task, EntityId id, EntityId subject) {
    if (!player.begin(task, id, subject, ++now))
      return false;
    while (auto p = player.prompt()) {
      auto symbol = p->symbol;
      if (verify)
        now = p->opens;
      else {
        if (!untimed)
          std::this_thread::sleep_for(milliseconds((p->opens - now) * 100));
        now = p->opens;
        std::cout << "[" << p->step << "/" << p->count << "] " << symbol + 1
                  << " > " << std::flush;
        auto start = steady_clock::now();
        std::string key;
        if (!std::getline(std::cin, key))
          return false;
        now +=
            duration_cast<milliseconds>(steady_clock::now() - start).count() /
            100;
        symbol = key.size() == 1 && key[0] >= '1' && key[0] <= '4'
                     ? unsigned(key[0] - '1')
                     : (symbol + 1) % 4;
      }
      auto result = player.press(symbol, now);
      if (result == SkillResult::Passed)
        return true;
      if (result != SkillResult::Continue)
        return false;
    }
    return false;
  };
  std::cout
      << "Match the displayed number and press Enter. "
      << (untimed
              ? "No deadline."
              : "Half a second per prompt. Use --untimed for accessible input.")
      << "\n";
  std::cout << "Undercover observation at the market.\n";
  if (check(DutyTask::BlendIn, "", "clerk")) {
    if (!player.blendIn(now))
      return 2;
  } else if (verify || !std::cin)
    return 3;
  std::cout << "Clerk suspicion " << player.suspicion("clerk") << "\n";
  if (!city.scheduleWitnessVisit("visit", "case", "witness", VisitPlace::Home,
                                 {5, 0}, ++now) ||
      city.dispatch(now).size() != 1 ||
      !city.updateTravel(
          {"visit", "player", TravelEvent::Arrived, {5, 0}, ++now}))
    return 4;
  std::cout << "Witness visit. Complete the listening check.\n";
  while (!check(DutyTask::Interview, "visit", "witness")) {
    if (verify || !std::cin)
      return 5;
    std::cout << "Missed. Try again.\n";
  }
  WitnessContact w;
  w.account = "I saw a fight outside the market.";
  if (player.interview(w, now) != VisitOutcome::Statement)
    return 6;
  std::cout << w.account << "\n";
  if (!city.reportIncident(
          {"call", IncidentKind::Disturbance, {20, 0}, 3, ++now}) ||
      city.dispatch(now).size() != 1 ||
      !city.updateTravel(
          {"call", "player", TravelEvent::Arrived, {20, 0}, ++now}))
    return 7;
  // Independent direct observation from this example's host, never inferred
  // from testimony.
  if (!player.contact("call", {"player", "subject", ++now, Conduct::Assault,
                               KnowledgeSource::DirectObservation, 1, true}) ||
      !city.transitionCustody("subject", CustodyState::Surrendered, ++now))
    return 8;
  std::cout << "Assault observed. Subject surrendered. Complete the restraint "
               "check.\n";
  while (!check(DutyTask::Restraint, "call", "subject")) {
    if (verify || !std::cin)
      return 9;
    std::cout << "Missed. Subject remains surrendered. Try again.\n";
  }
  if (!player.detain(now) ||
      !city.transitionCustody("subject", CustodyState::Transporting, ++now) ||
      !city.transitionCustody("subject", CustodyState::Booked, ++now) ||
      !city.resolveIncident("call", now))
    return 10;
  std::cout << "Transport and booking recorded. Unit available.\n";
}
