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
  assert(r.reportCompletion("stop", true));
  assert(r.find("stop")->status == ActionStatus::Completed);
}
