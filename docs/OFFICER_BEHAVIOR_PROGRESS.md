# Officer behavior implementation

The [112-item audit](OFFICER_BEHAVIOR_AUDIT.md) records the pre-change baseline. The [CSV](OFFICER_BEHAVIOR_AUDIT.csv) preserves those assessments. The **Third increment** column now has 61 SDK tested and 51 prior rows. A tested path means the SDK has executable scenario coverage. Engine acceptance, production assets and jurisdiction rules remain host responsibilities.

## Third increment · 36 P1 and 25 P2 rows

See [v24 integration and limitations](OFFICER_CONTINUITY.md). Filter the CSV by **SDK tested** in **Third increment** for the new source and test locations. The original **Status** and **Evidence anchors** columns describe the baseline. All eight P0, 79 P1 and 25 P2 rows now have SDK coverage across the three increments.

## Second increment · 38 additional P1 rows

See [integration contracts, tests and snapshot v23](PATROL_AND_RESPONSE.md). The combined total of 51 counts SDK paths exercised by tests. Host-specific playback, navigation and presentation require separate verification.

## First increment · 13 rows

## Action execution

[Runtime](../src/runtime/action_runtime.cpp) · [regressions](../tests/runtime/action_runtime_tests.cpp)

- **X01** Copy the complete `ExecutionRequest` received in `IExecutionAdapter::begin` and pass that copy to `reportCompletion(request, ok)`. Each attempt must match the current sequence and step. The string overload now accepts step zero only. Multistep adapters using it must migrate. Use unique sequence IDs per runtime.
- **X03** Set `ActionDefinition::timeout` in simulation ticks. Drive `update(now)` on the simulation thread. Zero opts out. An elapsed deadline fails the sequence, releases reservations and calls adapter cancellation once. A retry is a new sequence.
- **T13** Use `submitPursuit(city, officer, sequence)` for chase actions. The host applies its pursuit policy and calls `endPursuit` for each affected officer. The SDK emits `PursuitEnded` and invalidates guarded work even after immediate restart. The host must actually stop its vehicle when cancellation arrives. An automatic risk threshold and a network stand-down acknowledgment protocol remain outside this change.
- **J03** Submit time-stamped `EncounterThreat` facts for the current tick. A stale or future sample is rejected. Explicit cessation revokes the response. Agency `threatLifetime` expires stale danger in `Simulation::tick` when nonzero. Use `submitAttackResponse` for interruption-sensitive presentation. An untimestamped input represents current facts. This is a host trust boundary.

Run simulation updates before runtime updates and before applying poses. Guarded sequences cancel on the next runtime update or completion, whichever happens first. Plain `submit` has no scene guard. Keep the simulation alive for the runtime's lifetime. Recreate the runtime and discard outstanding callbacks when replacing a world. Serialize SDK calls on one thread, including completions from workers.

## Apprehension and custody

[Encounter core](../src/core/simulation.cpp) · [occupant exits](../src/core/vehicle_follow.cpp) · [conduct review](../src/core/conduct.cpp) · [tests](../tests/core/simulation_tests.cpp)

- **J02** Surrender requests a controlled exit. Only a confirmed exit advances to the restraint stage. Call `confirmApprehensionExit` after actual exit, or use the existing ordered `reportOccupantExited` and `confirmOccupantSecured` flow. A restraint decision does not certify completed restraint.
- **J01** Live `beginCustody` starts at Contact. The default permits host-authorized police contacts. Set agency `requireReviewedCustody` to require the SDK's on-scene `beginReviewedCustody` path for general civilian custody. Trusted hosts reconciling preexisting stages use `importCustody`. Never expose that API directly to clients.
- **J14** A separate incident can open after release. Inspect `releasedEpisodes()` for archived general civilian records. Linked traffic arrests keep their existing case archive. Replaying an old incident is rejected.
- **J17** An officer checked in for a pending hearing is excluded from ordinary dispatch, new stops, supervisor selection and pursuit starts. Query `attendingCourt` rather than inferring eligibility from unit state alone. A ruling, rescheduling or overdue hearing ends the reservation. See [court tests](../tests/core/court_tests.cpp).

## Dispatch and medical care

[Coordination](../src/core/coordination.cpp) · [travel](../src/core/response.cpp) · [cross-system test](../tests/core/continuity_tests.cpp)

- **Q01** Set `Incident::acknowledgmentWindow` before reporting a call. Zero keeps direct assignment. A nonzero `DispatchAssignment::offerDeadline` reserves the unit pending receipt. Route only after `acknowledgeAssignment(call, unit, deadline, now)` succeeds before the exclusive deadline. Run `dispatch(now)` regularly to expire and replace unanswered offers. The expired pair is skipped for that dispatch pass. Offers do not divert ongoing stops.
- **Q03** Use `updateEta(call, unit, absoluteArrivalTick, now)` with an estimate from host navigation. Pass `std::nullopt` for unknown. Delays and arrival clear the estimate. Consume `EtaUpdated` and travel events in the host dispatch board.
- **E05** A police responder on scene can `requestCare`. Run dispatch to fill EMS demand. A breakdown uses the existing replacement path. Only an assigned medic on scene may `acceptCare`. A request blocks normal incident resolution until accepted. This increment supports one explicit obligation per incident. Existing medical calls without an explicit request retain their arrival rules.

## Evidence

[Exhibits](../src/core/exhibits.cpp) · [transfer and save tests](../tests/core/continuity_tests.cpp)

- **I06** Use `collectExhibit(caseId, {itemId, collector, origin, now})` for tracked objects. Labels are unique within a case. Existing narrative evidence and confidence scoring stay independent.
- **I07** Call `offerExhibit(caseId, itemId, holder, recipient, now)` then `acceptExhibit(caseId, itemId, recipient, offeredAt, now)`. The previous holder remains accountable until acceptance. Only one transfer can be pending. Eligible actors must belong to the investigating agency. Cross-agency transfers and withdrawal of an outstanding offer are still open.

## Snapshot v22

Rebuild all consumers. Extend custom stores for agency custody and threat policy, pursuit generation, active attack and generation, offer window and deadline, optional ETA, care requester and recipient with timestamp, released episodes, and investigation exhibits with their ordered transfers. Earlier saves use default values for new fields. Corrupt transfer chains, inconsistent offer deadlines and duplicate episodes are rejected before replacing live state. This is a C++ snapshot contract. Disk encoding and replication remain host responsibilities.

Run the core checks from a configured build with `cmake --build build/verified --parallel 6` and `ctest --test-dir build/verified --output-on-failure`.
