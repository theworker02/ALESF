# Dispatch and interrupted responses

The [small game](../examples/dispatch_game/main.cpp) runs an entire robbery, collision, substitution and recovery cycle. It needs a C++20 compiler and CMake 3.20 or later. No renderer or Unreal installation is required.

## Embedding

Copy the source distribution under vendor/ALESF and use these two lines after defining your game target.

```cmake
add_subdirectory(vendor/ALESF EXCLUDE_FROM_ALL)
target_link_libraries(my_game PRIVATE CivicSentinel::civic_sentinel)
```

For the installed SDK, replace the first line with `find_package(CivicSentinel CONFIG REQUIRED)`. Set `CMAKE_PREFIX_PATH` to the extracted SDK root when configuring your game. Match architecture, compiler ABI and runtime configuration. The bundled Windows static library is built for x64 MSVC Release. Build from source for other targets.

From the source root, exercise the same integration as a separate application.

```sh
cmake -S examples/dispatch_game -B build/game -DALESF_SOURCE_DIR="$PWD"
cmake --build build/game --config Release
ctest --test-dir build/game -C Release --output-on-failure
```

## Host contract

Use one authoritative simulation thread. Feed updates in monotonically increasing simulation ticks. An event sink should queue host actions for after the current call returns. Avoid mutating the simulation inside callbacks.

1. Register agencies and officers. A recovery truck is an officer with `hasVehicle` in a `Service::Towing` agency. A registered emergency vehicle identifies its driver through `assignedActorId`. Host-only vehicles also work.
2. Call `reportIncident` and `dispatch(now)`. Route each assignment to `incidents().at(task.incidentId).position`. The same assignments arrive via `DispatchAssigned`, so consume one delivery path for movement.
3. Use `updateTravel` with the officer ID and original incident ID. A rejected update returns `nullopt`. An accepted update returns all new assignments from this dispatch pass, potentially including unrelated calls. An empty list can mean nobody is available.
4. Call `tick(now)` for delay expiry. Retry `dispatch(now)` when a route reopens or staffing changes. A failed response stays queued even when another service remains assigned.
5. Send `Arrived` only when movement confirms arrival. Once all required services arrive and finish work, call `resolveIncident`. For a disabled unit, resolve the recovery call first and use `returnToService` only when the host confirms vehicle repair and fitness for duty.

| Input | Result |
| --- | --- |
| Congestion or RoadClosure | A positive delay blocks arrival until the stated tick plus the delay. A later update can extend the hold. The unit remains assigned. |
| Collision or Breakdown | A disabling event detaches just this unit, records the reported position, immobilizes its registered vehicle, and requests a tow at that location. Set injured for a medical response. |
| Arrived | The unit stays on scene until resolution. Duplicate arrival and late crashes against a closed route are rejected. |

For a minor crash that leaves a vehicle drivable, report a temporary delay. The host supplies physics, injury severity and movement completion. The library never invents a collision. Supply a unique recoveryId for each disabling event. A vehicleId is required when several vehicles belong to the same unit. A tow truck can itself break down.

## Routes and priorities

Use `setRouteCost` to query a cached navigation or traffic model. Return a nonnegative finite cost in consistent game units. Return `std::nullopt` for an unreachable destination. An empty callback restores straight-line distance.

```cpp
city.setRouteCost([&roads](const Officer& unit, const Incident& call, Tick now)
    -> std::optional<double> {
  return roads.costIfReachable(unit.position, call.position, now);
});
```

Calls are ordered by descending severity, oldest report and incident ID. Available candidates are ranked by experience, route cost and mutual-aid penalty with officer ID breaking ties. Existing responders keep their jobs. Each service normally gets one slot. A breakdown reopens only the affected slot.

## Officer safety

Both options default to off. Configure the incident before calling `reportIncident`. The [runnable example](../examples/dispatch_game/safety.cpp) registers an off-duty officer as a dedicated radio desk so it stays out of the field roster.

```cpp
call.safety = {.requirePair = true, .interval = 10, .retryInterval = 3,
               .attempts = 3, .radioRecipient = "desk"};
```

- **Paired response.** The [San Diego Police radio procedure](https://www.sandiego.gov/sites/default/files/201dp-redacted.pdf#page=18) describes holding for cover on two-officer calls. ALESF simplifies this by leaving the initial police assignment queued until two units can reach the scene. Neither is reserved. Fire and medical assignments can proceed independently. An assigned officer can also call `requestCover(callId, officerId, now)` during a solo response. This immediately runs dispatch and requires a second arrival for closure. Retry dispatch when availability changes.
- **Status checks.** The [NVRDD dispatch policy, section 9.1.4](https://www.lunenburgma.gov/DocumentCenter/View/387/2021-NVRDD-Police-Dispatch-Policy-PDF#page=16) describes sending assistance after three unanswered checks. The example uses game ticks. Zero interval disables checks. Otherwise supply a registered recipient, positive retry interval and positive attempt count. For arrival at tick 1, the example requests status at 11, 14 and 17, then marks the officer overdue at 20. Each tick issues at most one request per officer even after a long pause.
- **Replies.** Handle `StatusCheckRequested` by cueing a prompt. Send a unique radio message with the officer as sender, the configured recipient and `statusForIncident` set to the call ID. Set this field only for an affirmative check-in. Accepted transmissions can still suffer interference. Listen for `StatusConfirmed`. Alternatively call `verifyPartner(callId, observerId, officerId, now)` after observed contact by a different on-scene police officer who is not overdue.
- **Escalation.** Overdue checks block closure and trigger dispatch if no other responding police unit can verify welfare. Two overdue partners need another responder. A late reply clears the check but leaves dispatched units assigned. Silence alone establishes neither injury nor hostile intent. Consume `DispatchAssigned` events for assignments triggered inside `tick` or `requestCover`.

## Officer down and competing calls

The [standalone example](../examples/dispatch_game/emergency.cpp) demonstrates the full sequence. Design references include [Butler County's separate assistance call](https://www.bucoks.gov/DocumentCenter/View/9757/SOP-LO1-Safety-Checks#page=3) and [Goose Creek's emergency resource coordination](https://www.goosecreeksc.gov/sites/default/files/Police/SOP%20Master%20Manual%2012-21-2018.pdf#page=202). The exact staffing and ordering rules below are simulation choices.

1. Register at least one police officer with `supervisor = true`. This flag qualifies a responder for emergency command. A uniform's visible rank has no effect.
2. For a confirmed report concerning an assigned police officer, call `city.updateTravel({"plaza", "A", TravelEvent::OfficerDown, location, now, 0, "aid"})`. Supply a fresh recovery ID and leave vehicleId empty. This works while traveling or on scene, including on foot. A missed radio check alone follows the welfare procedure above.
3. The officer goes out of service. A linked severity-five call takes precedence within its priority tier. Command, a second police unit and EMS can travel independently. Jurisdiction and route rules still apply. The existing queue also seeks a replacement for the original call. No active assignments are preempted. Retry dispatch after roster changes, including after closing a call.
4. Confirm all three arrivals before resolving aid. A second supervisor may fill the backup slot. A single responder cannot fill both roles. Without a qualified supervisor the call stays open. Use `returnToService` after host-confirmed recovery. Vehicle damage and towing are separate collision mechanics.

## Conduct review

[Texas Penal Code §42.01](https://statutes.capitol.texas.gov/?artSec=&chapter=PE.42&code=PE&tab=1) informed the distinction between unreasonable noise and public fighting. These are fictional agency policies. The SDK does not determine legal authority from audio volume or apply a jurisdiction's actual law.

Submit one `ConductReport` per officer, subject and observation tick, in chronological order. Use a fresh observation for each new act, never a per-frame replay of ongoing audio. The host supplies identity, context, applicable exceptions and intent through `elementsVerified`. Report only information available to that officer.

| Observation | Default decision |
| --- | --- |
| Peaceful conduct | No action |
| Directly observed loud speech | Voluntary request only |
| Witness allegation, missing elements or insufficient confidence | Investigate |
| Verified unreasonable noise | Warn, then cite on a new verified violation after warning |
| Verified public fight or assault | Eligible for custody review |

Enforcement requires direct observation, verified elements and positive confidence meeting the simulation's probable-cause threshold. Warnings are scoped to one subject, officer and incident. Peaceful direct observation resets the noise sequence. Set `AgencyPolicy::allowNoiseCustody` to permit custody eligibility on a subsequent violation or disable `allowViolenceCustody` to require further investigation.

Choose **one** entry point for each observation. `reviewConduct` records the decision and returns an optional disposition. `beginReviewedCustody` performs that review itself and starts the existing Contact flow only if eligible. A false result can still record a warning. Inspect `Incident::reviews` and `ConductReviewed` events. Neither path authorizes force. The low-level `beginCustody` API remains available to trusted hosts with their own rules.

## Saves and events

Snapshot v5 adds supervisor flags, agency policy switches, officer-down incidents and conduct reviews. Older saves need supervisor assignments before using this feature. Readers for v2 through v4 should initialize missing fields to their C++ defaults.

Snapshot v4 adds safety policies, cover state, check timing and radio incident references to v3 travel and recovery data. Older v2 and v3 saves default to checks disabled. A v2 assignment resumes en route at capture time. Rebuild consumers against the new headers. If you serialize fields manually, migrate your reader and writer. Host providers and subscriptions stay attached across restore. New simulation instances must register providers again.

Response events identify the call in primaryId and the unit in secondaryId. The linked IncidentReported event identifies the recovery and parent calls. Use ResponseInterrupted to cancel the original drive, RecoveryRequested to show the tow request, and UnitRestored to return the repaired unit to the roster. Read assignedOfficerIds for current coverage. The recovery record retains disabledUnitId and parentIncidentId after closure.
