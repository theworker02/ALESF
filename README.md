# ALESF: CivicSentinel

[Officer behavior progress](docs/OFFICER_BEHAVIOR_PROGRESS.md) now covers SDK paths for all 112 audited items. The [v24 integration guide](docs/OFFICER_CONTINUITY.md) explains scene coordination, investigation follow-up, custody, courts and interrupted actions. The [CSV tracker](docs/OFFICER_BEHAVIOR_AUDIT.csv) preserves the baseline and links each new row to source and tests. Host-game verification remains separate.

[Traffic court](docs/TRAFFIC_COURT.md) connects roadside tickets and court summonses to calendars, officer testimony, payments, hearings and dismissals. Run `bin/traffic_court.exe` to try the three routes.

[Field motion playback](docs/FIELD_MOTION.md) includes three conversation layers retargeted from recorded movement, a Godot rig viewer and a timestamped departure regression test.

[Pedestrian encounters](docs/PEDESTRIAN_STOPS.md) adds 25 behaviors for voluntary interviews, investigative stops and protective checks. Individual officer knowledge, safety grounds and explicit release govern each interaction.

[Routine traffic stops](docs/ROUTINE_STOPS.md) adds 25 event-driven behaviors for approach selection, driver communication, document handling, warnings, citations and safe reentry. The same officer runtime drives skeletal poses, IK and offline voice.

[Officer motion and offline speech](docs/MOTION_VOICE.md) covers the C++20 frame API, embedded ozz runtime, optional sherpa-onnx CPU provider, audio routing and integration test. Use the [authoring instructions](docs/BEHAVIOR_AUTHORING.md) for new catalog entries.

Play an officer shift with `bin\officer_shift.exe` or use `--untimed`. See the [integration guide](docs/OFFICER_DUTY.md) for player checks, staffing changes, radio delivery, speech and arm IK. The [Domain 3 catalog](docs/HIGH_RISK_CATALOG.md) contains 25 high-risk vehicle stop behaviors with five reaction branches each.

Run `bin\witness_visit.exe` for a [witness follow-up](docs/WITNESS_VISITS.md) that starts at a crash scene, continues at home and ends with a revised account at the station.

Run `bin\vehicle_follow.exe --runner` to see [a split response](docs/CITY_CAMERAS.md#when-an-occupant-runs). One officer pursues a fleeing passenger while two remain at the vehicle and continue the exit sequence.

[Follow a verified stolen vehicle and request backup](docs/CITY_CAMERAS.md#follow-and-controlled-stop). Run `bin\vehicle_follow.exe` to see the driver and two passengers receive separate exit orders after backup arrives.

[Stolen vehicle dispatch](docs/CITY_CAMERAS.md#stolen-vehicle-dispatch) sends nearby patrols a plate and description. Try `bin\stolen_vehicle.exe` in the Windows SDK. Enter `TQ-481 Danton Courier red`, then `TQ-481 Danton Courier blue` to see how a color mismatch changes the outcome.

Dismissals now [notify the driver, return paid credits and clear routine records](docs/CIVILIAN_RELIEF.md). The [city camera network](docs/CITY_CAMERAS.md) includes plate alerts, officer verification and a playable, fictional camera puzzle. Run `bin\camera_game.exe` from the Windows SDK in a terminal.

After a documented pattern of false stops, [IA command can suspend an officer and investigators can reopen linked cases](docs/INTERNAL_AFFAIRS.md#suspension-and-case-correction). An authorized reviewer rules separately on each citation or arrest.

After Internal Affairs corroborates a false traffic-stop report, the investigator can [review the officer’s earlier stops](docs/INTERNAL_AFFAIRS.md#reviewing-earlier-stops) and replay retained camera segments. The Windows viewer accepts repeatable `--prior` arguments in `--stop` mode.

Supervisors who suspect an officer knowingly gave false grounds for a stop can [release the driver and refer the evidence to Internal Affairs](docs/INTERNAL_AFFAIRS.md#false-grounds-for-a-stop). The Windows viewer demonstrates both reviews with `footage_viewer.exe clip.rgba --stop`.

Drivers can [request a higher-ranked supervisor](docs/PANIC.md#driver-requests) at any point during a stop. The supervisor can [hear both sides and review the original camera segment](docs/PANIC.md#roadside-review) before taking command or releasing the driver. [Automatic body cameras and random reviews](docs/INTERNAL_AFFAIRS.md#automatic-recording-and-random-review) connect these encounters to evidence playback and Internal Affairs.

<p align="center"><img src="assets/civicsentinel-logo.png" width="180" alt="CivicSentinel logo"></p>

**CivicSentinel** is a portable C++20 framework for believable, autonomous public-safety simulation. It is engine-independent: it has no rendering, physics, navigation, networking, or game-engine dependency.

It models persistent officer memory, dispatch ranking, agencies and mutual aid, investigations with imperfect witnesses, traffic enforcement, personality-driven response plans, non-lethal custody flow, adaptive incident severity, emergency coordination, and finite unit availability.

## Try a response that goes wrong

The [complaint and appeal guide](docs/INTERNAL_AFFAIRS.md) covers civilian complaints, force reports, dispatch discrepancies and personal footage review. The [Windows viewer](examples/dispatch_game/footage_viewer.cpp) displays a supplied RGBA clip through the assigned investigator's access checks.

The [discipline example](examples/dispatch_game/discipline.cpp) follows three sustained findings through suspension, demotion and termination. A separate court order starts an arrest, transport and booking. See the [discipline and custody contract](docs/INTERNAL_AFFAIRS.md#discipline-and-custody).

Run [internal_affairs](examples/dispatch_game/internal_affairs.cpp) to follow a witnessed bribe from a traffic stop to supervisor intake, two body-camera reviews and a recorded finding. See [witness reporting and camera integration](docs/INTERNAL_AFFAIRS.md) for the simulation and playback APIs.

The [panic_response example](examples/dispatch_game/panic.cpp) follows a routine traffic stop interrupted by a restaurant alarm. The responder presses a distress button, dispatch sends backup, and a sergeant questions a claimed police identity. See the [panic and personnel guide](docs/PANIC.md) for event contracts and policy defaults.

Run [emergency_response](examples/dispatch_game/emergency.cpp) to see a noise complaint, an independent officer medical emergency and a competing collision. The [response guide](docs/RESPONSE.md#officer-down-and-competing-calls) explains supervisor staffing, evidence checks and agency custody rules.

In the [officer safety example](examples/dispatch_game/safety.cpp), interference swallows a patrol officer's check-in. Dispatch retries, sends a second unit and waits for confirmation before closing the call. Enable paired dispatch or timed checks per incident in the [response guide](docs/RESPONSE.md#officer-safety).

An officer responding to a robbery hits a tree. Dispatch sends another officer to the bank and routes a tow truck to the collision. Injuries can draw an ambulance from the same pool used by other calls. If no crew can reach the scene, the service request stays open.

The [standalone C++20 example](examples/dispatch_game/main.cpp) works with an installed SDK or an embedded source checkout. The [integration guide](docs/RESPONSE.md) covers movement events, route closures, service availability, save migration and recovery.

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
| `core/simulation.hpp` | Dispatch, agencies, memory, investigations, custody, radio, apprehension, vehicles, and identities. |
| `runtime/action_runtime.hpp` | Engine-neutral action sequencing, resource reservation, completion, failure, and cancellation. |
| `assets/asset_registry.hpp` | Portable versioned asset manifests and semantic animation/audio/vehicle keys. |
| `audio/voice_synthesis.hpp` | Consent-gated fictional voice-profile routing to a developer-provided synthesis backend. |
| `integration/project_integration.hpp` | Read-only Unreal, Unity, and Godot project detection plus explicit install plans. |
| `composition/profiles.hpp` | Reusable arcade, simulation, and systemic configuration presets. |
| `composition/scenarios.hpp` | Portable starter scenarios for open-world, stealth, and public-safety games. |
| `policy/encounter_governance.hpp` | Configurable de-escalation, intervention, medical-aid, and review obligations. |

## Composition and game-style templates

`ProfileCatalog` and `ScenarioLibrary` add a composition layer above the core API. They let a project start from a suitable fiction-oriented profile without sacrificing control: all returned policies and scenarios can be inspected, modified, or replaced before loading. See [the composition guide](docs/COMPOSITION.md) and build the `civic_sentinel_scenario_runner` example with `-DCIVIC_SENTINEL_BUILD_EXAMPLES=ON`.

## Safety-oriented pursuit defaults

The core does not authorize defensive fire from offense severity, noncompliance, resistance, fleeing, or a generic danger report. A host must explicitly report that an officer was attacked. Pursuit planning favors tracking, containment, and supervision; spike strips are not chosen on every pursuit, and tire targeting is disabled by default. These are high-level fictional simulation choices, not real-world tactical guidance.

Fictional agency vehicles may also opt into a semantic grappler capability. Its persistent session model tracks attachment, a controlled-exit request, release, and a foot-pursuit handoff; the host engine owns all vehicle physics, interaction, animation, and player input.

The domain-organized public layout, dependency direction, and migration compatibility guarantee are documented in [SDK architecture](docs/ARCHITECTURE.md). Legacy flat include paths remain available for v1.x integrations.

For a layer-by-layer rollout into a custom engine, Unreal, Unity, Godot, or a headless service, see the [adoption guide](docs/ADOPTION.md).

## Policy and accountability foundation

The `policy` domain models high-level, configurable governance obligations: preserving life, seeking voluntary compliance where a host reports that it is feasible, intervention on a reported policy violation, medical-aid requests, and incident review. It returns explainable decisions and durable review records—not tactical instructions. [Policy foundations](docs/POLICY_FOUNDATIONS.md) documents the public design references and important limits.

## Engine adoption

The library core is portable C++20. `ProjectIntegration::plan()` recognizes Unreal `.uproject` files, Unity `Assets` and `ProjectSettings` directories, and Godot `project.godot` files. It returns a reviewable plan rather than silently modifying a game. An application-owned `IIntegrationWriter` is required to apply the plan, preserving developer control over production projects.

The included visual overview is available at [docs/index.html](docs/index.html). It is static and GitHub Pages-ready: publish the `docs/` directory from the repository’s Pages settings when you want a public site.

## Verification and release standards

Run `ctest --test-dir build -C Debug --output-on-failure` after any change. Current test coverage includes simulation decisions, persistent snapshots, playable operations, action execution, asset validation, synthesis-backend contracts, and game-project integration detection. Before a production release, add your selected engine bridge, licensed asset pack, durable persistence implementation, and any approved voice backend.

## Security and content boundaries

No component accesses real law-enforcement systems, vehicle registries, or identity databases. Voice rendering requires an explicit consent receipt and a developer-provided licensed backend. Project integration never performs unreviewed writes. These boundaries are deliberate: the SDK is designed for fictional, accountable simulation.
