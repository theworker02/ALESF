#include "civic_sentinel/runtime.hpp"
#include <cassert>
using namespace civic_sentinel;
class Adapter final : public IExecutionAdapter {
public:
  bool begin(const ExecutionRequest &r) override {
    started.push_back(r);
    return true;
  }
  void cancel(const ExecutionRequest &r) override { cancelled.push_back(r); }
  std::vector<ExecutionRequest> started, cancelled;
};
int main() {
  Adapter a;
  ActionRuntime r(a);
  assert(r.submit(
      {"stop",
       {{ActionKind::VehicleControl, "officer", "unit", "vehicle.lights.on"},
        {ActionKind::Animation, "officer", "", "officer.approach_vehicle"}}}));
  assert(r.update() && a.started.size() == 1);
  assert(r.reportCompletion("stop", true));
  assert(r.update() && a.started.size() == 2);
  assert(!r.reportCompletion("stop", true)); // Duplicate first-step callback.
  assert(!r.reportCompletion(a.started.front(), true));
  auto wrong = a.started.back();
  ++wrong.attempt;
  assert(!r.reportCompletion(wrong, false));
  assert(r.reportCompletion(a.started.back(), true));
  assert(r.find("stop")->status == ActionStatus::Completed);
  ActionDefinition use{ActionKind::VehicleControl,"a","car","drive",true,3};
  assert(r.submit({"first",{use}}) && r.submit({"second",{use}}));
  assert(r.update(10));
  auto old = a.started.back();
  assert(!r.update(12) && a.cancelled.empty());
  assert(r.update(13) && a.cancelled.at(0).attempt == old.attempt);
  assert(r.find("first")->status == ActionStatus::Failed);
  assert(!r.reportCompletion(old,true));
  assert(r.find("second")->status == ActionStatus::Running);
  assert(r.cancel("second") && !r.reportCompletion(a.started.back(),true));
  assert(!r.submit({"bad",{use},ActionStatus::Running,99}));
  InMemoryPersistence memory;
  Simulation city(memory);
  Agency pd{"pd","City",Service::Police,{{0,0},{50,50}}};
  pd.policy.threatLifetime = 2;
  assert(city.addAgency(pd));
  assert(city.addOfficer({"a","pd","First",{1,1}}));
  assert(city.reportIncident({"call",IncidentKind::Crime,{1,1}}));
  assert(city.beginPursuit({"call","a"},14));
  assert(r.submitPursuit(city,"a",{"chase",{use}}));
  assert(r.update(14));
  auto drive = a.started.back();
  assert(city.endPursuit("a",15));
  assert(city.beginPursuit({"call","a"},15));
  assert(!r.reportCompletion(drive,true));
  assert(r.find("chase")->status == ActionStatus::Cancelled);
  assert(a.cancelled.back().attempt == drive.attempt);
  assert(city.endPursuit("a",16));
  assert(city.beginApprehension({"enc","a","person","call",ApprehensionState::Commands,3}));
  ActionDefinition posture{ActionKind::Animation,"a","upper","protect"};
  assert(!r.submitAttackResponse(city,"enc",{"react",{posture}}));
  assert(city.updateApprehension("enc", ComplianceSignal::ImmediateThreat,
                                 EncounterThreat{true,false,17},17));
  assert(r.submitAttackResponse(city,"enc",{"react",{posture}}));
  assert(r.update(17));
  assert(city.updateApprehension("enc",ComplianceSignal::Stationary,false,18));
  assert(!r.update(18));
  assert(r.find("react")->status == ActionStatus::Cancelled);
  assert(city.updateApprehension("enc",ComplianceSignal::ImmediateThreat,
                                 EncounterThreat{true,false,19},19));
  city.tick(20);
  assert(city.apprehensions().at("enc").activeAttack);
  city.tick(21);
  assert(!city.apprehensions().at("enc").activeAttack);
}
