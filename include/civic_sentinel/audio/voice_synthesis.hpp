#pragma once

#include "civic_sentinel/simulation.hpp"
#include <array>
#include <span>

namespace civic_sentinel {

enum class VoiceEffect { Clean, Radio, Loudspeaker, Telephone, BodyCamera };
struct VoiceProfileDefinition {
  std::string id, displayName, licensedVoiceKey;
  double warmth{}, presence{}, tempo{};
};
struct VoiceSynthesisRequest {
  std::span<const float> sourcePcm;
  std::uint32_t sampleRate{};
  std::string targetProfileId, consentReceipt;
  VoiceEffect effect{VoiceEffect::Clean};
};
struct VoiceSynthesisResult {
  std::vector<float> pcm;
  std::uint32_t sampleRate{};
  std::string profileId;
  VoiceEffect effect{VoiceEffect::Clean};
};
struct VoiceAuditRecord {
  std::string profileId, consentReceipt;
  VoiceEffect effect{};
  std::size_t sourceSamples{};
};

struct VoiceBackendCapabilities {
  bool speechToSpeech{true};
  bool streaming{};
  bool supportsEffects{true};
  std::uint32_t maxSampleRate{48000};
};
// Implement this interface to connect a licensed local model, proprietary
// service, or a remote provider. It receives fictional profile keys, never
// unrestricted real-person identity names.
class IVoiceSynthesisBackend {
public:
  virtual ~IVoiceSynthesisBackend() = default;
  virtual std::string backendId() const { return "custom"; }
  virtual VoiceBackendCapabilities capabilities() const { return {}; }
  virtual bool available() const { return true; }
  virtual std::string lastError() const { return {}; }
  virtual std::optional<VoiceSynthesisResult>
  synthesize(const VoiceSynthesisRequest &, const VoiceProfileDefinition &) = 0;
};
class VoiceSynthesisModule {
  IVoiceSynthesisBackend &backend_;
  std::vector<VoiceAuditRecord> audit_;

public:
  explicit VoiceSynthesisModule(IVoiceSynthesisBackend &b) : backend_(b) {}
  static const std::array<VoiceProfileDefinition, 20> &profiles();
  std::optional<VoiceSynthesisResult> synthesize(const VoiceSynthesisRequest &);
  const std::vector<VoiceAuditRecord> &auditTrail() const { return audit_; }
};
} // namespace civic_sentinel
