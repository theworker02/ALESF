# ALESF: CivicSentinel

<p align="center"><img src="assets/civicsentinel-logo.png" width="180" alt="CivicSentinel logo"></p>

**CivicSentinel** is a portable C++20 framework for believable, autonomous public-safety simulation. It is engine-independent: it has no rendering, physics, navigation, networking, or game-engine dependency.

It models persistent officer memory, dispatch ranking, agencies and mutual aid, investigations with imperfect witnesses, traffic enforcement, personality-driven response plans, non-lethal custody flow, adaptive incident severity, emergency coordination, and finite unit availability.

## System map

```mermaid
flowchart LR
  W[Host world / player input] --> P[Perception & knowledge]
  P --> S[Simulation core]
  S --> D[Dispatch · investigations · radio · custody]
  D --> R[Action runtime]
  R --> A[Engine adapter]
  A --> E[Unreal · Unity · Godot · custom engine]
  E -->|completion / failure| R
  R -->|outcomes| S
```

This split is deliberate: CivicSentinel owns the institutional simulation and execution lifecycle; the game engine owns transforms, physics, rendering, and media playback.

## Perception and roadside encounters

`assessDetection()` turns host-provided visibility, noise, proximity, restricted-area, prior-suspicion, and immediate-threat signals into a transparent suspicion level and engine-neutral `AnimationCue`. Cues such as `ApproachVehicle`, `RequestDocuments`, `RadioSupervisor`, and `EmergencyResponse` are semantic hooks—not animation assets—so each host chooses its own original presentation.

`TrafficStop` supports a document request, presentation/refusal/invalid-document outcome, and escalation to the most experienced available agency officer through `requestSupervisor()`. Emergency response is deliberately an explicit host signal (`hostileAct`); the framework does not model or prescribe real-world use-of-force tactics.

`assessTrafficViolation()` accepts a host-provided vehicle observation and returns an explainable stop decision plus clip-mapping cues: mobile-data-terminal use, plate lookup, vehicle following, stop positioning, and emergency-light activation. `checkPlate()` operates exclusively on game-provided plate state; it never accesses real records.

## Build

```powershell
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

## Install or consume as a CMake package

```powershell
cmake -S . -B build-release -DBUILD_TESTING=OFF
cmake --build build-release --config Release
cmake --install build-release --config Release --prefix .\install
```

Projects can then use `find_package(CivicSentinel CONFIG REQUIRED)` and link `CivicSentinel::civic_sentinel`. A distributable SDK archive is generated with `cpack -C Release` from the configured build directory.

## Design

The host application supplies positions, travel/pathfinding, dialogue, visuals, networking, and durable world saves. `IPersistence` is the durable-memory boundary: implement it with your save system, SQLite, or a server database. `InMemoryPersistence` is included for tests/prototypes only.

`Simulation::dispatch()` returns explainable assignments based on severity, distance, experience, service requirements, jurisdiction, and voluntary mutual aid. `planResponse()` exposes de-escalation, containment, negotiation, and medical-support preferences instead of hard-coding outcomes.

This is a fictional simulation library, not real-world policing, surveillance, or tactical guidance.

## Middleware layers

The SDK now includes a semantic action runtime and portable asset registry. Action sequences coordinate animation, locomotion, dialogue, vehicle, and interaction work through a host execution adapter. Asset packs validate versioned metadata, meter units, and a right-handed Y-up coordinate convention for character, vehicle, animation, audio, dialogue, equipment, and navigation assets. File decoding and playback remain optional backend or engine-adapter responsibilities.

## Existing game integration

`ProjectIntegration::plan(projectRoot)` inspects an existing game project without changing it. It detects Unreal projects through `.uproject`, Unity projects through their `Assets` and `ProjectSettings` directories, and Godot projects through `project.godot`. It returns the exact install/configuration steps for the relevant bridge. Applying those steps requires an application-provided `IIntegrationWriter`, so automatic routing never becomes an unreviewed edit to a production game.

## Systemic simulation foundation

The core now supports knowledge-driven behavior rather than global player awareness. A `KnowledgeRecord` belongs to a specific officer, expires, and loses confidence over simulated time. `assessThreat()` maps only that observer's current knowledge to configurable `Suspicion`, `ReasonableSuspicion`, `ProbableCause`, or `Confirmed` thresholds. Knowledge can conflict or remain unshared by simply recording separate claims for each observer.

`Policy` provides fictional, configuration-owned thresholds; the library does not hard-code any country's law. `SimulationLod` supplies deterministic update cadence for full, reduced, abstract, and statistical simulation tiers. A decision trace records knowledge acquisition so hosts can expose explainable inspector and replay views.

## Integration backbone

`SimulationEvent` is a typed callback stream for significant state changes. `SimulationSnapshot` is a versioned, plain-C++ save/replication boundary containing core simulation state; applications choose their own JSON, binary, database, networking, and migration adapters. Snapshot restore rejects unsupported versions and invalid core references.

## Radio and controlled apprehension

`transmitRadio()` records structured, channelled traffic and propagates a claim only to the named recipient when the host-provided signal quality is sufficient. Radio history persists in snapshots; audio, subtitles, voice performance, and radio effects are host presentation adapters.

`HighRiskEncounter` models locating, commands, compliance assessment, controlled exit, restraint, and resolution. `updateApprehension()` treats cooperation, resistance, offense severity, and immediate danger as independent input. A surrender follows the controlled-exit/restraint path; defensive-lethal response is available only when the host signals an immediate danger.

## Playable operations foundation

`IdentityProfile` separates actual agency affiliation, presented affiliation, valid credentials, and undercover authorization. `EmergencyVehicle` has persistent ownership, assignment, equipment condition, emergency controls, and inventory. `setEmergencyLights()` and `setSiren()` validate actual authorization; a presented uniform or claimed identity alone does not grant access. `recognize()` and `evaluateCompliance()` use fictional balancing inputs for individual perception and voluntary compliance.

## SDK modules

| Header | Purpose |
| --- | --- |
| `simulation.hpp` | Dispatch, agencies, memory, investigations, custody, radio, apprehension, vehicles, and identities. |
| `runtime.hpp` | Engine-neutral action sequencing, resource reservation, completion, failure, and cancellation. |
| `assets.hpp` | Portable versioned asset manifests and semantic animation/audio/vehicle keys. |
| `voice.hpp` | Consent-gated fictional voice-profile routing to a developer-provided synthesis backend. |
| `integration.hpp` | Read-only Unreal, Unity, and Godot project detection plus explicit install plans. |

## Engine adoption

The library core is portable C++20. `ProjectIntegration::plan()` recognizes Unreal `.uproject` files, Unity `Assets` and `ProjectSettings` directories, and Godot `project.godot` files. It returns a reviewable plan rather than silently modifying a game. An application-owned `IIntegrationWriter` is required to apply the plan, preserving developer control over production projects.

The included visual overview is available at [docs/index.html](docs/index.html). It is static and GitHub Pages-ready: publish the `docs/` directory from the repository’s Pages settings when you want a public site.

## Verification and release standards

Run `ctest --test-dir build -C Debug --output-on-failure` after any change. Current test coverage includes simulation decisions, persistent snapshots, playable operations, action execution, asset validation, synthesis-backend contracts, and game-project integration detection. Before a production release, add your selected engine bridge, licensed asset pack, durable persistence implementation, and any approved voice backend.

## Security and content boundaries

No component accesses real law-enforcement systems, vehicle registries, or identity databases. Voice rendering requires an explicit consent receipt and a developer-provided licensed backend. Project integration never performs unreviewed writes. These boundaries are deliberate: the SDK is designed for fictional, accountable simulation.
