# Officer motion and offline speech

Link `CivicSentinel::civic_sentinel` with C++20. Source builds include the runtime subset of [ozz-animation 0.16.0](https://github.com/guillaumeblanc/ozz-animation/tree/0.16.0) at 6cbdc790123aa4731d82e255df187b3a8a808256. Its MIT notice ships under third_party/ozz and installs under share/licenses/ozz. No network fetch occurs during CMake configuration. Set `-DALESF_WITH_OZZ=OFF` to omit OfficerSim and keep StopDirector, solveArm and speech providers. Avoid linking a second ozz copy with conflicting symbols.

## Frame contract

```cpp
#include <civic_sentinel/runtime/officer_sim.hpp>
using namespace civic_sentinel::high_risk;
// director is an existing StopDirector that outlives this actor.
Rig rig{"patrol.ozz", "walk.ozz", "upper_additive.ozz"};
OfficerSim actor(director, rig);
WorldStimulus input;
input.layer = Layer::Assessment;
input.tension = .65f;
input.additiveWeight = .6f;
input.hands = Point{0, 1.2f, 3};
actor.set_stimulus(input);
auto frame = actor.tick(1.f / 60);
```

The host supplies trusted ozz archives exported for exactly the same skeleton and joint order. Type and track count checks do not protect against malformed archives. Defaults match the Pab sample names. Set Rig chain names, unit hinge axes, elbow and knee pole vectors, yaw axis, head/eye forward and up axes for your own skeleton. Optional eye joints must share the head's local aim convention. Calibrate on a real character before shipping.

- Bind additional clips via `actor.bindClip(key, path, isAdditive)` during loading. Keys match Behavior.animation.base and additive on the selected director layer. Missing keys use the default rig tracks. An empty additive path disables that fallback. Clip switches restart sampling. Additive clips must contain deltas. The mask covers the upper joint and descendants.
- Tick takes seconds. A signal is an edge consumed once per submitted stimulus. Use director.enter or observe for explicit catalog transitions. Set transmitting for an independent coordination layer. Scheduled radio lines also drive the left mic from keying until the end of playback. Mic priority overrides eye-level and crossed flashlight targets. Tension at or above beltThreshold engages the right belt target. Gaze uses hands, waistband, then face.
- Supply all points in skeleton model units after converting world targets into model space. Use signed bladeDegrees of zero or magnitude 30–45. Provide leftPlant and rightPlant from terrain contacts each tick while planted. Clear optional targets to release IK. The host handles ground queries, grip orientation, visibility and root movement.
- Read bone_count contiguous column-major 4x4 float matrices from bone_matrices (model) or local_matrices (parent-relative). Map with jointName and joint. Apply host coordinate conversion and inverse binds as appropriate. All output pointers are borrowed until the next tick or actor destruction. Copy PCM and subtitles before handing off to an asynchronous mixer.

## Speech and timing

[The executable example](../examples/dispatch_game/motion_voice.cpp) uses [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx/releases/tag/v2.0.4) via its C API. Load sherpaVoice once per serial worker. The provider uses CPU VITS, speaker zero and a pronunciation lexicon. Use a licensed compatible [model bundle](https://k2-fsa.github.io/sherpa/onnx/tts/pretrained_models/vits.html). The SDK excludes third-party voice models, speech DLLs and sample rigs. Review model and dataset rights separately.

Run preRender with immutable slot values on a worker. Poll its future in a real game. On the simulation thread call director.speak with identical arguments, the one-shot rendered provider and the current elapsed milliseconds since actor creation. Discard obsolete results. Stress increases rate up to 1.35x and pitch by up to 1.5 semitones. Linear pitch resampling compensates duration through VITS speed and can alter timbre. Model generation can vary between runs. Cache approved PCM for exact replay.

Use queueCover before moving a qualifying request into submitSpeech. Delivery remains an explicit simulation event. Schedule only one pending utterance per actor. Check the return value for stale or overlapping lines. Tick emits audio once on crossing startsMs. Local lines use mono float PCM. Radio lines use a first-order 300 Hz high-pass and 3400 Hz low-pass, peak compression, saturation, static, edge clicks and a 40 ms squelch tone. For open mic pass false, true after nowMs in speak. Route pcm_samples to radio and dry_local to the spatial bus, respecting each sample count. The host controls playback and position. Keep director and actor calls serialized.

## Reproduce the installed consumer test

Use an x64 MSVC developer shell and Ninja. The tested SDK was sherpa-onnx v2.0.4 win-x64 shared MD Release with matching c-api.h under include/sherpa-onnx/c-api and DLLs and import libraries under lib. The example stages matching Windows DLLs beside the executable to avoid conflicts with system ONNX Runtime. Set paths below for the ozz 0.16 Pab media and a compatible VITS model with adjacent tokens.txt and lexicon.txt. Testing used en_US-lessac-medium with the sherpa English lexicon.

```sh
cmake -S . -B build/core -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/core
ctest --test-dir build/core --output-on-failure
cmake --install build/core --prefix build/sdk
cmake -S examples/dispatch_game -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/project/build/sdk -DALESF_SHERPA_ROOT=C:/deps/sherpa -DALESF_OZZ_MEDIA=C:/deps/ozz/media/bin -DALESF_VITS_MODEL=C:/voices/voice.onnx
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

The optional motion_voice_cpu test checks additive sampling, hand priority, gaze, foot IK, posture transitions, off-thread synthesis, wrong-stress rejection, timing and both output buses. It does not evaluate the artistic quality of a rig or the intelligibility of speech in an engine.
