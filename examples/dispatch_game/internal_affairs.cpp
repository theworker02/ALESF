#include "civic_sentinel/simulation.hpp"
#include <iostream>
using namespace civic_sentinel;

int main() {
  InMemoryPersistence memory;
  Simulation city(memory);
  city.subscribe([](const SimulationEvent &e) {
    std::cout << e.at << " " << e.primaryId << " " << e.secondaryId << " "
              << e.detail << '\n';
  });
  Officer patrol{"unit-7", "pd", "Patrol"};
  patrol.personality.corrupt = true;
  Officer supervisor{"sgt-2", "pd", "Shift supervisor"};
  supervisor.rank = PoliceRank::Sergeant;
  Officer reviewer{"ia-3", "pd", "Case investigator"};
  reviewer.internalAffairs = true;
  Agency pd{"pd", "City Police", Service::Police, {{0, 0}, {50, 50}}};
  pd.policy.simulateBribeReview=true;
  if (!city.addAgency(pd) ||
      !city.addOfficer(patrol) || !city.addOfficer(supervisor) ||
      !city.addOfficer(reviewer) ||
      !city.addOfficer({"unit-8", "pd", "Witness"}))
    return 1;
  if (!city.startBodyCamera("unit-8", "shift-1/8", 1) ||
      !city.startBodyCamera("unit-7", "shift-1/7", 1) ||
      !city.startTrafficStop({"driver", "unit-7", "sedan", {}, false, 2}))
    return 2;

  // These are observations supplied by the game's perception system.
  auto accepted = city.offerBribe("driver", 3,
                                  {{"unit-8", .75, CameraView::ExchangeVisible},
                                   {"unit-7", 0, CameraView::Obstructed}});
  if (!accepted.value_or(false) || !city.stopBodyCamera("unit-8", 4) ||
      !city.stopBodyCamera("unit-7", 4))
    return 3;
  for (Tick t = 4; t <= 8; ++t)
    city.tick(t);
  const auto &r = city.referrals().front();
  const auto &file = city.investigations().at(r.caseId);
  return r.stage == ReviewStage::Corroborated && file.witnesses.size() == 1 &&
                 file.evidence.size() == 2 &&
                 file.state == IncidentState::Resolved
             ? 0
             : 4;
}
