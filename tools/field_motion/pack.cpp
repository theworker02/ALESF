// Offline bridge built against ozz 0.16. Use trusted local archives only.
#include <fstream>
#include <iomanip>
#include <iostream>
#include <ozz/animation/offline/animation_builder.h>
#include <ozz/animation/offline/raw_animation.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/io/archive.h>
#include <ozz/base/io/stream.h>
#include <ozz/base/maths/soa_transform.h>
namespace offline = ozz::animation::offline;
float lane(ozz::math::SimdFloat4 v, int i) {
  float f[4];
  ozz::math::StorePtrU(v, f);
  return f[i % 4];
}
int main(int argc, char **argv) {
  if (argc != 3 && argc != 4)
    return 1;
  ozz::io::File input(argv[1], "rb");
  if (!input.opened())
    return 2;
  ozz::io::IArchive archive(&input);
  ozz::animation::Skeleton sk;
  if (!archive.TestTag<ozz::animation::Skeleton>())
    return 3;
  archive >> sk;
  if (argc == 3) {
    std::ofstream out(argv[2]);
    out << std::setprecision(9);
    for (int i = 0; i < sk.num_joints(); ++i) {
      auto &t = sk.joint_rest_poses()[i / 4];
      out << sk.joint_names()[i] << " " << sk.joint_parents()[i];
      for (auto v : {t.translation.x, t.translation.y, t.translation.z,
                     t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w})
        out << " " << lane(v, i);
      out << "\n";
    }
    return out.good() ? 0 : 4;
  }
  std::ifstream poses(argv[2]);
  int frames;
  if (!(poses >> frames) || frames < 2 || frames > 3600)
    return 5;
  offline::RawAnimation raw;
  raw.duration = (frames - 1) / 60.f;
  raw.tracks.resize(sk.num_joints());
  for (int f = 0; f < frames; f++) {
    for (auto &track : raw.tracks) {
      float x, y, z, qx, qy, qz, qw;
      if (!(poses >> x >> y >> z >> qx >> qy >> qz >> qw))
        return 6;
      track.translations.push_back({f / 60.f, {x, y, z}});
      track.rotations.push_back({f / 60.f, {qx, qy, qz, qw}});
    }
  }
  auto clip = offline::AnimationBuilder{}(raw);
  if (!clip)
    return 7;
  ozz::io::File dst(argv[3], "wb");
  if (!dst.opened())
    return 8;
  ozz::io::OArchive output(&dst);
  output << *clip;
  return 0;
}
