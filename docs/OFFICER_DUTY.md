# Officer duty and high-risk vehicle stops

## Try the Windows package

```powershell
.\bin\officer_shift.exe
.\bin\officer_shift.exe --untimed
.\bin\officer_shift.exe --verify
.\bin\vehicle_follow.exe --runner
.\bin\dispatch_voice.exe voice-example.wav
```

Match each number and press Enter. Standard play allows half a second per prompt. Untimed play removes the deadline. Verify drives the prompts deterministically. The example supplies fictional observations, an agreed witness address and a surrender. Its host controls the later travel and booking steps. The speech example uses the local Windows SAPI voice and writes to the provided output file. Use a new filename.

Link `CivicSentinel::civic_sentinel` using CMake. The two public entry points below have no engine dependency. Only the optional Windows speech example requires MSVC and SAPI.

## Play a legitimate officer

```cpp
#include <civic_sentinel/core/officer_shift.hpp>
using namespace civic_sentinel;
OfficerShift shift(city, officerId, {.rounds=4, .spacing=12, .window=3,
                                     .untimed=false, .seed=42});
```

The host binds one trusted session to a real roster member. The same actor participates in regular dispatch. A uniform or claimed identity cannot confer this role. The simulation has no global protagonist. The host must authenticate human control, supply authoritative positions and clock, and drive movement and animation. Keep low-level Simulation calls server-side. They remain available for existing NPC and custom integrations.

Call begin(task, incidentId, subjectId, tick). Present prompt() to the controller and map four accessible inputs to symbols 0 through 3. The opens and closes ticks are inclusive. The sample clock uses 100 ms per tick. Advance poll(now) even without input. Call press(symbol, now) on input. Continue means another step remains. Passed grants a single result for the same task, actor and subject until the deadline. Missed, Expired or Interrupted grants nothing. An invalid input is rejected. Interrupt a pending action if the host cancels the scene. The PRNG seed is for reproducibility, not security.

| Task | Required game facts | Consume a passing check |
|---|---|---|
| BlendIn | Available roster member with valid matching agency credentials and undercover authorization. Empty incident ID and a host-observed NPC as subject. | blendIn(now) lowers only that observer's suspicion by 0.25. A miss or timeout raises it by 0.5. At 1.0 the observer challenges the disguise and further attempts with that NPC are blocked. |
| Interview | Assigned officer has arrived for this witness's pending visit. | interview(contact, now) applies the normal willingness, privacy, comprehension and refusal rules. |
| Restraint | Active assignment, matching subject and officer, and surrender already recorded. | detain(now) attempts the existing Surrendered to Detained transition. A miss leaves surrender unchanged. |

Use shift.contact(incidentId, report) for a fresh, independently observed conduct review. A positive result begins contact only. Follow the [existing custody and stop workflow](CITY_CAMERAS.md). The check cannot turn peaceful conduct into an arrest. Pass the physical outcomes of negotiation, surrender, transport and booking to transitionCustody. See [the complete shift](../examples/dispatch_game/officer_shift.cpp).

## Agency staffing

Suspension and termination use the existing [Internal Affairs workflow](INTERNAL_AFFAIRS.md) and decideDiscipline after a corroborated finding. The default policy suspends for 120 ticks, demotes at two sustained findings when rank permits and terminates at three. Overturned findings do not count. Appeals remain available through fileAppeal and resolveAppeal.

Use layOffOfficer(subject, commander, LayoffReason::FundingCut, tick), Reorganization or ReducedWork for a non-disciplinary separation. An available same-agency captain or higher must outrank the subject. Close active assignments and outstanding appeals first. The subject retains rank, case history and equipment ownership, loses duty privileges and stops recording. recallOfficer(subject, commander, tick) requires command authorization, closes the layoff record and restores prior availability. An already off-duty employee stays off duty. No automatic payroll, seniority selection or workforce budget is simulated. The separation concept draws on [Pocatello police administrative rules, layoff section](https://pocatello.gov/DocumentCenter/View/5059/Police-Administrative-Rules-PAR-FY2024-PDF#page=17). Rank thresholds and recall mechanics are game rules.

## Domain 3 controller

```cpp
#include <civic_sentinel/runtime/stop_director.hpp>
using namespace civic_sentinel::high_risk;
StopDirector stop(city, alertId, leadId, {.micKeyMs=180, .dispatchMs=750});
auto entry = lookup(State::LE_TRAFFIC_FOLLOW_OBSERVED);
auto branch = next(entry->state, "CoverPresent");
```

The [25 entries](HIGH_RISK_CATALOG.md) are also [C++20 constexpr data](../include/civic_sentinel/policy/high_risk_catalog.hpp). Role, animation stack, voice, five reaction edges and named guards are typed or addressable. The human-readable sensor formulas, safeguards and geometry are host contracts. They are not a scripting language. Use host collision, visibility, navigation and policy facts. No agency-wide numeric positioning standard is implied.

- Start a verified follow through beginStolenVehicleFollow. The controller stores one current task per Geometry, Assessment, Administration and Coordination layer. Use enter(state, role) to validate a role and start a task, observe(layer, guard) after establishing a named condition, and react(layer, signal) for an observed reaction. Signals suggest presentation transitions only. A cross-layer transition updates the destination layer. Use next directly to inspect external handoffs such as Resume, ForceReview or MedicalHandoff. The host must validate the interrupted task before resuming. The table never grants force or custody authority.
- For delayed cover, speak LE_TRAFFIC_FOLLOW_OBSERVED with unit_id equal to leadId, direction and street. Submit its result to queueCover. Call deliverCover(audioMs, simTick, received) at or after line.endsMs plus dispatchMs. A lost transmission consumes the request without assigning backup. Resynthesize and retry when the radio channel is available. Use this path in place of direct requestCover. Existing camera alerts and ordinary core calls retain their original timing.
- Use signal(risk, siteSafe, tick) and exits(observedCar, driverFirstRoster, tick) for authoritative decisions. Use respond for changes in compliance or separately established threat. A surrender clears protective posture immediately when the threat ends. Report physical exits and secured occupants separately. Use the existing split response for a runner. A reaction edge alone never starts a chase.
- Map animate to an ActionRuntime with a real IExecutionAdapter. Pump update and report completion for the base sequence and its /upper sibling. The two independent animation resources allow concurrent blending. Stop outdated clips through cancel. Rig masks, locomotion samples and joint limits are adapter work. solveArm returns three column-major model frames in meters with local positive X along the segment. Use a non-collinear pole point. An unreachable target is clamped to arm reach. Invalid or singular poses return nullopt. Convert frames through the host bind pose before skinning. No ozz library, rig or motion clips are bundled.
- speak accepts a synchronous licensed SpeechProvider returning normalized mono float PCM at the requested sample rate. Use a worker with serialized controller access if synthesis is slow. The provider receives expanded plain text and stress-adjusted rate and pitch. Schedule playback at startsMs. The controller applies radio filtering and an end tone where requested. Local spatialization, playback interruption and subtitles belong to the host. SAPI approximates pitch and rate. The voice template for a camera failure is gated by cameraFault. Use the actual recorder acknowledgment for recording status.
- Pause ranges of 1.5 to 4 seconds, keying delay, voice lines, animation cues and geometry tolerances are gameplay settings. The [Nazario opinion](https://www.ca4.uscourts.gov/opinions/231620.P.pdf#page=6) describes conflicting instructions and observed delays in a particular recorded encounter. It was used as a failure case. No independent frame-by-frame footage analysis or universal reaction-time measurement was performed.

Snapshot v20 includes layoffs and coverSuspicion. Recreate transient shifts and directors after restore. Cancel pending prompts, unacknowledged audio and animation work and rebuild from authoritative simulation state. The controller does not snapshot pending audio, prompt progression or seed position. See [duty integration tests](../tests/core/duty_tests.cpp) for input timing, radio failure, pose, role and authority checks.
