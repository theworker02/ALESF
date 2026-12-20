# Routine traffic stops · Domain 2

The original 25 states now have an additional [court summons branch](TRAFFIC_COURT.md). At DECIDE use Summon with mandatory TicketTerms, then Explained to return the driver's documents.

The opt-in sequence uses the existing StopDirector and Simulation, including traffic violation assessment, officer availability, camera lifecycle, document status and persistent citations. Existing callers of startTrafficStop retain immediate dialogue. Rebuild consumers for the new public layouts.

## Authority and evidence

The principal reference is [Acton Police Policy 5.01, Motor Vehicle Stops, pp. 4–6](https://www.actonma.gov/DocumentCenter/View/10996/501-Traffic-Enforcement#page=4). Numbers below refer to its initiation, approach and driver-contact subsections. R refers to [Rodriguez v. United States, 575 U.S. 348, 355](https://www.law.cornell.edu/supremecourt/text/13-9972) on ordinary records inquiries. P refers to [Prince George's County Routine Traffic Stop Handbook](https://www.princegeorgescountymd.gov/boards-commissions/police-accountability-board/routine-traffic-stop-handbook) on document return.

These are policy-informed game behaviors. The ordering, routing, labels, authored lines, gestures, pauses, acknowledgment events and retry logic are design choices. No BWC timing study was performed. Different jurisdictions may use other procedures. A visual trunk check has no touch or search implication. Each host should use its own enforcement rules, avoid prolonging a concluded stop and send only observed information.

## Driving an encounter

```cpp
using namespace civic_sentinel::high_risk;
StopDirector director(city, "stop-27", "Alpha");
if (director.beginRoutine(observation, now)) {
    // After the officer verifies the observed violation
    director.advanceRoutine("Verified", now);
}
```

Use a dedicated director per encounter with a registered police officer. Feed actual observations and advance only on confirmed events. Guard names are case-sensitive. At REPORT the host supplies location, vehicle and phonetic_plate in Slots, using “unknown” for unavailable information. Wait for radio receipt before Delivered. At SITE, SiteSafe opens the core traffic stop and triggers recording under existing camera rules. Blocked returns to side selection. Mark Shown only when the officer receives the license. Use ReturnHeld during review if ending contact while holding documents. Cleared is for no documents held. Provide a unique case ID and fine to `advanceRoutine("Cite", now, id, fine)` only when authorized. A warning creates no citation. Reentered closes the stop.

A timeout, passive resistance or generic compliance alone cannot confirm a particular action. Explicit flight or imminent danger through react hands control to the assessment layer. Switch the host to that layer and handle the open core stop. Supervisor requests and diversion also leave routine control. The Simulation snapshot preserves core records. The live director, animation, held-property flag and worker queues are session-local. Restore those through the host or resume with the core APIs.

## Motion and speech

Use [the motion guide](MOTION_VOICE.md) and [executable test](../examples/dispatch_game/motion_voice.cpp). In the existing high_risk namespace select Layer::Routine on WorldStimulus, supply mic, face, hands and model-space anchors keyed by the active stack's gaze and dominant fields. Set additiveWeight and bind authored keys with bindClip. For example, Type targets the terminal keyboard and ReturnCard targets the handoff point. Missing explicit right-hand targets leave the sampled pose or tension fallback. A direction target or a named clip does not navigate the officer or operate a vehicle. Confirm physical completion from your host.

On state entry use lookup(director.current(Layer::Routine)). Skip synthesis for empty patterns. Pre-render on a worker with a copy of director.routineSlots(context), then submit via actor.speakRoutine(context, stress, rate, renderedProvider) on the simulation thread. Check its bool result and retry when the channel is ready. Tick each frame, copy the audio event once and wait for actual playback and interaction before advancing. The host owns delivery acknowledgments and elapsed time. StopDirector owns speech cooldowns. The real-asset test uses Pab walk and curl fallback tracks and a local VITS model. Dedicated police animation assets are not distributed.

## Event reference

| State suffix | Action | Accepted event → next suffix | Source |
|---|---|---|---|
| VERIFY | Confirm observed violation | Verified → REPORT | 1c |
| REPORT | Notify dispatch | Delivered → SITE | 1a |
| SITE | Choose pull-over location | SiteSafe → SIGNAL | 1b |
| SIGNAL | Signal vehicle to stop | Stopped → PARK | 1e |
| PARK | Secure stopped cruiser | Parked → LIGHT | 1e |
| LIGHT | Check illumination | NoGlare → ROUTE | 1f |
| ROUTE | Choose approach side | DriverClear → DRIVER, PassengerClear → PASSENGER | 2b |
| DRIVER | Approach on driver side | AtRear → TRUNK, Blocked → ROUTE | 2b |
| PASSENGER | Approach on passenger side | AtRear → TRUNK, Blocked → ROUTE | 2b |
| TRUNK | Observe trunk exterior | Observed → REAR | 2a |
| REAR | Check rear seat visibility | Checked → GREET | 2a |
| GREET | Greet the driver | Heard → REASON | 3a5 |
| REASON | Explain observed grounds | Explained → LISTEN | 3a1 |
| LISTEN | Hear driver account | Heard → LICENSE, Distress → CALM, Withdrawn → RELEASE | 3d |
| CALM | Reassure distressed driver | Ready → LISTEN | 3b |
| LICENSE | Request license | Shown → REGISTRATION, Wallet → SEPARATE, Refused → REVIEW | 3a6 |
| SEPARATE | Decline wallet | Separated → LICENSE | 3a7 |
| REGISTRATION | Request registration | Presented → RECORDS, Refused → REVIEW | 3a6 |
| RECORDS | Check records | Verified → DECIDE, Mismatch → REVIEW | R |
| REVIEW | Clarify document discrepancy | Retry → LICENSE, Cleared → RELEASE, ReturnHeld → RETURN | 3d |
| DECIDE | Select disposition | Warn → WARNING, Cite → CITATION, Clear → RETURN | 3a2 |
| WARNING | Deliver warning | Explained → RETURN | 3e1 |
| CITATION | Explain civil citation | Explained → RETURN | 3e2 |
| RETURN | Return submitted documents | Returned → RELEASE | P |
| RELEASE | Release and monitor reentry | Reentered → Done | 3f |

See [the C++ catalog](../include/civic_sentinel/policy/routine_catalog.inc) for the complete per-state clips, gaze, hand targets, triggers, dialogue, routing and transitions.
