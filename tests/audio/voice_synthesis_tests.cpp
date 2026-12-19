#include "civic_sentinel/voice.hpp"
#include <cassert>
using namespace civic_sentinel;
class Backend final : public IVoiceSynthesisBackend {
public:
  std::optional<VoiceSynthesisResult>
  synthesize(const VoiceSynthesisRequest &r,
             const VoiceProfileDefinition &p) override {
    return VoiceSynthesisResult{
        std::vector<float>(r.sourcePcm.begin(), r.sourcePcm.end()),
        r.sampleRate, p.id, r.effect};
  }
};
int main() {
  Backend b;
  VoiceSynthesisModule v(b);
  std::array<float, 3> pcm{.1f, .2f, .3f};
  assert(VoiceSynthesisModule::profiles().size() == 20);
  assert(!v.synthesize({pcm, 48000, "atlas", "", VoiceEffect::Radio}));
  auto x =
      v.synthesize({pcm, 48000, "atlas", "consent:demo", VoiceEffect::Radio});
  assert(x && x->profileId == "atlas" && v.auditTrail().size() == 1);
}
