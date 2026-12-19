# Panic buttons, interrupted stops and officer behavior

## Roadside review

Set `TrafficStop::statedReason` before starting the stop to preserve the officer's stated grounds. Completed stops now enter [the IA archive](INTERNAL_AFFAIRS.md#reviewing-earlier-stops), including stops without complaints. The latest-stop lookup still replaces the previous entry for that driver.

When reviewed footage contradicts the original officer and the supervisor suspects intentional deception, use [releaseAndReferFalseStop](INTERNAL_AFFAIRS.md#false-grounds-for-a-stop) in place of the normal release call.

After `arriveTrafficSupervisor`, read `trafficStops().at(driver).review`. The authorized simulation thread supplies statements and media. Authenticate the speaker and reviewer in the host. Do not send the entire review to clients.

1. Call `hearStopAccount(driver, supervisor, speaker, grounds, statement, now)` once per speaker in either order. Use the driver and original officer IDs. Each statement describes whether the speaker supports or disputes the stated reason for the stop. Use Unsure or Declined when appropriate and record a short explanation. No speech recognition or text classification runs in the core.
2. Freeze an immutable segment of the original body recording beginning at stop.startedAt. Keep recording the live encounter. Call `attachFootage(review.id, VideoSource::Body, review.clip.recordingId, review.originalOfficer, frameCount, now)` and use [personal playback](INTERNAL_AFFAIRS.md) with review.id and the assigned supervisor. The host supplies the frames and interpretation. A finding of Supports means the clip supports the grounds for the stop. Contradicts means it refutes them. If no clip can be supplied, call `noteMissingStopFootage(driver, supervisor, reason, now)` before binding media. For an unreadable bound clip, open it and document Unavailable.
3. `assessStop(driver, supervisor, now)` returns an optional NPC recommendation. It waits for both accounts and a video finding or documented absence. A safe release is recommended when footage refutes the grounds or both speakers dispute them without contrary video, unless the driver acknowledges the violation. Uncertainty prompts supervisory control. Missing footage alone implies no wrongdoing.
4. Call `decideStop(driver, supervisor, choice, reason, now)` with the recommendation or a human supervisor's choice. Check its boolean result. TakeOver changes stop.officerId and preserves the original officer ID and document state. The original unit stays assigned to any separate dispatch response. Release can follow takeover. Return documents and confirm safeToRelease first. Invalid documents, active custody, unresolved apprehension and incompatible linked calls block release. The SDK can close a linked single-unit traffic call. Use the trusted endTrafficStop API separately for cancellation.

StopAccountHeard, StopFootageMissing, StopTakenOver and DriverReleased support host presentation. Snapshot v11 keeps the latest stop per driver. Archive completed reviews before another stop replaces them. Older arrived stops resume without an inferred video segment. The Windows example `bin\footage_viewer.exe clip.rgba --stop` uses two fictional accounts and a supplied silent 640×360 RGBA clip at 10 fps.

The [DC complaint process](https://policecomplaints.dc.gov/page/complaint-process-opc) describes separate interviews and evidence collection. [Eugene](https://www.eugene-or.gov/5173/Understanding-the-Complaint-Process) describes on-scene resolution of some minor complaints. [BJA](https://bja.ojp.gov/frequently-asked-questions?ID=46&page=41) describes variation in camera access policies. Roadside access, the recommendation and release rules are simulation choices. Use this workflow only where the game's agency policy allows it.

## Driver requests

Expose **Request a supervisor** to both human and NPC drivers throughout an active stop. The server must resolve the driver ID from the authenticated participant. Calling this API leaves the driver's document status unchanged.

```cpp
auto assigned = city.requestSupervisor(driverId, now);
// Run city.tick(now) in the regular simulation loop.
// When navigation confirms arrival at the active stop
bool arrived = city.arriveTrafficSupervisor(driverId, respondingUnitId, arrivalTick);
```

- A valid first request emits `SupervisorRequested` with driver and lead officer IDs. A return value identifies a new assignment. An empty optional can also mean pending, stale or already assigned. Read `trafficStops().at(driverId)` for supervisorRequested, supervisorId, supervisorArrived and ended.
- `tick` retries pending requests before routine audits. Candidates must be available, same agency, qualified to supervise and strictly higher in rank. The simulation scores experience, negotiation and empathy against travel cost. The route callback receives a temporary TrafficViolation destination named `stop/<driverId>` at the lead officer's position. Return nullopt for an unreachable stop.
- Route once on `TrafficSupervisorAssigned` (driver, supervisor). Confirm arrival only after travel. `TrafficSupervisorArrived` and OfficerDialogue signal the conversation. The supervisor starts recording under agency policy. Cancel any outstanding route on TrafficStopEnded. Closing the stop releases the reservation.

[Memphis Police commanding officer notification](https://reimagine.memphistn.gov/wp-content/uploads/sites/70/2023/08/Commanding-Officer-Notification.pdf#page=4) lists citizen requests for supervisors. Ranking, availability and timing here are game rules.

Run [panic_response](../examples/dispatch_game/panic.cpp) from the standalone example project. Follow the [build and host contract](RESPONSE.md). Use a single simulation thread, monotonic ticks and unique incident IDs. Queue reactions until callbacks return.

## Dispatch alerts

```cpp
city.addBusiness({"cafe", BusinessKind::Restaurant, {4, 3}});
city.pressBusinessPanic("alarm-1", "cafe", now);
city.pressOfficerPanic("assist-2", "patrol", lastReportedPosition, now);
```

Both calls return whether activation was accepted. Each immediately runs the shared queue. Subscribe to DispatchAssigned for actual movement orders. A valid alarm can remain pending. Retry dispatch after availability or route changes.

- A restaurant, store or other registered business sends a silent severity-four police call at its registered position. An alarm establishes no offense or suspect identity. The distinction between panic and routine intrusion alarms follows [COPS Office alarm guidance](https://portal.cops.usdoj.gov/resourcecenter/content.ashx/cops-p014-pub.pdf#page=26).
- Officer distress is severity five. PanicActivated identifies the call and source. Each other on-duty, in-service police officer receives a reliable emergency RadioTransmission even when busy. This simulation uses a single shared dispatch network. Read distressIncident and look up the reported position in incidents(). No radio interference is applied to this digital signal. The sender retains their current work and cannot be assigned again while the signal is active.
- Dispatch seeks two police responders, sends one immediately if necessary and continues looking for a second. The host may close after all assigned units arrive, including a lone responder who verifies safety. A distress button alone does not report injury or authorize force. See [Palm Springs radio procedures](https://www.palmspringsca.gov/home/showpublisheddocument/83214/638479281846370000#page=123) and [Alhambra emergency activation procedures](https://www.alhambraca.gov/DocumentCenter/View/4611/Alhambra-PD-Policy-Manual-091525#page=723). Staffing and timing are game rules.
- Duplicate live activations from the same source are rejected. After independent verification, confirmFalseAlarm can recall responders before arrival. Handle ResponseInterrupted to cancel navigation. Once responders arrive use normal resolution. PanicCleared ends the alert. Completed traffic stops stay closed.

## Releasing a driver

[San Diego DP 2.01](https://www.sandiego.gov/sites/default/files/201dp-redacted.pdf#page=18) describes priority calls interrupting traffic stops. ALESF reserves an officer at startTrafficStop. For a risky stop set safeToRelease to false at creation. Document submission blocks automatic release until the host confirms documents have been returned with setStopSafeToRelease. Refused or invalid papers, supervisor requests, active custody and unresolved apprehension block diversion.

AgencyPolicy::stopDiversionSeverity defaults to 4. Set 6 to disable. Low-priority calls age once after 60 ticks, up to severity 3. Ordinary dispatch favors free units. Officer emergencies rank safe diversions alongside free units. An existing dispatch assignment is eligible only for a solo, on-scene, low-severity traffic violation without other required services or outstanding safety checks. The original traffic call closes on diversion.

TrafficStopEnded carries the driver, officer and destination incident ID in primaryId, secondaryId and detail. Release the driver and cancel the stop animation before routing the officer. For manual closure use endTrafficStop and resolve any linked incident separately. trafficStops() retains the last stop per driver until the next one.

## Personnel

The [Dallas sworn seniority table](https://dallaspolice.net/resource/general_orders_400_combined) informs PoliceRank. Ascending order runs from trainee, apprentice, probationary, corporal/police officer (equal seniority), senior corporal, sergeant, lieutenant, captain, major, deputy chief, assistant chief and executive assistant chief to chief. Sergeant and above or the legacy supervisor designation qualify for command. Traffic supervisor requests also check seniority, availability and agency.

- Personality::demeanor selects professional, serious, friendly or humorous OfficerDialogue for a routine stop. Unsafe stops use direct wording. The host supplies speech playback.
- Set idleInterval and idleDuration in ticks to enable scheduled pauses. nextIdleAt overrides the first due tick. Alternatively call idleOfficer. Normal idle units answer dispatch. Officers with neglectsDuty ignore calls below severity four during pauses. Emergencies interrupt them.
- offerBribe returns an empty optional when inapplicable, false for refusal and true for improper release by a corrupt officer. Only safely releasable routine stops qualify. Neglect and accepted bribes create persistent referrals(). These represent simulation audit records, not automatic knowledge for other NPCs. Currency and discipline remain host responsibilities.

Pass direct observations to the [Internal Affairs overload](INTERNAL_AFFAIRS.md) for witnessed payments. The two-argument call retains audit-only behavior.

## Impersonation

Register an IdentityProfile with an empty actual agency and a claimed police agency. Use addCivilianVehicle for a private car. The host selects the vehicle mesh. The SDK disables official lights, sirens, loudspeakers and grapplers. attemptImpersonation evaluates the civilian's perceived authority. Only SeekHelp creates a disturbance call using the supplied report ID and location. Compliance grants no institutional privileges.

Use observeOfficerClaim with a registered observer, claimant and car. The host supplies visible body-style discrepancy, equipment visibility, familiarity and viewing quality. Experience and supervisor qualification affect suspicion. IdentityChallenged requests verification. Only set recordsChecked after a real in-game check. Authorized undercover credentials can clear a mistaken suspicion. Observer memories use IPersistence. Visual mismatch alone never starts custody. This is a fictional recognition model.

## Save compatibility

Snapshot v6 adds the business registry, alarm links, stop outcomes, ranks, duty timers, queue aging, civilian vehicles, radio references and referrals. Rebuild consumers and update custom serializers. For older snapshots, default missing fields and reconcile duplicate active stops for the same officer before migration. No automatic external database migration runs.
