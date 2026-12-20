# Changelog

## v1.0.0 SDK refresh · snapshot v24

- The [behavior tracker](docs/OFFICER_BEHAVIOR_AUDIT.csv) now covers all 112 audited SDK paths. The Windows release includes motion-enabled and core-only builds. Use the commit-specific source ZIP for this refresh.

- Snapshot v24 adds scene work, investigation follow-up, case proceedings, opt-in custody procedures, movement generations, drafts, memory checkpoints and event cursors. Rebuild all consumers and [update storage and adapters](docs/OFFICER_CONTINUITY.md). The runtime also supports radio interruption and optional arm IK.

- Snapshot v23 connects patrol readiness, dispatch relief, roadside assessment, ticket delivery, pedestrian reservations, mediation, welfare checks, searches and witness communication support. Rebuild consumers and update custom stores using the [integration notes](docs/PATROL_AND_RESPONSE.md).

- Fixed repeated surrender progression and stale action completions. Multistep callbacks must echo the full execution request. Live custody now starts at contact. Trusted hosts can import existing custody stages.
- Snapshot v22 adds dispatch receipt and ETA, explicit medical handoff, exhibit transfers, released custody history and pursuit and threat generations. Rebuild all clients and see the [migration notes](docs/OFFICER_BEHAVIOR_PROGRESS.md).

- Snapshot v21 adds optional traffic court records, payable citation deadlines, required appearances, officer summonses, continuances, hearing testimony and rulings. Rebuild clients and update custom snapshot stores.

- Added a Pab contact pose and three CMU-derived conversation clips, a Godot matrix replay viewer, a capture executable and a body-camera report timing regression.

- Added 25 pedestrian encounter states, independent stop and safety checks, officer-specific closure memory, named IK targets and 17 voiced states. Rebuild clients and store EncounterMemory.closedPedestrianGrounds in custom persistence adapters.

- Added 25 routine stop states, deferred document requests, interactive document review, citation recording, named model-space targets and offline speech integration. Rebuild SDK clients for the updated StopDirector and WorldStimulus layouts.

- Added OfficerSim, embedded ozz 0.16 sampling, additive masking, two-bone and aim IK, offline VITS synthesis, open-mic routing and worker-side pre-rendering. Rebuild binary consumers for the new Speech layout and speak signature.

- Snapshot v20 adds officer layoff history and observer-specific undercover suspicion. Rebuild C++ consumers and update custom serializers. The existing suspension, firing and appeal rules remain separate from staffing changes.
- Added optional OfficerShift skill checks, the high-risk stop catalog and StopDirector, a two-segment IK solver, and playable shift and Windows offline speech examples. Apprehension updates now reject stale ticks.

- Snapshot v19 adds Incident::visit. Rebuild clients and serialize the visit and its statement index. New interviews support scheduled locations, consent, privacy, stress and follow-up. Confidence calculations in recordWitness use the last account per witness. Corrected third-unit dispatch dialogue.

- Snapshot v18 adds Incident::flights. Rebuild C++ clients and include the flight records in custom serializers. Added split foot pursuit, staffing checks, last sightings, chase outcomes and a vehicle_follow --runner example.

- Snapshot v17 embeds active vehicle follows and occupant progress in dispatch incidents. Rebuild SDK clients and serialize the optional Incident::follow field. Added backup arrival checks, controlled stop events and the vehicle_follow example.

- Snapshot v16 stores stolen vehicle descriptions and recipient-specific dispatch alerts. Rebuild C++ clients and update custom serializers. A flagged plate alone now recommends follow-up. Use `startStolenVehicleStop` for an observed plate and description match.

- Snapshot v15 adds in-game fine accounts, receipts, dismissal notices and camera state. Dismissal clears routine traffic results and returns paid credits. Rebuild SDK consumers.
- Added camera sightings, investigation-linked plate watches, officer verification and temporary puzzle access. The dispatch examples include camera_game and refund notices in footage_viewer.

- Added IA pattern suspensions, traffic action records, case reopening and separate decisions to uphold or dismiss. Snapshot v14 links case IDs to archived stops and preserves custody corrections. Rebuild SDK consumers.

- Snapshot v13 archives completed stops and saves IA pattern reviews, playback progress and conclusions. The Windows viewer accepts earlier recordings via --prior. Rebuild consumers.

- Added releaseAndReferFalseStop and independent IA replay in the --stop viewer. Snapshot v12 preserves the source segment key, review notes and release rationale. Rebuild SDK consumers.

- Added roadside supervisor review, personal playback during recording, command transfer and documented release. Snapshot v11 stores both accounts and decision history for the latest stop per driver. The Windows viewer now accepts --stop.

- Drivers can request a higher-ranked supervisor before or after presenting documents. Pending requests retry on tick. Hosts should route units on TrafficSupervisorAssigned and acknowledge arrival.
- Snapshot v10 adds pursuit and automatic recording state, supervisor arrivals and seeded camera audits. The Windows footage viewer accepts --audit. Rebuild all consumers.

- Added complaint intake, abandoned-call reassignment, arrival-report discrepancies, in-contact camera shutdown review, officer force reports and disciplinary appeals. Snapshot v9 stores camera intervals, playback progress and appeal decisions. Personal review is now the default. Legacy automated bribe examples explicitly opt in.

- Added configurable progressive discipline, duty restrictions, case-linked warrant dispatch and officer custody. Snapshot v8 retains administrative decisions, prior sustained counts, suspension deadlines and warrant references.

- Added officer witness reports, supervisor intake, independent Internal Affairs assignments, body-camera evidence markers, a playback adapter and review findings. Snapshot v7 preserves pending reviews and investigator reservations.

- Added business alarms, officer emergency broadcasts, traffic stop diversion and verified false alarms. Added Dallas-inspired ranks, configurable patrol pauses, dialogue styles, misconduct referrals and civilian vehicle identity checks. Rebuild consumers for snapshot v6. Explicitly designate supervisors or use sergeant and above.

- Added confirmed officer-down calls with distinct backup, supervisor and medical slots. Added per-observer conduct reviews and an optional custody entry point. Snapshot v5 stores supervisor eligibility, agency rules and review history.

- Added optional paired police dispatch, officer-requested cover, timed radio checks and partner verification. Snapshot v4 retains checks across reloads. Rebuild C++ consumers against the updated headers.

## 1.0.0 — 2026-12-12

First public SDK release.

- Persistent, knowledge-driven public-safety simulation core.
- Multi-service dispatch, investigations, traffic stops, custody, radio, and controlled apprehension.
- Action runtime, asset-pack registry, voice-backend contract, and game-project integration planning.
- CMake install/export support and a packaged Windows static SDK archive.

## Compatibility

- C++20
- CMake 3.20 or newer
- Windows, Linux, and macOS toolchains supported by the host compiler; this release artifact is built on Windows with MSVC.
