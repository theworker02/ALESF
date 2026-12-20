# Officer behavior integration · snapshot v24

The [tracker](OFFICER_BEHAVIOR_AUDIT.csv) maps 61 additional paths to source and regression tests. The [public C++ contract](../include/civic_sentinel/core/simulation.hpp) uses game ticks and stable host entity IDs. Execute mutations on the simulation thread. Copy events to a queue in the callback and process commands after the current operation returns. Callbacks must not mutate the simulation or its subscriptions.

## Running a call

1. Report the incident and run `dispatch`. Honor offer deadlines. An accepted route belongs to a particular officer. Use the current `movementGeneration` for travel callbacks and `ActionRuntime::submitTravel` for guarded animation or movement work.
2. Pass a corrected location to `correctLocation`. The en-route unit must read back the current revision and position before arrival. `linkDuplicate` links verified overlapping ordinary reports while retaining separate IDs. Pass false to split them. A revised secondary report gets independent triage.
3. On route failure call `movementFailed`. Echo the generation. A blocked route allows the configured retry count up to eight. After a replan set `TravelUpdate::generation` even on success. Lost targets, injury or exhausted retries take the responder out of service. Run dispatch again for replacement. Only call `restoreMobility` after host confirmation. Vehicle follows and active foot pursuit cases use their existing controllers.
4. Feed actual arrival to `updateTravel`. Use `assessNoise` with current observations, `separateParty` for individual assessment and `reportProperty` for unverified ownership claims. An independent danger report prevents false-alarm cancellation.
5. Confirm aid capability and access before `startAid`. Echo the returned attempt number to `finishAid`. Lost access records interruption. EMS must separately arrive and accept care. Fire leadership publishes the access route for host traffic control. Query `pathRestricted` before moving along a marked path. The host authenticates the service ID that clears a restriction.
6. Record entries and exits through `logAccess`. Assign posts using `staffPost`. Register each evacuation location as pending before reporting its result. Inaccessible and transport-needed locations block closure. The host supplies actual transport. A downed guard leaves the path restricted until a replacement arrives and accepts.
7. Use `connectNegotiator` with the previous channel number, initially zero. A disconnect discards the draft and preserves confirmed commitments. The successor reads these from the authorized incident record. Resolve dialogue explicitly before closing the incident.

[Scene tests](../tests/core/scene_work_tests.cpp) · [Service tests](../tests/core/service_tests.cpp) · [Recovery tests](../tests/core/recovery_tests.cpp)

## Duty and contact

- `swapLegs` needs confirmed checkpoint origins and valid directed links. Pass current street closures to the host graph. `directions` returns a next point from the first reachable destination. It requires no visitor ID. Public meetings record concerns without creating a suspect. Do not put personal details in anonymous free text.
- `requestRest` blocks optional beat routing until approved rest is credited. Run `updateStress` during rest before advancing past break end. Stored stress sets a floor for dialogue stress. Use that same effective value when pre-rendering. `setConditions` takes visibility, daylight and a travel multiplier. Supply an unadjusted ETA to avoid compounding a previous delay.
- Call `reconcileKit` with the full returned set before sign-out. A reported discrepancy blocks sign-out until reconciled. Existing hosts that skip reconciliation retain their previous behavior.
- `fileTrafficReport` reconciles an archive's warning and individual case IDs. Returned items are host observations. `exchangeCollision` exposes only other vehicle IDs after permission and party checks.
- `writeDraft` checkpoints text. Dispatch pauses the draft. Use `submitPaperwork` so runtime cancellation releases equipment. After the call use `resumeDraft`. A closed source incident archives the draft. The next draft preserves its predecessor in officer history.

## Investigations and court

Use `scheduleCallback` with a safe time window. Validate the current callback state and consent immediately before contacting anyone. A withdrawal invalidates pending outreach. `suggestedMedium` is an advisory preference. The current visit's request takes precedence.

Use `deferWitness` for a private follow-up. `requestClarification` targets a statement index. A correction links to its predecessor. Explicit readback modes include assisted confirmation and decline. Pause a role change with `PermissionPending`. Only the trusted host may grant the subject interview. Refusal closes the visit. Timeline comparisons assume observations refer to the same event. Shared source IDs count once.

Canvass rounds schedule witness visits. Case manifests refer to exhibit IDs and use the lead offer and acceptance flow. Track deadlines through `tick`. A restricted investigator loses the lead. The host must filter the full case record separately. A preservation request blocks inquiry completion pending a clip or a reason for absence. Existing frame presentation checks still govern playback. Conflicting property claims block exhibit return.

General case counts resolve independently. Final disposition waits for outstanding visits and leads. Reopening creates a linked case for a new evidence key and preserves the old finding. Nontraffic appearances have distinct issue, service and attendance steps. Report attendance at the scheduled tick. Officers are reserved for that tick. Playback confirmation for testimony is a host assertion against an existing recording. Traffic court and Internal Affairs retain their existing procedures.

[Follow-up tests](../tests/core/follow_up_tests.cpp) · [Inquiry tests](../tests/core/inquiry_tests.cpp) · [Proceedings tests](../tests/core/proceedings_tests.cpp)

## Custody

Opt in at contact with `explainGrounds` on an assigned on-scene officer. An explanation does not imply understanding. A pending proposal blocks surrender. Handovers preserve terms and previous owners. Supply actual application, fit and welfare confirmation to `verifyRestraint`. A failed check returns false and emits an adjustment request.

Use agency search revisions and scope lists before inventory. Record the exact receipt count even if unsigned. Set compatible seat IDs on each emergency vehicle. An occupied seat cannot be reused until release, interruption or booking. After disruption, retain the current owner until an explicit handoff and confirm boarding again. Use `checkDetainee` to record actual welfare responses. Missing responses trigger a medical request. A full facility cannot accept booking. Release reconciles personal effects and leaves evidence held. Supervisor reports accept a recording reference or a missing-footage explanation.

[Custody tests](../tests/core/custody_tests.cpp)

## Persistence and presentation

Rebuild all consumers and extend custom serializers for new nested records on officers, responses, incidents, investigations, referrals, exhibits, custody records, policies, vehicles and archived stops. Include sequence cursors and optional encounter checkpoints. Default new fields when decoding older records. Snapshots are trusted server data. No disk codec or network transport is implied.

- Implement `IPersistence::checkpoint` for exact memory rollback. The in-memory adapter supplies a complete copy. A legacy provider uses a timestamp cutoff and cannot disambiguate same-tick edits. Restoration isolates the simulation view and leaves external history intact.
- Enable bounded event retention with `retainEvents`. Authorize each event with the replay predicate. Advance to the returned cursor even for filtered events. On a gap or restoration, fetch a fresh authorized snapshot. Keep subscriptions and live connections outside saved state.
- Drive `advanceThrough` with the last processed tick and a maximum number of ticks per call. Retain the returned cursor for the next frame. This limits ticks, not the work inside one tick.
- Recreate runtime adapters after load. `resumePedestrian` restores valid conversation cues and identity context. Safety checks return to reassessment. Expired restrictions release. Raw audio and in-flight physics are not replayed.
- With ozz enabled, set arm availability and occupied hands before ticking. Watch `degradedGesture`. On `interruptWithRadio`, honor `stopLocalVoice` and replace the caption from the new audio event. Only a still-relevant local line resumes from remaining PCM. Clear listener presence on departure.

[Installed motion and voice scenario](../examples/dispatch_game/motion_voice.cpp) · [Pedestrian tests](../tests/core/pedestrian_tests.cpp)

## Verification

Run these commands from a configured checkout with the desired optional backends. The installed consumer needs its own configured SDK prefix and optional local model paths.

```sh
cmake --build build/verified --parallel 8
ctest --test-dir build/verified --output-on-failure
cmake --build build/motion-off --parallel 8
ctest --test-dir build/motion-off --output-on-failure
cmake --install build/verified --prefix build/continuity-sdk
cmake --build build/continuity-consumer --parallel 6
ctest --test-dir build/continuity-consumer --output-on-failure
```

These scenarios verify C++ state and buffer outputs on Windows. Engine rendering, real navigation, audio device interruption and platform-specific packaging require separate validation.
