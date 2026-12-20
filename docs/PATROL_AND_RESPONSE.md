# Patrol and response integration

This increment covers 38 P1 rows in the [tracker](OFFICER_BEHAVIOR_AUDIT.csv). Use the [public simulation API](../include/civic_sentinel/core/simulation.hpp) on the authoritative simulation thread. Supply stable entity IDs and increasing simulation ticks. An accepted request can leave work pending. Check the returned result and current assignment before executing host actions.

## D01–D05, D07, D09–D10 · Ready for patrol

[Patrol code](../src/core/patrol.cpp) · [patrol and scene scenarios](../tests/core/patrol_tests.cpp)

1. Opt into readiness with `prepareShift`. Deliver revisioned bulletins via `brief`, acknowledge the current revision with `acknowledgeBrief`, and check out unique equipment serials with `checkOutKit`. The host maintains the equipment catalog.
2. For a vehicle beat, inspect the assigned cruiser with `inspectCruiser` before `startBeat`. Calls requiring lights depend on working equipment.
3. Pass directed links and points to `routeBeat`. Move through the host navigation system and echo the leg token and actual position to `reachCheckpoint`. An interruption invalidates the old token. Request a fresh route when free.
4. Report visible conduct via `observeActivity`. Private observations do not establish detention grounds. Break approval checks cover at grant time. Dispatch can recall the officer according to the recall threshold. Complete any relief before `finishShift`.

## Q02, Q04–Q08, Q10 · Dispatch and handoff

[Scene coordination](../src/core/scene.cpp) · [patrol tests](../tests/core/patrol_tests.cpp) · [panic tests](../tests/core/panic_tests.cpp)

- Use `reviseCall` for priority and injury updates. `requestSpecialist` adds demand for a qualified unit. Run `dispatch` again and feed actual travel results to `updateTravel`. `sceneLead` chooses by rank with stable ID tie breaking.
- For ordinary calls, `requestRelief` retains the outgoing unit until an arriving replacement accepts. Use the offer tick when accepting or declining. For mutual aid supply the target agency and only information approved for sharing. A transfer does not copy private memories.
- Use `recallCall` with the expected revision for eligible en-route calls. Close interrupted paperwork with `closeDeferredReport`. A completed diversion does not reopen a released stop.
- After failed status retries, route the check to the fallback recipient. Use actual radio delivery and `confirmStatus` to clear the check.

## T01–T06 · Roadside decisions and court notices

[Routine director](../src/runtime/routine_stop.cpp) · [roadside checks](../src/core/roadside.cpp) · [duty tests](../tests/core/duty_tests.cpp) · [court tests](../tests/core/court_tests.cpp)

Supply a `ViolationSource` to the routine stop director. Freshness and confidence are checked before signaling. Report a delayed or unsafe stop with `reportPullOver`. Supply individual document results through `verifyDocuments`. Explaining a warning archives its delivery without creating debt.

Set `AgencyPolicy::confirmTicketDelivery` to require receipt before collection. Retry the same ticket before its deadline. The SDK does not reschedule missed delivery automatically. With the flag off, existing immediate delivery remains available. A venue correction must match the previous revision. Consumers should discard stale reminders by `noticeRevision`.

## T07–T12, T14 · Scene safety and pursuit continuity

[Road scenes](../src/core/road_scene.cpp) · [road tests](../tests/core/road_tests.cpp) · [camera tests](../tests/core/city_camera_tests.cpp)

- Record each vehicle using `assessRoadParty`. Injury and towing decisions affect available services independently. A declined tow does not clear a hazard. `directTraffic` models one closure per scene and holds conflicting flow. The host applies lane restrictions.
- Provide observations and communication barriers to `assessDriving`. Medical concern requests care. The host supplies assessment results and jurisdiction policy.
- A nonzero `pursuitApprovalWindow` requires a proposal and senior review before a vehicle pursuit. Approval is time limited and single use. When observation is lost use `loseVehicle`. Reacquisition requires matching observations and delivered information.

## C02–C09, C11–C12 · Contact and assistance

[Pedestrian tests](../tests/core/pedestrian_tests.cpp) · [community implementation](../src/core/community.cpp) · [community tests](../tests/core/community_tests.cpp) · [witness tests](../tests/core/witness_visit_tests.cpp)

- Keep ambiguous matches unconfirmed until independent corroboration. A pedestrian detention reserves the officer. Advance simulation time to expire grounds. After loading, `resumePedestrian` reassesses the encounter. X05 remains open because pending animation and dialogue cues are not restored.
- On a disturbance collect each account separately using `hearNeighbor`. Offer mediation after both accounts. Each party answers independently. Withdrawal ends mediation without inferring misconduct.
- A welfare check with no answer stays unresolved. Repeat contact at a later tick. For medical need, dispatch an available medic and obtain `acceptCare` after arrival.
- Open an investigation before `reportMissing`. Use `searchBrief` for assigned police only. The child search lead retains reporter contact while another responder searches an assigned area. The host must verify identity and recipient authorization. Closing withdraws the alert. Keep raw snapshots, event streams, accounts and incident records server-side.
- During a witness visit use `requestInterviewSupport` before discretionary questions. Request text or visual prompts with an empty language for display alone. On every reply supply the actual delivered medium, comprehension confirmation and, where requested, the provider and matching language. A disconnected provider leaves the visit pending. Explicit refusal remains possible. The host supplies translation and display. Legacy interviews without a support request retain their prior rescheduling behavior.

## Snapshot v23

These are historical migration notes. [Snapshot v24](OFFICER_CONTINUITY.md) adds pedestrian cue restoration and additional state.

Rebuild C++ consumers. Extend custom serializers for patrol readiness and leg generations, qualifications, deferred reports, pursuit proposals, pedestrian reservations, policy windows, incident revisions, relief offers, fallback recipients, specialist requirements, road scenes, mediation, welfare history, search assignments and witness support requests. Include lost-contact timestamps, stop provenance and document results, warning and ticket delivery, court corrections and notice revisions. Default new fields when decoding older records. A support request survives restoration. Live interpreter connections do not.

Run the SDK suite with `ctest --test-dir build/verified --output-on-failure` after building that directory. The tests exercise headless simulation and runtime adapters. Engine rendering and vehicle movement require host validation.
