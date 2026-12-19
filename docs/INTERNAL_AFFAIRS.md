# Internal Affairs, footage review and appeals

## Suspension and case correction

The [North Plainfield internal affairs policy](https://www.police.northplainfieldnj.gov/all-forms-documents/divisions/internal-affairs-documents/complaint-info-and-forms/52-early-warning-system-policy/file#page=49) describes written reasons and supervisory authority for suspension. The [Bronx DA's 2021 report](https://www.bronxda.nyc.gov/downloads/pdf/annual-reports/2021-Bronx-DA-annual-report.pdf#page=24) describes auditing prior cases and seeking court relief where prosecutions materially relied on a compromised officer. ALESF models a fictional jurisdiction. Roles, thresholds and outcomes below are simulation choices.

### Recording issued actions

Use the authoritative simulation thread. While a stop is active, call `recordTrafficAction(caseId, driver, officer, TrafficAction::Citation, grounds, now)` when a ticket is issued. Use a unique ID for each action. A recommendation to cite does not issue a ticket. For a confirmed arrest call the same API with TrafficAction::Arrest while the matching civilian is Detained for the traffic incident, before transport or booking. Detention alone never creates an arrest record. Warrant custody is excluded.

Read `trafficCases().at(caseId)` for the action and its investigationId. Each stop's trafficCaseIds survive archival. The case starts Recorded with a closed investigation. Keep the ID stable when synchronizing host records.

### After a completed pattern review

The pattern ID is the original IA case ID. At least one earlier supporting finding is required. Each call returns false when ineligible. Use a separate reason for every action.

1. An available, nonconflicted same-agency IA commander can call `suspendForPattern(patternId, commander, reason, now)`. Normal rank and stand-down checks apply. Hand off active duties first. This action uses the configured suspension duration, occupies the original case's single discipline slot, and supports expiration and appeal. Do not also impose progressive discipline for that same case.
2. The original IA investigator can call `reopenTrafficCase(patternId, investigator, caseId, reason, now)` for a recorded action issued by the subject on a reviewed stop. The associated investigation becomes active and records the review item ID and reason. Suspension is independent of case correction.
3. Grant `Officer::trafficReviewAuthority` explicitly to a separate same-agency reviewer in the host. Only this reviewer may call `resolveTrafficCase(caseId, reviewer, TrafficCaseState::Dismissed, ruling, now)` or use Upheld. The investigator, issuing officer and affected driver cannot decide. Missing, unclear or contrary evidence on that stop cannot justify dismissal through this pathway. Leave a case open if evidence is incomplete.
4. Consume CitationDismissed, ArrestInvalidated and TrafficCaseUpheld using primaryId for case ID and secondaryId for driver ID. A dismissed arrest releases its matching custody record, including a booking. A subsequent unrelated hold remains in place. An officer's successful appeal does not undo relief. [Dismissal notices, refunds and record clearing](CIVILIAN_RELIEF.md) apply automatically inside ALESF. The host handles external economies, court records and physical release.

Snapshot v14 adds trafficCases, stop links, custody references, reviewer authority and pattern suspension reasons. For old snapshots initialize new fields to their defaults. Older stops have no inferred enforcement actions.

Run the standalone example with two earlier clips. Each prior stop in this mode has an example citation. A completed review with a repeated concern opens suspension and individual case prompts.

```powershell
bin\footage_viewer.exe current.rgba --stop --prior earlier1.rgba --prior earlier2.rgba --remedies
```

## Reviewing earlier stops

The [PERF camera recommendations](https://www.nyc.gov/assets/nypd/downloads/pdf/public_information/body-worn-cameras-perf-report.pdf#page=74) discuss authorized video review where misconduct allegations recur. The [COPS Office guide to vehicle-stop data](https://portal.cops.usdoj.gov/resourcecenter/content.ashx/cops-w0242-pub.pdf#page=173) describes why a pattern merits contextual review. The eligibility and repeat flag below are simulation rules.

**Archive.** Supply `TrafficStop::statedReason` at initiation. On StopArchived, primaryId identifies the archive entry, secondaryId identifies the initiating officer even after takeover, and detail carries the mediaKey. Keep an immutable segment per stop in host storage, keyed by mediaKey and recordingId. A previously bound roadside clip retains its original key and frame count. For other clips use the archive key and stop time range to isolate the relevant portion of the recording. Do not expose an entire shift. The host controls media retention. The library keeps metadata for all completed stops, including repeat drivers, in stopHistory(). These are trusted server APIs. Keep raw snapshots and archives private.

**Eligibility.** When finishInquiry corroborates a false-stop referral with earlier stops, PatternReviewAvailable identifies the case and investigator. After the event callback returns, call `beginPatternReview(caseId, investigatorId, now)`. Only the original available IA investigator can open this review. The SDK reserves that investigator until completion. One review per case includes all stops by the initiating officer that began earlier and ended by the start of the triggering stop. A later stop, the triggering stop itself and other officers' stops are excluded.

**Playback.** Find the case in patternReviews(). Each entry in its stops vector references `stopHistory().at(item.archiveIndex)`. Inspect stated grounds, document status and any recorded accounts. For a recorded item without a frame count, call `attachFootage(item.id, VideoSource::Body, clip.recordingId, clip.wearerId, frames, now)`. Use item.id with the normal open, read, confirm and recordVideoFinding calls. FrameReader receives the original archived mediaKey. Progress starts at zero for each item. If the recording expired before attachment, call `noteMissingHistory(item.id, investigatorId, reason, now)`. Stops with no initial recording are already marked unavailable. For a bound but unreadable recording use Unavailable after opening.

**Findings.** Supports means the investigator sees evidence of the same misconduct. Contradicts, Unclear and Unavailable remain separate. Inspect `review.summary()` for counts. A corroborated triggering case plus at least one earlier supporting finding sets repeated(). This flags a concern for follow-up. It creates no additional disciplinary finding. Call `finishPatternReview(caseId, investigatorId, notes, now)` after every item has a disposition. The SDK stores the conclusion, emits PatternReviewCompleted and releases the investigator.

Snapshot v13 saves the archive and reviews. Initialize both vectors empty for older saves. Previously overwritten stops cannot be recovered. Reattach the frame reader after loading into a new simulation.

For a Windows example, supply fictional silent RGBA8 recordings at 640×360 and 10 fps.

```powershell
bin\footage_viewer.exe current.rgba --stop --prior earlier1.rgba --prior earlier2.rgba
```

The example enters the earlier-stop review when a supervisor refers the stop and IA corroborates the allegation. The reviewer supplies judgments. The SDK does not classify pixels.

## False grounds for a stop

During a [roadside review](PANIC.md#roadside-review), the assigned supervisor can choose a combined release and referral before or after taking command. Use this call **instead of** ending the stop first.

```cpp
auto caseId = city.releaseAndReferFalseStop(
    driverId, supervisorId, "The vehicle stopped before the line.",
    "The officer acknowledged the stop on camera before denying it.", now);
```

The officer must have affirmed the grounds, the driver must have given an account and the supervisor must have reviewed the complete segment and recorded Contradicts. The host supplies the supervisor's stated basis for suspecting intent. Empty reasons, missing media, duplicate requests, unauthorized actors and blocked releases return nullopt. A supervisor can still use ordinary release for a possible mistake. Other complaints remain available even if a driver declines to speak.

On success, the driver leaves and an IA case waits for an independent investigator. The returned ID also appears in StopReview.referralId. The investigation stores both original statements with speaker IDs and timestamps. ConductReferral.allegation holds the supervisor's rationale. Its stopSource stores the review ID, review and referral times, camera notes and release reason. The investigation outlives replacement of the driver's latest stop.

Keep the original frozen segment in host storage when FootagePreserved fires. Call tick, then use the assigned investigator and **IA case ID** for openFootage, readFootageFrame, confirmFramePresented and recordVideoFinding. The SDK authorizes the investigator and passes the original review ID and recording ID to FrameReader for that clip. Additional clips use the case ID. No second attachment is necessary. IA starts at frame zero. Supports now concerns suspected dishonesty. An inconclusive result can close the inquiry. A separate eligible commander handles discipline.

Snapshot v12 adds optional stopSource and a referralId on the review. For older snapshots leave these fields empty. Keep the media accessible across saves. The Windows --stop example offers option 3 after a contradictory finding and lets the user replay as IA. This example uses one host process and fictional accounts.

[Hampton Police policy 801](https://www.hampton.gov/DocumentCenter/View/38004/801-Internal-Affairs-Complaints--Investigations-PDF#page=5) describes supervisory review of evidence including camera recordings and statements. [Verona Police's code of conduct](https://www.veronawi.gov/DocumentCenter/View/4219/Code-of-Conduct#page=6) addresses knowingly false verbal reports. The combined decision and evidence requirements are game rules.

## Automatic recording and random review

For an active stop, see [roadside review](PANIC.md#roadside-review). Its video finding addresses the justification for the stop. It does not adjudicate misconduct or replace a complaint.

With `AgencyPolicy::autoRecord` enabled by default, traffic stops, supervisor arrival, apprehension, pursuit and custody activate recording. Use `beginPursuit(context, now)` and `endPursuit(officerId, now)` for actual pursuit participation. Planning a tactic has no camera effect. Close each overlapping activity separately. Automatic recording ends after the last activity. Manual recordings remain under manual control.

1. Start and finalize host capture on BodyCameraStarted and BodyCameraStopped. The officer and recording IDs are primaryId and secondaryId. Keep timestamps monotonic. Store the footage separately from the snapshot.
2. Each closed police recording is eligible, including manual ones. The SDK uses recording ID and agency auditSeed for reproducible selection. Set auditPercent from 0 to 100. The default is 10. On AuditSelected retain the clip and bind it with `attachFootage(auditId, VideoSource::Body, recordingId, wearerId, frameCount, now)`. Without media the audit waits without reserving staff.
3. Call tick. AuditAssigned identifies the audit and available higher-ranked supervisor. Use the personal playback calls below with the audit ID and assigned supervisor. Supply notes and a finding after playback. Supports opens a new IA case with the optional final Misconduct argument to recordVideoFinding, defaulting to SupervisorObservation. Contradicts, Unclear and Unavailable close without referral. Unavailable documents missing media and allows incomplete playback.
4. Read `cameraAudits()` for the referralId. Supply the same media under that case ID. A separate investigator starts from frame zero. A referral alone imposes no discipline.

On Windows run `footage_viewer.exe clip.rgba --audit` with raw 640×360 RGBA at 10 fps. This example forces selection for one traffic stop and prompts for a supervisor finding. Add `--verify` for offscreen rendering with no finding.

The activation model draws on [DOJ guidance](https://portal.cops.usdoj.gov/resourcecenter/content.ashx/cops-p296-pub.pdf#page=52). The [Illinois 2023 report](https://www.ptb.illinois.gov/media/1849/2023-body-worn-camera-report-final.pdf#page=13) describes random supervisor sampling. The per-clip percentage is a game setting.

## Complaint intake

Use one trusted simulation thread. All incoming actor IDs, event times and permissions must come from authoritative game state. Do not expose raw snapshots or host callbacks to untrusted clients.

| Entry point | Effect |
| --- | --- |
| `fileComplaint(civilian, subject, reason, statement, eventAt, filedAt)` | Records an allegation and routes it to the subject's agency. A civilian complaint alone cannot corroborate misconduct. |
| `reportExcessiveForce(encounter, witness, statement, now)` | Links an officer's direct report to an existing apprehension. Use `endApprehension` after the encounter ends. |
| `neglectCall(officer, now)` | Records deliberate abandonment en route, reopens the slot and excludes that unit from reassignment to this call. Use travel interruptions for crashes and delays. |
| `submitArrivalReport(officer, claimedArrival, now)` | Compares the report to current dispatch status. A discrepancy opens an inquiry. Intent remains a decision for the reviewer. |
| `stopBodyCamera(officer, now)` | Logs the recording interval. During an assignment or traffic stop it also opens an inquiry. Pass true as the third argument for an authorized stop. |

Call tick for supervisor intake and IA assignment. Read the caseId and investigatorId from referrals(). Dispatch records can corroborate abandonment, a reported status discrepancy or deactivation. They do not automatically establish a violation. Complaints about other forms of report falsification can use Misconduct::FalseReport with a statement and supporting video.

## Personal review is the default

Only the assigned IA investigator can open, read and acknowledge frames on a reviewing case. The SDK treats the host as the trusted source of playback acknowledgments. It cannot detect a human's attention. Use the same interface for an NPC at a review terminal or a human-controlled investigator.

1. Call `attachFootage(caseId, source, recordingId, ownerId, frameCount, now)` after supervisor intake. Body recordings must have a logged start and stop covering the alleged event. For Dash, Security and Civilian, verify provenance and times in the host. Bind immutable case-specific segments before opening. Attach every relevant clip before closing the case.
2. Supply `setFrameReader` with a callback taking case ID, recording ID and a zero-based index. Return the requested decoded RGBA8 frame or std::nullopt while loading. The core accepts dimensions from 1 to 8192. Cache decoding work outside the simulation thread.
3. Call `openFootage` as the assigned investigator. Read one frame via `readFootageFrame`, display it, then call `confirmFramePresented` with the same case, actor, recording and frame index. Advance ticks between presentations. Unacknowledged frames are retried. No seek-to-end shortcut is available.
4. Call `recordVideoFinding` on a later tick with Supports, Contradicts or Unclear and written notes. Unavailable logs a missing clip without contributing evidence. It cannot corroborate a complaint. The SDK records the investigator, open time, frame progress, review time and notes.
5. On a later tick call `finishInquiry(caseId, investigator, corroborated, notes, now)`. Every attached clip must be accounted for. Corroboration requires supporting video or a documented operational discrepancy. The investigator must weigh conflicting evidence. An inconclusive decision remains possible.

Snapshot v10 includes recording ownership, pursuits, supervisor arrivals and audits alongside intervals, review progress, decisions and appeals. Rebuild consumers. For older saves default new fields and treat existing recordings as manual. Reattach the reader to a new simulation and keep source media in host storage. The SDK does not encode or archive media files.

### Windows playback example

The [viewer](../examples/dispatch_game/footage_viewer.cpp) plays a silent 640×360 RGBA8 stream at approximately 10 fps in a standalone demonstration case. It prompts for a finding and notes after playback. The case lasts for the process lifetime. Example conversion with FFmpeg installed, from the extracted SDK directory:

```powershell
ffmpeg -i input.mp4 -vf "fps=10,scale=640:360" -pix_fmt rgba -f rawvideo review.rgba
.\bin\footage_viewer.exe review.rgba
```

Add `--verify` to render offscreen without issuing a finding. Raw clips consume roughly 9 MB per second. Production hosts can supply decoded frames from compressed storage.

## Appeals

Use `fileAppeal(subject, caseId, grounds, now)` once for the latest sustained action. Pending appeals block further discipline decisions for that officer. Existing sanctions continue. An available independent supervisor from the same agency uses `resolveAppeal(subject, caseId, reviewer, result, ruling, now)` on a later tick. The accused, witnesses, intake supervisor, investigator and original commander are excluded.

Upheld preserves the sanction. Overturned reverses rank loss, suspension or termination, retains the original decision for audit and removes its contribution to future progressive discipline. Separate criminal custody remains in force. Only the latest decision can be appealed. There is no partial reduction or second appeal.

This fictional workflow draws from [Grand Rapids complaint procedures](https://www.grandrapidsmi.gov/departments/police-department/file-a-report/citizen-complaint-procedure-guide/), [North Plainfield IA policy](https://www.police.northplainfieldnj.gov/all-forms-documents/divisions/internal-affairs-documents/complaint-info-and-forms/52-early-warning-system-policy/file#page=15), [camera access controls](https://www.police.northplainfieldnj.gov/all-forms-documents/divisions/120-go-16-01-body-worn-camera-policy-redacted/file#page=20) and [Irvine's appeal procedure](https://cityofirvine.gov/sites/default/files/legacy-documents/civica-35760-ipma-mou-jan-2026.pdf#page=45).

## Optional legacy bribe simulation

The following examples explicitly set `AgencyPolicy::simulateBribeReview = true`. This permits automated review only for the original witnessed-payment workflow without attached frame streams. Leave the flag off for personal review.

The [standalone example](../examples/dispatch_game/internal_affairs.cpp) runs with the [installed or embedded SDK](RESPONSE.md). Run the internal_affairs executable or the witnessed_payment CTest.

## What an officer knows

The original two-argument offerBribe records a successful payment in the simulation audit log. Officers do not read that log. For a witnessed exchange, the authoritative host supplies perception at the time of the offer. Report each observer once. A witness confidence in (0, 1] records a personal observation and queues a report. Zero allows camera evidence without a personal statement. A subject cannot testify as an independent witness against themselves.

```cpp
// Register the officers and start an eligible traffic stop first.
city.startBodyCamera("unit-8", "shift-1/8", 1);
auto accepted = city.offerBribe("driver", 3, {
    {"unit-8", .75, CameraView::ExchangeVisible}
});
city.stopBodyCamera("unit-8", 4);
```

Check the optional result. An empty value indicates an invalid or ineligible interaction. False means refusal. True ends the stop and records the referral. No witnesses means no automatic investigation even if a camera captured an event. Only officers who personally observed the exchange receive an encounter memory. Keep referrals, events, snapshots and investigation data server-side and filter them for each client.

## Review lifecycle

Call tick with increasing simulation times. Each pending referral advances at most one step per distinct tick. The subject's agency needs an available supervisor and a separate officer with internalAffairs set to true. Neither the subject nor a reporting witness can fill those roles. If staffing is insufficient the report waits. Eligible candidates are ordered by ID.

1. MisconductWitnessed identifies the witness and subject. At intake, MisconductReported links the new investigation ID to the supervisor. Each witness supplies a separate statement.
2. InternalAffairsAssigned reserves the investigator from dispatch. An active distress signal pauses that investigator's review.
3. FootageReviewed records one clip result per step. Read referrals() for recording ID, wearer, recording start, event tick, reviewer, review time and result. Inspect investigations().at(referral.caseId) once the case opens.
4. InternalAffairsFinding records Corroborated if at least one reviewed clip shows the reported exchange, otherwise Inconclusive. This describes evidentiary support for the exchange. It does not establish criminal intent or impose discipline. The investigator returns to availability.

## Legacy metadata review

Headless mode simulates what each camera recorded using the supplied CameraView. A camera must already be recording when the exchange occurs. An obstructed view contributes no confidence. The library stores evidence markers. It does not capture pixels, encode video, inspect raw images or store media files.

Use a unique recording ID per session. Wire BodyCameraStarted and BodyCameraStopped to the host recorder. On FootagePreserved, retain the recording segment at the event tick under the ID in primaryId. The wearer is secondaryId. Keep that media available after recording stops.

Register setFootageReviewer before the exchange to require host playback. Its callback receives the case ID, investigator ID, clip and event tick. Return std::nullopt while waiting for playback or a reviewer decision. Return CameraView::None for unavailable media, Obstructed for an unclear view or ExchangeVisible for a visible exchange. Review cannot upgrade an obstructed capture. The callback runs on the simulation thread. Use cached results and avoid mutating the simulation from callbacks.

Snapshot v7 retains recordings in progress, referral stages, case links and reviewed clip metadata. Rebuild C++ consumers. Older snapshots default to audit-only referrals. Reattach media providers on a new Simulation after restore. Pending clips marked for host playback wait for the provider. Persist media, encounter memory and host adapter state separately.

## Discipline and custody

Run [discipline](../examples/dispatch_game/discipline.cpp) or the progressive_discipline CTest. The host supplies a command decision after the hearing. The SDK selects the sanction and updates the roster.

```cpp
// Configure before addAgency. Values are simulation ticks and sustained counts.
pd.policy.discipline = {.suspensionTicks = 120, .demoteAt = 2, .terminateAt = 3};
// Once IA finishes, submit the authorized command decision.
auto action = city.decideDiscipline(caseId, commanderId, sustain, now);
```

Only a corroborated case can be sustained. Either completed finding can receive NotSustained. A case receives one original decision. The commander must be an available supervisor of at least the subject's rank in the subject's agency. The subject, investigator and witnesses cannot decide the case. An empty result means no decision was applied. Retry after active work, distress or an existing suspension clears.

The defaults above suspend on the first sustained finding, demote one grade on the second and terminate on the third. At the rank floor, suspension replaces demotion. Set both count thresholds to 1 for dismissal on the first sustained finding. Counts and durations must be positive, with termination at or after demotion. The model counts sustained cases in decision order. Unreviewed referrals and unsustained allegations do not count. All corroborated referral categories can enter this process.

Read Officer::discipline for the case, commander, prior count, decision time, ranks and suspension deadline. Suspension and termination take officers off duty. Call tick to expire suspensions. A previously available officer returns only when all restrictions clear. Terminated officers remain in the registry for historical records. Listen for DisciplineDecided and SuspensionExpired. The host supplies hearing presentation and appeal rulings.

### Independent warrant service

The authoritative server must validate a separate fictional court order and confirm subject location. Use an IncidentKind::Crime incident with a unique warrantId and the corroborated reviewCaseId. Supply these from trusted game state. The SDK checks linkage and uniqueness. It does not issue orders or authenticate a court.

1. Call reportIncident and dispatch. The accused, witnesses and investigator are excluded from the response.
2. Report arrival through updateTravel. After the host confirms physical contact and a valid order, call arrestOfficer(caseId, warrantId, arrestingId, incidentId, now). The officer enters Detained custody. No prior discipline count authorizes this transition.
3. Use transitionCustody to release from detention or progress through Transporting to Booked. Resolve the crime incident after release or booking. Booking keeps the subject unavailable. As with existing civilian custody, a subject has one custody record. Repeat booking and post-booking corrections are outside this workflow.

Snapshot v8 adds administrative history, rank changes, overlapping restrictions and warrant links. Rebuild consumers and initialize new fields to C++ defaults when migrating older saves.

## Policy references

[NYPD disciplinary guidelines](https://www.nyc.gov/assets/ccrb/downloads/pdf/about_pdf/NYPD-matrix-2022.pdf#page=14) describe consideration of prior discipline. [Provo's policy manual](https://www.provo.gov/DocumentCenter/View/7222/PD-Policy-Manual-1-7-26pdf-#page=427) lists suspension, demotion and termination. [Philadelphia's oversight commission](https://www.phila.gov/2023-10-20-information-on-administrative-prosecution-of-ppd-officers/) describes separate administrative and criminal processes. The thresholds and warrant workflow are fictional game rules.

[Henrico County Police code of conduct](https://henrico.gov/public-data/code-of-conduct/) describes reporting witnessed violations to a supervisor. [Cambridge Police Policy 26-5](https://www.cambridgema.gov/-/media/files/policedepartment/policies/2025policies/wdpolicy265internalaffairs.pdf#page=3) describes supervisory complaint intake. [DOJ body-camera program guidance](https://bja.ojp.gov/sites/g/files/xyckuh186/files/media/document/perf-implementingbwcprogram2014.pdf#page=28) discusses access and auditing. Staffing, time steps and the two findings above are fictional simulation rules.
