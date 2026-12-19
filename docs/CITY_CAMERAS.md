# City cameras and plate alerts

Run `bin\camera_game.exe` interactively or `bin\camera_game.exe --verify` for the scripted example. All sites, clips, glyphs and plates are fictional game data. There are no connections to hardware, vendor services or external networks.

## Register sites and observations

```cpp
// The agency and open investigation already exist.
if (!city.addCamera({"market", "city", {20, 20}, 30, true, 300, 128})) return false;
if (!city.watchPlate({"city", "TQ-481", "missing-van", 0, 200})) return false;
VehicleObservation van{"van", "", {19, 20}};
if (!city.captureVehicle("market", "clip-1", van, "TQ-481", .94, 1)) return false;
```

Register each camera once. CameraSite fields are ID, police agency, position, radius in game units, plate-reader capability, retention ticks and maximum sightings (1–4096). Use false for an ordinary vehicle camera. The host supplies visible observations after scene occlusion checks, an observed plate, recognition confidence and an opaque clip ID. Keep the actual imagery in the host and scope access to authorized clip IDs. The library checks radius, availability and plate visibility. It retains no driver identity. Below 0.75 confidence, only the clip and time remain. Feed capacity evicts oldest entries first. Use monotonic ticks and call tick to purge expired data.

## Ordinary plate watches

PlateMatchPending reports site, clip and investigation IDs. It is a lead. Present the observation to a same-agency on-duty officer through cameraFeed. After separately inspecting the plate, call `verifyPlate(siteId, clipId, officerId, visualPlate, now)`. The visual string must match exactly and the original watch and investigation must still be active. Confirmation adds one evidence entry and a time-limited PlateSighting to that officer's knowledge, keyed by observed plate. It does not identify a driver, increase the threat score or initiate a stop. Retained case evidence outlives feed expiry.

[Covington County’s LPR policy](https://www.covingtoncountyal.gov/315/License-Plate-Readers-LPR) describes treating a hit as a lead and verifying the plate. The numerical thresholds and timers here are gameplay choices.

## Stolen vehicle dispatch

The search near the camera draws on [San Marcos Police Department Policy 5.4](https://sanmarcostx.gov/DocumentCenter/View/44094/5_4_Automated_License_Plate_Readers_7402_49809_v700?bidId=#page=3). Comparing the reported vehicle and plate draws on [Antelope County's ALPR policy](https://antelopecounty.nebraska.gov/sites/default/files/2026-10/ALPR%20UPDATED%20POLICY.pdf#page=4). ALESF uses a fictional local investigation as the source of the report. The exact comparisons, recipient selection and distances are game rules.

1. Open the theft investigation. Set the optional `stolen` field before registering the watch. The two positive distances are the alert radius around the camera and the visual range around the officer, in world units. Defaults are 1000 and 50.

```cpp
PlateWatch watch{"pd", "TQ-481", "theft", 0, 200};
watch.stolen = StolenVehicle{{"Danton", "Courier", "blue"}, 100, 25};
if (!city.watchPlate(watch)) return false;
```

2. Call `captureVehicle` once per distinct sighting. Each qualifying capture sends immediate priority patrol messages to available same-agency officers within range, nearest first. Handle `StolenVehicleAlerted` or query `city.stolenAlertsFor(officerId, now)`. Each message carries a plate in `subjectId` and a site, location, description, clip, investigation and deadline in `stolenAlert`. Reserve the `alpr/` radio ID prefix for dispatch. Route only the recipient's messages to their client.
3. Update officer positions and obtain a fresh independent observation after host line-of-sight checks. Pass observed values from the scene. Copying the alert's expected values defeats verification. Use consistent spelling and case. The host supplies vehicle and driver entity IDs for the traffic stop.

```cpp
bool started = city.startStolenVehicleStop(message.id, officerId, observedVehicle,
                                           visiblePlate, visibleDescription, now);
```

4. An invisible plate, incomplete description, distant vehicle, unavailable officer, offline camera, missing clip, expired or cleared report, or resolved case blocks the stop. A differing plate, make, model or color emits `VehicleDescriptionMismatch` and leaves the lead open. No evidence is added on failure. Ordinary `verifyPlate` cannot confirm a theft watch.
5. Success closes outstanding alerts for this watch, records evidence and the verifying officer's plate knowledge, emits `StolenVehicleVerified` and starts the regular traffic stop with automatic recording and routine diversion disabled. The hit alone establishes no driver identity or threat. Call `city.clearPlateWatch("theft", "TQ-481", now)` on recovery to prevent fresh broadcasts.

Use the verified entry point for all theft alerts. The general `startTrafficStop` API trusts the host to supply independent grounds. A bare `plateFlagged` observation suggests running the plate and following the vehicle. An observed violation can still justify a separate stop.

Run `bin\stolen_vehicle.exe --verify` or build [the console example](../examples/dispatch_game/stolen_vehicle.cpp). Snapshot v16 preserves watches and alert history, including closed alerts. Keep radio order intact when serializing.

## Follow and controlled stop

Use [vehicle_follow.cpp](../examples/dispatch_game/vehicle_follow.cpp) for a complete example. Run `bin\vehicle_follow.exe` in a terminal to see the event sequence.

The [Morgan Hill field training manual](https://www.morganhill.ca.gov/DocumentCenter/View/35898/Morgan-Hill-Police-Dept-Field-Training-Manual#page=138) describes following while waiting for support. [Elkhart Lake's traffic policy](https://elkhartlakewi.gov/wp-content/uploads/2022/04/06_07_TRAFFIC_STOPS_AND_APPROACH_TO_VIOLATORS_VEHICLE.pdf#page=5) describes individual exit orders. [Visalia's training bulletin](https://www.visalia.gov/DocumentCenter/View/1571/High-Risk-Stop-Based-Solely-on-Belief-That-Vehicle-May-Be-Stolen-Training-Bulletin-PDF#page=1) requires a specific safety concern beyond theft suspicion. The sequence below is a game policy inspired by these examples.

1. Choose `beginStolenVehicleFollow` in place of `startStolenVehicleStop` with the same arguments. Both verify and consume the alert. The follow reserves a vehicle-equipped lead and creates an incident keyed by the alert ID. On `VehicleFollowStarted`, have the lead follow the observed vehicle. No stop or emergency lights are requested yet.
2. Call `requestCover(id, lead, now)`. Acceptance means dispatch received the request. Check `waitingForCover` and handle `CoverAssigned`. Retry `dispatch(now)` when resources change. Route backup to the incident's updated position. Report delays, breakdowns and actual arrival with `updateTravel`.
3. Call `trackVehicle(id, leadPosition, observedCar, now)` with fresh host observations. Backup that falls outside the watch's observation range must report arrival again. On lost contact call `cancelVehicleFollow(id, now)`. Rejected observations never move a unit. Use monotonically increasing simulation time.
4. In the same tick as a valid observation, call `signalHighRiskStop(id, risk, safeLocation, now)` only when appropriate. The lead needs nearby on-scene backup and an observed visible weapon, violent threat or recent pursuit. The host evaluates the location. Map `HighRiskStopSignaled` to lights and a pull-over signal. Automatic recording follows agency policy. The routine documents dialogue is suppressed.
5. Once the vehicle is stationary, call `orderVehicleExits(id, stoppedCar, driverFirstIds, now)`. Supply unique observed occupants. The first order targets the driver. Each `OccupantExitOrdered` event carries the incident ID, current occupant ID and apprehension ID in primaryId, secondaryId and detail respectively. Route the corresponding OfficerDialogue event to the loudspeaker. Use `updateApprehension` on that encounter for changing compliance and threats. No exit or force is inferred from a timer.
6. Report a compliant physical exit with `reportOccupantExited(id, person, now)`. Only after that individual is secured call `confirmOccupantSecured(id, person, now)`. Each confirmation triggers the next order or `VehicleCleared`. This covers the supplied roster only. The host handles unobserved occupants, movement and animation. Custody and charges require separate decisions.
7. After clearance call `resolveIncident` to release backup, then use the ordinary stop workflow or `endTrafficStop`. Clear the watch on recovery. Early cancellation ends the coordinated stop and frees assigned responders. Report expiry on tick and watch withdrawal also cancel active follows. Snapshot v17 stores the current phase, roster and encounter under `incidents().at(id).follow`. Restore the host scene alongside the simulation and resume from that state.

## When an occupant runs

[Virginia DCJS vehicle stop training](https://www.dcjs.virginia.gov/sites/dcjs.virginia.gov/files/sample_curriculum.pdf#page=62) discusses keeping coverage at the vehicle when someone flees. [Eugene's archived foot pursuit policy](https://www.eugene-or.gov/Archive/ViewFile/Item/4099#page=70) addresses the risk of a lone officer leaving remaining occupants. ALESF uses a conservative game rule of two officers staying at the vehicle and at most one chasing. Run `bin\vehicle_follow.exe --runner` for the scripted example.

1. Once the roster is registered, call `reportOccupantFlight(id, person, lastSeen, now)` for an observed escape. The current occupant can run before or after exiting. Passengers can flee before their turn. The roster skips runners without emitting a secured event for them. A secured person cannot flee through this API.
2. Dispatch requests a third officer. Continue reporting travel through `updateTravel` and retry `dispatch` when staff become available. A reported runner stays pending until the host supplies another sighting or closes the report.
3. Call `beginFootPursuit(id, person, freshSighting, safeToPursue, now)` after checking visibility and safety. The nearest eligible backup by straight-line distance is selected, breaking ties by officer ID. An empty result means no chase started. The lead and a second officer stay. The pursuit uses the existing body camera policy.
4. Map `FootPursuitStarted` to the host's foot movement controller. Its primary ID identifies the stop, secondary ID identifies the pursuer and detail identifies the runner. Only that officer can call `updateFootPursuit(id, officer, officerPosition, sighting, now)`. Supply actual observations. Continue processing exits independently at the vehicle. Another runner may be reported, but cannot start a simultaneous chase.
5. Call `finishFootPursuit(id, person, outcome, now)` with `FlightState::LostSight`, `CalledOff` or, during a chase, `Surrendered`. Report loss of sight immediately. The last observation stays in `incidents().at(id).flights`. Surrender leaves custody decisions to the host. An officer outside the scene radius needs a return arrival before counting as cover. Losing a member of the three-officer team to an officer-down event ends the chase.
6. VehicleCleared only describes the vehicle. Close every pending flight and account for returning officers before resolving the incident. Cancellation ends all pending flights. Snapshot v18 stores each runner, pursuer, last sighting, timestamps and outcome. Preserve these fields alongside the host scene.

## Fictional access puzzle

1. Call beginCameraPuzzle(siteId, actorId, now) using a host-authorized character. Display the five symbols using four glyphs. The console example presents them in reverse order. Submit the ordered selection to solveCameraPuzzle before 12 ticks elapse.
2. An incorrect sequence raises CameraTamperAlert and imposes a 15-tick cooldown. The alert contains no character identity. Success grants that actor 30 ticks of feed access to that site. Guest results omit investigation and verifier IDs.
3. Call cameraFeed(siteId, actorId, now). Nullopt indicates no access or an offline site. An empty vector indicates access with no retained sightings. The host renders footage.
4. interruptCamera spends the grant on an eight-tick outage. Captures during the outage fail. Existing evidence remains intact. The camera recovers automatically.

Snapshot v15 retains the camera network, watches, pending puzzle and timed effects. Treat snapshots as trusted server state. Do not send raw snapshots or authoritative callbacks to clients. Supply your own character proximity and eligibility checks for initiating the game interaction.
