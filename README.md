# ALESF: CivicSentinel

**CivicSentinel** is a portable C++20 framework for believable, autonomous public-safety simulation. It is engine-independent: it has no rendering, physics, navigation, networking, or game-engine dependency.

It models persistent officer memory, dispatch ranking, agencies and mutual aid, investigations with imperfect witnesses, traffic enforcement, personality-driven response plans, non-lethal custody flow, adaptive incident severity, emergency coordination, and finite unit availability.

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
