#include "civic_sentinel/assets.hpp"
#include <cassert>
using namespace civic_sentinel;
int main() {
  AssetRegistry r;
  assert(r.load(
      {1,
       "core",
       "meters",
       "right-handed-y-up",
       {{"officer.approach", AssetKind::Animation, "a.glb", "humanoid", {}}}}));
  assert(r.find("officer.approach")->kind == AssetKind::Animation);
  assert(!r.load({1, "bad", "feet", "right-handed-y-up", {}}));
}
