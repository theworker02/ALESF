#pragma once
#include "civic_sentinel/runtime/stop_director.hpp"
#include <filesystem>
#include <memory>
#include <sherpa-onnx/c-api/c-api.h>
#include <stdexcept>
namespace civic_sentinel::high_risk {
// Invoke serially on the host speech worker. The returned callback owns its CPU
// session.
inline SpeechProvider sherpaVoice(const std::string &model,
                                  const std::string &tokens,
                                  const std::string &lexicon) {
  for (auto path : {&model, &tokens, &lexicon})
    if (!std::filesystem::is_regular_file(*path))
      throw std::invalid_argument("Missing VITS file " + *path);
  SherpaOnnxOfflineTtsConfig config{};
  auto &v = config.model.vits;
  v.model = model.c_str();
  v.tokens = tokens.c_str();
  v.lexicon = lexicon.c_str();
  v.noise_scale = .667f;
  v.noise_scale_w = .8f;
  v.length_scale = 1;
  config.model.num_threads = 2;
  config.model.provider = "cpu";
  config.max_num_sentences = 2;
  config.silence_scale = .2f;
  std::shared_ptr<const SherpaOnnxOfflineTts> tts(
      SherpaOnnxCreateOfflineTts(&config), SherpaOnnxDestroyOfflineTts);
  if (!tts)
    throw std::runtime_error("Cannot initialize sherpa-onnx VITS");
  return [tts](std::string_view text, Voice voice,
               unsigned rate) -> std::vector<float> {
    if (text.empty() || text.size() > 4096 || text.find('\0') != text.npos ||
        rate < 8000 || rate > 96000 ||
        !(voice.rate >= .85 && voice.rate <= 1.35 &&
          std::abs(voice.semitones) <= 12))
      return {};
    const double pitch = std::exp2(voice.semitones / 12);
    SherpaOnnxGenerationConfig gen{};
    gen.speed = float(voice.rate / pitch);
    gen.silence_scale = .2f;
    auto destroy = SherpaOnnxDestroyOfflineTtsGeneratedAudio;
    std::unique_ptr<const SherpaOnnxGeneratedAudio, decltype(destroy)> audio(
        SherpaOnnxOfflineTtsGenerateWithConfig(
            tts.get(), std::string(text).c_str(), &gen, nullptr, nullptr),
        destroy);
    if (!audio || !audio->samples || audio->n <= 0 || audio->sample_rate <= 0)
      return {};
    const double step = pitch * audio->sample_rate / rate;
    if (audio->n / step > 60 * rate)
      return {};
    std::vector<float> pcm(size_t(audio->n / step));
    for (size_t i = 0; i < pcm.size(); ++i) {
      double pos = i * step;
      int j = int(pos);
      pcm[i] = std::lerp(audio->samples[j],
                         audio->samples[std::min(j + 1, audio->n - 1)],
                         float(pos - j));
    }
    return pcm;
  };
}
} // namespace civic_sentinel::high_risk
