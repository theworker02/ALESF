#include "civic_sentinel/voice.hpp"
namespace civic_sentinel {
const std::array<VoiceProfileDefinition, 20> &VoiceSynthesisModule::profiles() {
  static const std::array<VoiceProfileDefinition, 20> p = {
      {{"atlas", "Atlas", "fictional.atlas", .7, .8, 1},
       {"birch", "Birch", "fictional.birch", .4, .5, .9},
       {"cinder", "Cinder", "fictional.cinder", .6, .9, 1.1},
       {"delta", "Delta", "fictional.delta", .5, .7, 1},
       {"ember", "Ember", "fictional.ember", .8, .6, .95},
       {"fable", "Fable", "fictional.fable", .6, .5, 1.05},
       {"glacier", "Glacier", "fictional.glacier", .3, .8, .9},
       {"harbor", "Harbor", "fictional.harbor", .7, .6, 1},
       {"indigo", "Indigo", "fictional.indigo", .5, .9, 1.1},
       {"juniper", "Juniper", "fictional.juniper", .8, .5, .95},
       {"kestrel", "Kestrel", "fictional.kestrel", .4, .7, 1.05},
       {"lumen", "Lumen", "fictional.lumen", .7, .7, 1},
       {"meridian", "Meridian", "fictional.meridian", .5, .6, .9},
       {"nova", "Nova", "fictional.nova", .8, .8, 1.1},
       {"onyx", "Onyx", "fictional.onyx", .3, .9, .95},
       {"prairie", "Prairie", "fictional.prairie", .7, .4, 1},
       {"quartz", "Quartz", "fictional.quartz", .4, .8, 1.05},
       {"rowan", "Rowan", "fictional.rowan", .6, .6, 1},
       {"solace", "Solace", "fictional.solace", .8, .5, .9},
       {"tundra", "Tundra", "fictional.tundra", .3, .7, 1}}};
  return p;
}
std::optional<VoiceSynthesisResult>
VoiceSynthesisModule::synthesize(const VoiceSynthesisRequest &r) {
  if (r.sourcePcm.empty() || r.sampleRate == 0 || r.consentReceipt.empty())
    return std::nullopt;
  const VoiceProfileDefinition *chosen = nullptr;
  for (const auto &p : profiles())
    if (p.id == r.targetProfileId)
      chosen = &p;
  if (!chosen)
    return std::nullopt;
  auto result = backend_.synthesize(r, *chosen);
  if (result)
    audit_.push_back(
        {chosen->id, r.consentReceipt, r.effect, r.sourcePcm.size()});
  return result;
}
} // namespace civic_sentinel
