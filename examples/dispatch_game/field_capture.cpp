#include "civic_sentinel/runtime/officer_sim.hpp"
#include <bit>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace civic_sentinel;
using namespace civic_sentinel::high_risk;

int main(int argc, char **argv) try {
  if constexpr (std::endian::native != std::endian::little)
    throw std::runtime_error(
        "The Godot replay format requires little-endian output");
  if (argc != 3) {
    std::cerr << "field_capture asset-directory output-path\n";
    return 2;
  }
  const std::string root = std::string(argv[1]) + "/";
  InMemoryPersistence memory;
  Simulation city(memory);
  auto check = [](bool ok) {
    if (!ok)
      throw std::runtime_error("Invalid contact or motion");
  };
  check(city.addAgency({"pd", "Metro", Service::Police, {{0, 0}, {100, 100}}}));
  check(city.addOfficer({"A", "pd", "Lee"}));
  StopDirector director(city, "market", "A");
  OfficerSim actor(director,
                   {root + "pab_skeleton.ozz", root + "contact.ozz", ""});
  actor.bindClip("Add_OpenQuestion", root + "respond.ozz", true);
  actor.bindClip("Add_Recall", root + "explain.ozz", true);
  actor.bindClip("Add_ListenNod", root + "listen.ozz", true);
  WorldStimulus input;
  input.layer = Layer::Pedestrian;
  input.additiveWeight = .85f;
  input.face = Point{.25f, 1.65f, 2.f};
  std::ofstream out(argv[2], std::ios::binary);
  out.exceptions(std::ios::failbit | std::ios::badbit);
  check(director.beginPedestrian("guest", 0));
  Tick now = 0;
  for (auto event : {"Approach", "Clear", "Introduced", "Interested", "Yes"})
    check(director.advancePedestrian(event, ++now));
  auto n = actor.tick(0).bone_count;
  out << "ALESF1\n" << n << "\n";
  for (size_t i = 0; i < n; ++i)
    out << actor.jointName(i) << "\n";
  for (auto event : {"Answer", "Detail", "Confirmed"}) {
    auto state = director.current(Layer::Pedestrian);
    check(lookup(state) != nullptr);
    out << lookup(state)->id << "\n";
    float motion = 0;
    auto wrist = actor.joint("RightHand");
    check(wrist >= 0);
    auto previous = actor.tick(0).bone_matrices[wrist];
    for (int frame = 0; frame < 116; ++frame) {
      input.simulationTick = ++now;
      actor.set_stimulus(input);
      auto pose = actor.tick(1.f / 60);
      check(pose.state == state);
      for (int k = 12; k <= 14; ++k)
        motion += std::abs(previous[k] - pose.bone_matrices[wrist][k]);
      previous = pose.bone_matrices[wrist];
      out.write(reinterpret_cast<const char *>(pose.bone_matrices),
                n * sizeof(Matrix));
    }
    std::cout << lookup(state)->id << " wrist travel L1 " << motion << " m\n";
    check(motion > (state == State::LE_PED_LISTEN ? .005f : .1f));
    check(director.advancePedestrian(event, ++now));
  }
  out.close();
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
