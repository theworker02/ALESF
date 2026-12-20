# ALESF officer behavior audit

This is the original baseline. See [implementation progress](OFFICER_BEHAVIOR_PROGRESS.md) for subsequent changes. The probe below now reports zero for both duplicate acceptance and completion, followed by three direction responses until an exit is confirmed.

**112 proposed changes** across the local C++ SDK. [Filter or import the CSV](OFFICER_BEHAVIOR_AUDIT.csv). Start with the two reproduced failures below.

| Domain | Partial | Missing | P0 | P1 | P2 |
|---|---:|---:|---:|---:|---:|
| [Duty and patrol](#duty-and-patrol) | 3 | 9 | 0 | 8 | 4 |
| [Dispatch and communications](#dispatch-and-communications) | 10 | 1 | 1 | 8 | 2 |
| [Traffic and roadside](#traffic-and-roadside) | 12 | 4 | 1 | 13 | 2 |
| [Community and pedestrian contact](#community-and-pedestrian-contact) | 6 | 7 | 0 | 10 | 3 |
| [Emergencies and scenes](#emergencies-and-scenes) | 8 | 4 | 1 | 10 | 1 |
| [Investigations and evidence](#investigations-and-evidence) | 9 | 4 | 1 | 8 | 4 |
| [Custody and justice](#custody-and-justice) | 19 | 1 | 3 | 14 | 3 |
| [Runtime and policy](#runtime-and-policy) | 14 | 1 | 1 | 8 | 6 |
| Total | 81 | 31 | 8 | 79 | 25 |

## Recommended first changes

| Order | ID | Reason and acceptance boundary |
|---|---|---|
| 1 | X01 | A delayed callback can finish another action. Echo the sequence, step and attempt from the execution request. Keep the old API available to synchronous hosts. |
| 2 | J02 | Sustained surrender reverses progress. Distinguish continuing input from a completed physical action. Use X01 for exit and restraint confirmation. |
| 3 | J01 | The general custody entry point accepts a supplied stage. Separate trusted import from live custody requests and check the configured authority at entry. |
| 4 | J03 | The explicit officerAttacked flag selects DefensiveLethal. Give current danger a lifetime and a cancellation path across policy, controller and presentation. The compatibility boolean alone does not authorize this response. |
| 5 | Q01 | Dispatch currently assigns directly. Introduce optional offer expiry and acknowledgment for remote or human-controlled units. Preserve immediate assignment for synchronous games. |
| 6 | T13 | Termination must invalidate queued driving actions even when a host is slow. Build on X01 and require explicit stand-down receipt. |
| 7 | E05 | A recommendation for aid can outlive the responding unit. Use Q01 to keep one care obligation open across ambulance substitutions. |
| 8 | I07 | Implement I06 first. Case evidence needs an identity before two actors can transfer accountability safely. |

**First end-to-end scenario.** A pedestrian contact is interrupted by a medical emergency. The responding unit acknowledges, breaks down and is replaced. The original unit's late completion cannot report arrival. Relief accepts care and the initial contact ends or resumes on current grounds. Save and reload between replacement and acceptance. Assert exactly one responsible owner per open task, no invented observations, and no duplicate notices. This is a proposed integration test.

## Scope and interpretation

Working tree based on `7d7489e`, including local pedestrian, motion and court work. Line links refer to this checkout. Published packages may differ. I traced public interfaces, implementations in core, runtime and policy, catalogs, documentation and tests. I searched for adjacent behavior by concept and checked the nearest existing workflows. Host projects and proprietary asset implementations are outside this audit.

- **Implemented** in the evidence index means the named narrow operation exists. Coverage can be a decision, directed state, or persistence operation. A test link illustrates that area and does not certify every clause.
- **Partial** means some part of the requested workflow exists. The row describes what remains. **Missing** means I found no dedicated SDK workflow for that behavior. Its links identify neighboring code to extend. An incident enum, dialogue line or host-supplied fact alone does not establish an executed workflow.
- **P0** protects correctness or continuity across systems. **P1** completes common gameplay paths. **P2** adds variety and less frequent cases. Dependencies link to implemented operations in the evidence index. All row tests are proposals.
- Keep authority, contact thresholds, document requirements, permissions, check intervals, escalation, court rules and service capabilities in host policy. Use simulation ticks, scoped identities and replayable events. Host callbacks supply world facts, access, animation results and navigation. Unknown observations stay unknown. Exercise both permissive and restrictive profiles, duplicate delivery and save/resume boundaries whenever a change affects state.

## Documentation cross-check

[Duty](OFFICER_DUTY.md) describes optional skill tasks and host-driven travel. [Response](RESPONSE.md) and [panic](PANIC.md) cover replacement, priority and diversion. [Routine stops](ROUTINE_STOPS.md) and [traffic court](TRAFFIC_COURT.md) already support tickets and summonses with optional court data in snapshot v21. [Civilian relief](CIVILIAN_RELIEF.md) and [internal affairs](INTERNAL_AFFAIRS.md) cover remedies. [City cameras](CITY_CAMERAS.md) describes the stolen-vehicle path.

[Pedestrian encounters](PEDESTRIAN_STOPS.md) distinguish voluntary contact, detention and protective decisions. [Witness visits](WITNESS_VISITS.md) include follow-up. [High-risk catalog](HIGH_RISK_CATALOG.md) and [policy foundations](POLICY_FOUNDATIONS.md) include instructions and decisions that may still require host execution. [Field motion](FIELD_MOTION.md) and [motion and voice](MOTION_VOICE.md) describe presentation. No in-engine visual, audio quality, BWC timing or jurisdictional compliance claims follow from these tests.

## Evidence index

| Implemented slice | Current boundary | Source and test anchors |
|---|---|---|
| <a id="ev-duty"></a>Duty | OfficerShift checks eligibility and offers skill tasks. A shift calendar is separate work. | [officer_shift.cpp L7](../src/core/officer_shift.cpp#L7) · [duty_tests.cpp L224](../tests/core/duty_tests.cpp#L224) |
| <a id="ev-idle"></a>Idle | Timed idling and call neglect exist. They carry different intent from an approved break. | [personnel.cpp L5](../src/core/personnel.cpp#L5) · [panic_tests.cpp L91](../tests/core/panic_tests.cpp#L91) |
| <a id="ev-staff"></a>Staff | Suspension, layoff and recall change eligibility. | [discipline.cpp L38](../src/core/discipline.cpp#L38) · [discipline_tests.cpp L57](../tests/core/discipline_tests.cpp#L57) |
| <a id="ev-fleet"></a>Fleet | Vehicle registration, emergency equipment and recognition have actor checks. | [simulation.cpp L449](../src/core/simulation.cpp#L449) · [playable_tests.cpp L22](../tests/playable_tests.cpp#L22) |
| <a id="ev-dispatch"></a>Dispatch | Priority, agency, route cost and availability select units across services. An assignment immediately commits resources. | [simulation.cpp L912](../src/core/simulation.cpp#L912) · [response_tests.cpp L19](../tests/core/response_tests.cpp#L19) · [emergency_tests.cpp L15](../tests/core/emergency_tests.cpp#L15) |
| <a id="ev-travel"></a>Travel | Travel events cover arrival, disruption, replacement and return to service. | [response.cpp L10](../src/core/response.cpp#L10) · [response_tests.cpp L54](../tests/core/response_tests.cpp#L54) · [emergency_tests.cpp L64](../tests/core/emergency_tests.cpp#L64) |
| <a id="ev-cover"></a>Cover | Cover requests, status checks and partner verification are incident specific. | [officer_safety.cpp L27](../src/core/officer_safety.cpp#L27) · [officer_safety_tests.cpp L57](../tests/core/officer_safety_tests.cpp#L57) |
| <a id="ev-alarm"></a>Alarm | Business alarms, officer distress, false alarms and safe stop diversion have dedicated paths. | [panic.cpp L18](../src/core/panic.cpp#L18) · [panic_tests.cpp L32](../tests/core/panic_tests.cpp#L32) |
| <a id="ev-radio"></a>Radio | Structured transmissions and delivered knowledge exist. A broadcast alone is insufficient evidence of task acceptance. | [simulation.cpp L745](../src/core/simulation.cpp#L745) · [officer_safety_tests.cpp L39](../tests/core/officer_safety_tests.cpp#L39) |
| <a id="ev-observe"></a>Observe | Detection, traffic observations and violation assessment take host observations. | [simulation.cpp L886](../src/core/simulation.cpp#L886) · [simulation_tests.cpp L93](../tests/core/simulation_tests.cpp#L93) |
| <a id="ev-routine"></a>Routine | Signal, site, approach, reason, documents, warning, citation, return, release and report are directed states. A cue does not prove physical completion. | [routine_stop.cpp L61](../src/runtime/routine_stop.cpp#L61) · [routine_catalog.inc L77](../include/civic_sentinel/policy/routine_catalog.inc#L77) · [routine_catalog.inc L9](../include/civic_sentinel/policy/routine_catalog.inc#L9) · [duty_tests.cpp L131](../tests/core/duty_tests.cpp#L131) |
| <a id="ev-docs"></a>Docs | One document status per stop and a separate plate check. No itemized verification ledger found. | [simulation.cpp L1253](../src/core/simulation.cpp#L1253) · [simulation_tests.cpp L104](../tests/core/simulation_tests.cpp#L104) |
| <a id="ev-review"></a>Review | Supervisor arrival, accounts, footage, false-stop referral and pattern review have executable paths. | [stop_review.cpp L41](../src/core/stop_review.cpp#L41) · [stop_review_tests.cpp L260](../tests/core/stop_review_tests.cpp#L260) |
| <a id="ev-court"></a>Court | Optional ticket terms, summons, calendar, contest, payment, rescheduling, deadlines, testimony and decisions work for traffic cases. | [traffic_court.cpp L107](../src/core/traffic_court.cpp#L107) · [traffic_court.cpp L135](../src/core/traffic_court.cpp#L135) · [court_tests.cpp L86](../tests/core/court_tests.cpp#L86) · [court_tests.cpp L64](../tests/core/court_tests.cpp#L64) |
| <a id="ev-relief"></a>Relief | Wrongful traffic actions can be reopened and dismissed with refunds and notice acknowledgment. | [traffic_remedies.cpp L130](../src/core/traffic_remedies.cpp#L130) · [stop_review_tests.cpp L133](../tests/core/stop_review_tests.cpp#L133) |
| <a id="ev-follow"></a>Follow | ALPR verification, following, backup, ordered exits and runner separation have scenario coverage. | [stolen_vehicles.cpp L154](../src/core/stolen_vehicles.cpp#L154) · [vehicle_follow.cpp L117](../src/core/vehicle_follow.cpp#L117) · [foot_pursuit.cpp L48](../src/core/foot_pursuit.cpp#L48) · [city_camera_tests.cpp L101](../tests/core/city_camera_tests.cpp#L101) |
| <a id="ev-pursuit"></a>Pursuit | Policy and risk inform a pursuit plan. Camera sessions and grappler updates also exist. A plan is advisory. | [simulation.cpp L849](../src/core/simulation.cpp#L849) · [simulation_tests.cpp L79](../tests/core/simulation_tests.cpp#L79) · [camera_tests.cpp L67](../tests/core/camera_tests.cpp#L67) |
| <a id="ev-walk"></a>Walk | Voluntary approach, refusal, filming, identification, detention, protective checks, reassessment and release have distinct gates. | [pedestrian_stop.cpp L78](../src/runtime/pedestrian_stop.cpp#L78) · [pedestrian_catalog.inc L12](../include/civic_sentinel/policy/pedestrian_catalog.inc#L12) · [pedestrian_tests.cpp L22](../tests/core/pedestrian_tests.cpp#L22) |
| <a id="ev-conduct"></a>Conduct | Loud speech and conduct evidence feed review for a responding officer. | [conduct.cpp L4](../src/core/conduct.cpp#L4) · [emergency_tests.cpp L28](../tests/core/emergency_tests.cpp#L28) |
| <a id="ev-civilian"></a>Civilian | Compliance and recognition respond to supplied actor context. | [simulation.cpp L560](../src/core/simulation.cpp#L560) · [playable_tests.cpp L31](../tests/playable_tests.cpp#L31) |
| <a id="ev-plan"></a>Plan | Personality, hostages and medical needs inform response flags. Flags alone assign no scene tasks. | [simulation.cpp L1118](../src/core/simulation.cpp#L1118) · [simulation.cpp L573](../src/core/simulation.cpp#L573) |
| <a id="ev-govern"></a>Govern | Policy assessment and review outputs exist separately from scene execution. | [encounter_governance.cpp L5](../src/policy/encounter_governance.cpp#L5) · [encounter_governance.cpp L20](../src/policy/encounter_governance.cpp#L20) · [encounter_governance_tests.cpp L10](../tests/policy/encounter_governance_tests.cpp#L10) |
| <a id="ev-visit"></a>Visit | Scheduled witness visits require arrival and support privacy, refusal, interpreter need and revisions. | [witness_visits.cpp L115](../src/core/witness_visits.cpp#L115) · [witness_visit_tests.cpp L25](../tests/core/witness_visit_tests.cpp#L25) |
| <a id="ev-case"></a>Case | Investigations accept witness accounts and evidence entries. A string entry has no transfer lifecycle. | [simulation.cpp L617](../src/core/simulation.cpp#L617) · [simulation_tests.cpp L45](../tests/core/simulation_tests.cpp#L45) |
| <a id="ev-intel"></a>Intel | Individual claims, confidence and knowledge sharing influence threat assessment. | [simulation.cpp L695](../src/core/simulation.cpp#L695) · [simulation_tests.cpp L19](../tests/core/simulation_tests.cpp#L19) |
| <a id="ev-video"></a>Video | Camera activation and explicit footage presentation support findings and inquiry. | [footage.cpp L179](../src/core/footage.cpp#L179) · [camera_tests.cpp L120](../tests/core/camera_tests.cpp#L120) · [inquiry_tests.cpp L53](../tests/core/inquiry_tests.cpp#L53) |
| <a id="ev-contact"></a>Contact | Threat flags and compliance drive exit, restraint and protective responses. Repeated surrender toggles stages. | [simulation.cpp L786](../src/core/simulation.cpp#L786) · [simulation_tests.cpp L49](../tests/core/simulation_tests.cpp#L49) |
| <a id="ev-custody"></a>Custody | Contact, negotiation, surrender, detention, transport capability, booking and some releases are checked. Entry accepts a caller-supplied state. | [simulation.cpp L1341](../src/core/simulation.cpp#L1341) · [simulation.cpp L1395](../src/core/simulation.cpp#L1395) · [simulation_tests.cpp L117](../tests/core/simulation_tests.cpp#L117) |
| <a id="ev-runtime"></a>Runtime | Sequence steps reserve resources and support cancel and failure. Completion identifies only the sequence. | [action_runtime.cpp L177](../src/runtime/action_runtime.cpp#L177) · [action_runtime_tests.cpp L21](../tests/runtime/action_runtime_tests.cpp#L21) |
| <a id="ev-motion"></a>Motion | Director output feeds officer pose and audio. Host playback and physical contact remain separate. | [officer_sim.cpp L377](../src/runtime/officer_sim.cpp#L377) · [voice_synthesis_tests.cpp L7](../tests/audio/voice_synthesis_tests.cpp#L7) · [duty_tests.cpp L59](../tests/core/duty_tests.cpp#L59) |
| <a id="ev-save"></a>Save | Simulation snapshot and restore cover multiple case and dispatch records. External memory and live directors have separate owners. | [simulation.cpp L47](../src/core/simulation.cpp#L47) · [simulation.cpp L657](../src/core/simulation.cpp#L657) · [court_tests.cpp L67](../tests/core/court_tests.cpp#L67) · [response_tests.cpp L59](../tests/core/response_tests.cpp#L59) |

## Duty and patrol

| ID and behavior | Status and dependencies | Trigger → officer action → outcome | Edge case | Proposed test |
|---|---|---|---|---|
| **D01** Briefing | P1 Missing <br>[Dispatch](#ev-dispatch) | Shift opens → Read assigned bulletins and acknowledge revisions → Beat ready | Bulletin withdrawn | Withdraw before ACK and check no lead |
| **D02** Equipment checkout | P1 Missing <br>[Fleet](#ev-fleet) | Unit signs in → Check required radio and camera by serial → Ready or replacement queue | Shared kit | Race two signouts and grant one |
| **D03** Vehicle inspection | P1 Partial <br>[Fleet](#ev-fleet) · [Travel](#ev-travel) | Patrol car allocated → Record damage and equipment faults before departure → Restrict incompatible calls | Light fails alone | Allow foot duty and block required-light job |
| **D04** Foot beat | P1 Missing <br>[Dispatch](#ev-dispatch) | No assignment and walkable beat → Visit connected checkpoints on foot → Resume from last visited point | Inaccessible stairs | Close stairs and verify accessible route |
| **D05** Vehicle beat | P1 Missing <br>[Dispatch](#ev-dispatch) · [Travel](#ev-travel) | Cruiser ready → Select legal road legs and report progress → Complete circuit | One-way change | Reverse road access and reject invalid leg |
| **D06** Route adjustment | P2 Missing <br>[Travel](#ev-travel) | Event closes beat segment → Swap leg with adjacent unit → Coverage revised | Both units reroute | Check no duplicate ownership |
| **D07** Neutral observation | P1 Partial <br>[Observe](#ev-observe) · [Intel](#ev-intel) | Unusual activity observed → Log conduct and visibility before contact → Observe or open inquiry | Appearance alone | Vary unrelated identity fields and compare outcomes |
| **D08** Community presence | P2 Missing <br>[Walk](#ev-walk) | Scheduled public meeting → Check in and receive voluntary concerns → Return to beat or file report | Caller wants anonymity | Ensure anonymous concern creates no suspect identity |
| **D09** Authorized break | P1 Missing <br>[Idle](#ev-idle) · [Dispatch](#ev-dispatch) | Break window opens → Request coverage and set interruptibility → Unavailable until recalled | Distress call | Recall once without neglect mark |
| **D10** Shift relief | P1 Partial <br>[Staff](#ev-staff) · [Dispatch](#ev-dispatch) | Duty ends during assignment → Brief relief and await explicit acceptance → Transfer responsibility | Replacement declines | Retain outgoing owner until accepted |
| **D11** End-of-shift return | P2 Missing <br>[Fleet](#ev-fleet) · [Save](#ev-save) | Last task closes → Reconcile device and vehicle checkout → Sign out or flag discrepancy | Missing camera | Reload and preserve unresolved discrepancy |
| **D12** Fatigue relief | P2 Missing <br>[Idle](#ev-idle) | Workload crosses configured budget → Request relief and reduce optional tasks → Recover on approved rest | Interrupted rest | Credit elapsed rest only |

## Dispatch and communications

| ID and behavior | Status and dependencies | Trigger → officer action → outcome | Edge case | Proposed test |
|---|---|---|---|---|
| **Q01** Assignment receipt | P0 Partial <br>[Dispatch](#ev-dispatch) · [Radio](#ev-radio) | Dispatcher selects unit → Reserve pending receipt and acknowledge offer ID → En route or expire and requeue | Late acceptance | Accept expired offer after replacement and keep one unit |
| **Q02** Priority revision | P1 Partial <br>[Dispatch](#ev-dispatch) | Caller revises injury report → Reassess queue and notify current lead → Reprioritize unmet roles | Duplicate caller | Replay revision without extra units |
| **Q03** ETA update | P1 Partial <br>[Travel](#ev-travel) · [Radio](#ev-radio) | Travel delay changes estimate → Send bounded ETA from current route → Update dispatch board | No route estimate | Remove route and display unknown ETA |
| **Q04** Specialist request | P1 Partial <br>[Cover](#ev-cover) · [Radio](#ev-radio) | Scene requires interpreter or investigator → Request qualification and await response → Assign or queue capability | No qualified unit | Leave request visible and unfilled |
| **Q05** Scene roles | P1 Partial <br>[Cover](#ev-cover) · [Dispatch](#ev-dispatch) | Second responder arrives → Agree on lead and support roles → One contact officer | Simultaneous arrivals | Reverse event order and compare lead |
| **Q06** Recall en route | P1 Partial <br>[Alarm](#ev-alarm) · [Travel](#ev-travel) | Caller cancels ordinary call → Confirm cancellation and recall units → Release assignments with reason | Injury reported concurrently | Keep medical request active |
| **Q07** Cross-agency transfer | P1 Partial <br>[Dispatch](#ev-dispatch) · [Radio](#ev-radio) | Incident moves beyond boundary → Send authorized summary and obtain acceptance → Change lead agency | Recipient declines aid | Preserve original owner and withheld fields |
| **Q08** Interrupted task return | P1 Partial <br>[Alarm](#ev-alarm) · [Idle](#ev-idle) | Diverted unit clears emergency → Review deferred obligations → Resume or close with reason | Stop already released | Never recreate released stop |
| **Q09** Read-back correction | P2 Partial <br>[Radio](#ev-radio) | Location corrected mid-transmission → Repeat latest received version → Update destination after verification | Older packet arrives last | Keep latest accepted revision |
| **Q10** Channel outage | P1 Partial <br>[Cover](#ev-cover) | Status message fails delivery → Try configured fallback and log attempt → Reconnect or welfare queue | Both routes unavailable | Assert bounded retries with no false ACK |
| **Q11** Duplicate call merge | P2 Missing <br>[Dispatch](#ev-dispatch) | Several callers describe one scene → Verify overlap and link reports → One response with separate sources | Nearby distinct event | Split two calls without losing either account |

## Traffic and roadside

| ID and behavior | Status and dependencies | Trigger → officer action → outcome | Edge case | Proposed test |
|---|---|---|---|---|
| **T01** Violation provenance | P1 Partial <br>[Observe](#ev-observe) | Speed observation received → Record source quality and applicable rule → Explain or defer stop | Sensor timestamp stale | Reject stale result and preserve observation |
| **T02** Delayed pull-over | P1 Partial <br>[Routine](#ev-routine) · [Travel](#ev-travel) | Signaled driver seeks safe place → Track continued acknowledgment and location → Resume at next safe site | Shoulder closed | Slow cooperative movement alone never triggers pursuit |
| **T03** Document verification | P1 Partial <br>[Docs](#ev-docs) | Driver offers mixed records → Verify license, registration and insurance separately → Return per-item results | Registry timeout | One unknown stays distinct from invalid |
| **T04** Warning history | P1 Partial <br>[Routine](#ev-routine) · [Save](#ev-save) | Warning explained → Log reason and delivery independently of fines → Close as warning | Duplicate callback | Reload one warning and zero debts |
| **T05** Citation delivery | P1 Partial <br>[Routine](#ev-routine) · [Court](#ev-court) | Ticket created but handoff fails → Retry delivery against original ID → Delivered or pending service | Driver leaves | Retry without second balance |
| **T06** Corrected summons | P1 Partial <br>[Court](#ev-court) | Clerk corrects venue → Deliver versioned correction to both parties → Retire earlier notice | Original reminder queued | Send only current venue |
| **T07** Collision triage | P1 Partial <br>[Travel](#ev-travel) | Public collision reported → Identify parties and request needed services → Create scene tasks per vehicle | Driver absent | Retain unidentified vehicle without invented driver |
| **T08** Traffic direction | P1 Missing <br>[Travel](#ev-travel) | Lane blocked by debris → Request lane closure and alternate movements → Reopen after confirmed clearance | Conflicting host signal | Never authorize conflicting flows |
| **T09** Stranded motorist | P1 Partial <br>[Travel](#ev-travel) | Civilian reports breakdown → Confirm location and obtain assistance choice → Wait for tow or close | Tow declined | Respect refusal and retain independent hazard |
| **T10** Impairment inquiry | P1 Missing <br>[Conduct](#ev-conduct) · [Docs](#ev-docs) | Observed driving and reported symptoms → Separate observed cues from possible medical distress → Refer for medical or policy review | Communication barrier | No impairment finding from speech alone |
| **T11** Assessment accommodations | P1 Missing <br>[Conduct](#ev-conduct) | Optional assessment requested → Explain choice and record limitations → Adapt, defer or document refusal | Mobility restriction | No automatic failure for inability |
| **T12** Pursuit authorization | P1 Partial <br>[Pursuit](#ev-pursuit) | Officer proposes pursuit → Submit current risk and request decision if configured → Authorize, defer or deny | Conditions change pending reply | Reject obsolete clearance |
| **T13** Disengagement execution | P0 Partial <br>[Pursuit](#ev-pursuit) · [Runtime](#ev-runtime) | Risk policy orders termination → Cancel chase actions and notify participants → Stand down and retain last sighting | Late drive callback | No resumed pursuit after callback |
| **T14** Lost contact | P1 Partial <br>[Follow](#ev-follow) · [Intel](#ev-intel) | Vehicle leaves view → Transmit last confirmed observation with time → Search or disengage | Lookalike vehicle | Require fresh identification before reacquisition |
| **T15** Traffic report | P2 Partial <br>[Routine](#ev-routine) · [Case](#ev-case) | Stop ends → Assemble observations, returned items and outcome → Submit or request correction | Two violations and one warning | Check both dispositions separately |
| **T16** Collision exchange | P2 Missing <br>[Travel](#ev-travel) · [Case](#ev-case) | Parties ready to leave → Provide policy-filtered exchange receipts → Record delivery | Protected contact details | Exclude restricted address in recipient copy |

## Community and pedestrian contact

| ID and behavior | Status and dependencies | Trigger → officer action → outcome | Edge case | Proposed test |
|---|---|---|---|---|
| **C01** Directions | P2 Missing <br>[Walk](#ev-walk) | Visitor asks for help → Offer accessible route using host landmarks → End voluntary contact | Destination closed | Provide alternate without identity check |
| **C02** Identity correction | P1 Partial <br>[Walk](#ev-walk) · [Intel](#ev-intel) | Name matches multiple records → Request permitted corroboration and mark uncertain → Resolve or clear match | Person declines | Keep both candidates unconfirmed |
| **C03** Contact availability | P1 Partial <br>[Walk](#ev-walk) · [Dispatch](#ev-dispatch) | Officer begins pedestrian detention → Publish busy state and contact reference → Release reservation on exit | Urgent assignment arrives | No simultaneous contact and unrelated arrival |
| **C04** Explain changed grounds | P1 Partial <br>[Walk](#ev-walk) · [Runtime](#ev-runtime) | Original grounds lapse during dialogue → Interrupt old line and explain current status → Release or state independent grounds | Queued restrictive gesture | Release cancels queued gesture |
| **C05** Conflict mediation | P1 Missing <br>[Conduct](#ev-conduct) · [Walk](#ev-walk) | Both neighbors seek resolution → Hear each account separately and offer options → Agreement or follow-up | One party withdraws | No joint agreement on single consent |
| **C06** Civilian welfare check | P1 Missing <br>[Visit](#ev-visit) · [Plan](#ev-plan) | Caller reports missed check-in → Attempt contact and record actual observations → Verified contact or unresolved review | No answer | Never mark safe solely from silence |
| **C07** Missing person intake | P1 Missing <br>[Intel](#ev-intel) · [Case](#ev-case) | Reporter supplies last contact → Verify source, time and description → Scoped alert | Two similar names | Prevent cross-link on name alone |
| **C08** Missing child coordination | P1 Missing <br>[Cover](#ev-cover) · [Intel](#ev-intel) | Guardian reports separation → Assign search areas and maintain reporter contact → Candidate located or expand search | Multiple claimants | No transfer before verification |
| **C09** Reunification | P1 Missing <br>[Case](#ev-case) · [Radio](#ev-radio) | Located person matches report → Verify permitted recipient and withdraw alert → Close with limited disclosure | Person requests privacy | Suppress location in public closure |
| **C10** Event steward | P2 Missing <br>[Dispatch](#ev-dispatch) · [Travel](#ev-travel) | Organizer requests crossing assistance → Staff designated access points → Release posts after event | Crowd diverts | Reassign without abandoning accessible exit |
| **C11** Interpreter connection | P1 Partial <br>[Visit](#ev-visit) · [Walk](#ev-walk) | Person requests language support → Request provider and pause discretionary questions → Resume with confirmed language | Interpreter disconnects | No statement recorded from untranslated reply |
| **C12** Accessible communication | P1 Partial <br>[Walk](#ev-walk) · [Motion](#ev-motion) | Person requests text or visual prompts → Switch medium and verify comprehension → Continue or pause | No display adapter | Return unmet need without refusal flag |
| **C13** Distressed bystander | P2 Partial <br>[Civilian](#ev-civilian) · [Walk](#ev-walk) | Witness becomes overwhelmed → Offer pause or private follow-up → Continue voluntarily or schedule visit | Witness leaves | Retain only completed responses |

## Emergencies and scenes

| ID and behavior | Status and dependencies | Trigger → officer action → outcome | Edge case | Proposed test |
|---|---|---|---|---|
| **E01** Alarm verification | P1 Partial <br>[Alarm](#ev-alarm) | Store contact calls back → Compare authorized callback with scene updates → Downgrade or continue response | Conflicting independent report | Keep credible separate incident open |
| **E02** Theft intake | P1 Missing <br>[Case](#ev-case) · [Visit](#ev-visit) | Owner reports missing item → Record ownership claim and identifying features → Open property lead | Shared ownership disputed | No automatic guilt from possession |
| **E03** Noise resolution | P1 Partial <br>[Conduct](#ev-conduct) | Repeated nuisance reported → Check local game rule and seek voluntary reduction → Close, revisit or cite under policy | Old complaint only | No new citation on stale report alone |
| **E04** Disturbance separation | P1 Partial <br>[Conduct](#ev-conduct) · [Plan](#ev-plan) | Dispute escalates → Offer separate contact and reassess injuries → Mediation or medical request | One party refuses | Preserve separate risk assessment |
| **E05** Medical ownership | P0 Partial <br>[Plan](#ev-plan) · [Govern](#ev-govern) | Officer observes distress → Request EMS and track responsible responder → Care pending until confirmed transfer | Ambulance diverted | Replacement inherits outstanding request |
| **E06** Aid execution | P1 Partial <br>[Govern](#ev-govern) · [Runtime](#ev-runtime) | Host confirms safe access and capability → Start authorized aid task and report result → Monitor or request help | Access changes | Interrupt blocked action without marking aid complete |
| **E07** Fire coordination | P1 Partial <br>[Dispatch](#ev-dispatch) · [Plan](#ev-plan) | Fire service arrives → Transfer hazard lead and keep access route clear → Support until released | New casualty | Maintain EMS demand after fire handoff |
| **E08** Public hazard | P1 Missing <br>[Travel](#ev-travel) | Downed utility reported → Notify responsible service and mark affected path → Guard until clearance | Conflicting clearance | Keep restriction until authorized update |
| **E09** Scene access log | P1 Missing <br>[Cover](#ev-cover) | Restricted scene established → Record authorized entries and exits → Reconcile before closure | Responder exits twice | Reject unmatched second exit |
| **E10** Negotiator continuity | P1 Partial <br>[Plan](#ev-plan) · [Radio](#ev-radio) | Hostage flag and contact established → Assign communicator and log commitments → Brief successor on transfer | Connection lost | Resume last confirmed conversation only |
| **E11** Officer-down continuity | P1 Partial <br>[Alarm](#ev-alarm) · [Cover](#ev-cover) | Injured responder held scene role → Transfer pending duties to verified relief → Medical and original calls continue | Only one replacement | Keep unfilled roles visible |
| **E12** Evacuation assistance | P2 Missing <br>[Travel](#ev-travel) · [Case](#ev-case) | Host declares unsafe area → Check assigned locations and report unmet transport needs → Accounted or revisit | Unreachable address | Never count inaccessible building as clear |

## Investigations and evidence

| ID and behavior | Status and dependencies | Trigger → officer action → outcome | Edge case | Proposed test |
|---|---|---|---|---|
| **I01** Victim follow-up | P1 Partial <br>[Visit](#ev-visit) · [Case](#ev-case) | Victim requests later contact → Record preferred channel and safe window → Schedule restricted callback | Consent withdrawn | Suppress pending notification |
| **I02** Witness recontact | P1 Partial <br>[Visit](#ev-visit) | New fact after recorded interview → Request clarification against statement version → Append linked addendum | Witness recants | Preserve original and recantation |
| **I03** Subject interview | P1 Partial <br>[Walk](#ev-walk) · [Case](#ev-case) | Contact changes from witness to subject → Pause and recheck interview permissions → Resume under new role or end | Refusal during change | No post-refusal statement |
| **I04** Conflicting accounts | P1 Partial <br>[Intel](#ev-intel) · [Case](#ev-case) | Independent times disagree → Flag disputed timeline and request corroboration → Unresolved or reconciled | Same story relayed twice | Count common source once |
| **I05** Canvass | P2 Missing <br>[Visit](#ev-visit) · [Case](#ev-case) | Lead provides bounded search area → Assign addresses and record contact outcomes → Schedule unanswered addresses | Overlapping teams | Contact each address once per round |
| **I06** Evidence intake | P1 Partial <br>[Case](#ev-case) | Object collected → Assign unique ID, collector and origin → In custody or disputed | Reused label | Reject duplicate ID without overwriting |
| **I07** Chain of custody | P0 Partial <br>[Case](#ev-case) · [Video](#ev-video) | Exhibit changes hands → Record relinquishment and recipient acceptance → Transfer accountable holder | Concurrent claims | Two recipients race and one succeeds |
| **I08** Preservation hold | P1 Partial <br>[Video](#ev-video) | Complaint links footage → Request retention and confirm availability → Held or unavailable with reason | File already missing | Keep absence distinct from reviewed footage |
| **I09** Statement confirmation | P1 Partial <br>[Visit](#ev-visit) · [Case](#ev-case) | Interview ends → Offer readback and record corrections → Confirmed or unconfirmed version | Signer cannot use device | Allow alternate acknowledgment without forged signature |
| **I10** Lead assignment | P1 Missing <br>[Case](#ev-case) · [Dispatch](#ev-dispatch) | New lead has deadline → Assign qualified investigator and track acceptance → Owned or awaiting reassignment | Investigator suspended | Return lead once to queue |
| **I11** Investigator referral | P2 Missing <br>[Case](#ev-case) | Patrol requests case transfer → Send permitted evidence manifest and open questions → Accepted or returned for information | Restricted exhibit | Keep reference and redact contents |
| **I12** Case reopening | P2 Partial <br>[Review](#ev-review) · [Case](#ev-case) | New evidence contradicts closed finding → Request authorized reopening of general case → New review linked to original | Repeat same evidence | One reopening per new basis |
| **I13** Property return | P2 Missing <br>[Case](#ev-case) · [Intel](#ev-intel) | Hold expires and claimant identified → Verify ownership and obtain receipt → Returned or disputed | Competing claimant | Block release while competing claim unresolved |

## Custody and justice

| ID and behavior | Status and dependencies | Trigger → officer action → outcome | Edge case | Proposed test |
|---|---|---|---|---|
| **J01** Custody admission | P0 Partial <br>[Custody](#ev-custody) · [Govern](#ev-govern) | Gameplay requests custody → Validate configured basis, authority, availability and initial state → Open contact or explain denial | Client requests Booked directly | Reject skipped stages without camera mutation |
| **J02** Surrender stability | P0 Partial <br>[Contact](#ev-contact) · [Runtime](#ev-runtime) | Surrender persists across ticks → Hold stage pending verified exit and restraint events → Advance once per completion | Repeated input or canceled exit | Repeat three ticks without regression or unconfirmed restraint |
| **J03** Threat reassessment | P0 Partial <br>[Contact](#ev-contact) · [Govern](#ev-govern) | Attack indication changes → Separate active danger from historical attack and invalidate stale responses → Lower posture on cessation | Delayed attack packet | Old report never reactivates cleared response |
| **J04** Grounds notice | P1 Partial <br>[Custody](#ev-custody) · [Walk](#ev-walk) | Authority validated → Explain current basis and check comprehension → Record delivery or language request | Interpreter pending | No automatic acknowledgment on timeout |
| **J05** Negotiated surrender | P1 Partial <br>[Custody](#ev-custody) · [Plan](#ev-plan) | Person proposes safe alternative → Record proposal and await voluntary response → Accept, revise or pause | Different officer interrupts | Preserve agreed terms across handoff |
| **J06** Refusal clarification | P1 Partial <br>[Civilian](#ev-civilian) · [Contact](#ev-contact) | Instruction receives no clear response → Check understanding and barriers before reassessment → Rephrase, wait or review | Speech unavailable | Silence alone never raises threat |
| **J07** Search scope | P1 Partial <br>[Custody](#ev-custody) · [Govern](#ev-govern) | Custody search requested → Validate configured permission, scope and exclusions → Log authorized action or decline | Permission changes mid-task | Reject subsequent out-of-scope item |
| **J08** Property receipt | P1 Missing <br>[Custody](#ev-custody) · [Case](#ev-case) | Personal effects removed → Inventory items separately from evidence and offer receipt → Transfer or return by ID | Receipt refused | Keep unsigned record and reconcile counts |
| **J09** Restraint verification | P1 Partial <br>[Contact](#ev-contact) · [Runtime](#ev-runtime) | Host reports restraint applied → Request fit and welfare confirmation → Monitor or request adjustment | Animation finished but equipment failed | No verified restraint from clip alone |
| **J10** Recurring welfare checks | P1 Partial <br>[Custody](#ev-custody) · [Govern](#ev-govern) | Check interval expires in custody → Assign monitor and record actual response → Reschedule or escalate medical concern | Transport interrupts timer | Reload overdue check exactly once |
| **J11** Transport readiness | P1 Partial <br>[Custody](#ev-custody) · [Fleet](#ev-fleet) | Detainee ready for departure → Reserve compatible seat and confirm occupant state → Transport or request alternate | Second detainee claims last seat | One seat has one occupant |
| **J12** Transport disruption | P1 Partial <br>[Custody](#ev-custody) · [Travel](#ev-travel) | Custody vehicle breaks down → Keep custody owner and request substitute → Transfer only on confirmed arrival | Original crew injured | Maintain one accountable handoff record |
| **J13** Booking acceptance | P1 Partial <br>[Custody](#ev-custody) | Facility reached → Present identity, property and custody record → Book upon acknowledgment or reroute | Facility full | Reject premature booking and preserve property |
| **J14** Repeat encounters | P1 Partial <br>[Custody](#ev-custody) · [Save](#ev-save) | Released person meets officer on new incident → Archive prior nontraffic custody and check new basis → Open distinct episode | Same incident replay | Reload two episodes and reject duplicate |
| **J15** Release reconciliation | P1 Partial <br>[Custody](#ev-custody) · [Case](#ev-case) | Release approved → Return eligible property and deliver release record → Close custody with exceptions | One exhibit retained | Return personal items once and preserve held evidence |
| **J16** Post-action reporting | P1 Partial <br>[Govern](#ev-govern) · [Video](#ev-video) | Review requirement raised → Notify supervisor and link footage and aid events → Track review until disposition | Footage absent | Submit report with explicit missing evidence |
| **J17** Officer court commitment | P1 Partial <br>[Court](#ev-court) · [Dispatch](#ev-dispatch) | Required officer checks in → Reserve attendance until excused → Unavailable or authorized recall | Urgent call conflicts | Dispatch during hearing cannot silently double-book |
| **J18** Nontraffic summons | P2 Partial <br>[Court](#ev-court) · [Case](#ev-case) | Host orders witness appearance → Serve role-specific notice and record receipt → Scheduled or retry delivery | Witness address unknown | No missed-appearance event before service |
| **J19** Testimony preparation | P2 Partial <br>[Court](#ev-court) · [Video](#ev-video) | Officer called to testify → Review permitted records and separate recall from playback → Submit sourced statement | Recording inaccessible | Unavailable video never marked watched |
| **J20** General case disposition | P2 Partial <br>[Court](#ev-court) · [Relief](#ev-relief) | Authorized ruling arrives → Apply scoped outcome and notify affected actors → Update linked records only | Mixed counts and duplicate ruling | Dismiss one count once without changing another |

## Runtime and policy

| ID and behavior | Status and dependencies | Trigger → officer action → outcome | Edge case | Proposed test |
|---|---|---|---|---|
| **X01** Stale completion guard | P0 Partial <br>[Runtime](#ev-runtime) | Adapter returns asynchronous result → Match sequence, step and attempt before release → Advance matching action once | Step A callback repeats during B | Keep B running and resource reserved |
| **X02** Blocked movement | P1 Partial <br>[Runtime](#ev-runtime) · [Travel](#ev-travel) | Path fails to progress → Request bounded replan then notify dispatch → Resume or transfer task | Target despawns | No infinite retries or fake arrival |
| **X03** Adapter timeout | P1 Partial <br>[Runtime](#ev-runtime) | Started action never replies → Cancel token and release reservations → Retry per policy or fail | Callback arrives after timeout | No double release or duplicate start |
| **X04** Priority interruption | P1 Partial <br>[Runtime](#ev-runtime) · [Save](#ev-save) | Urgent assignment interrupts paperwork → Checkpoint draft and release transient resources → Revalidate before resume | Case closed during interruption | Archive draft without reopening |
| **X05** Session restoration | P1 Partial <br>[Save](#ev-save) · [Walk](#ev-walk) | Save occurs during detention → Persist basis deadlines, pending cues and responsible officer → Restore or release on expiry | Load after deadline | No replay of expired restriction |
| **X06** Memory consistency | P1 Partial <br>[Save](#ev-save) · [Intel](#ev-intel) | Host loads world and external memory → Compare checkpoint IDs and reconcile deltas → Publish consistent view or report mismatch | Memory store newer than snapshot | No future recollection in earlier save |
| **X07** Host event replay | P1 Partial <br>[Radio](#ev-radio) · [Save](#ev-save) | Disconnected client reconnects → Replay permitted events after cursor with stable IDs → Resume live delivery | Duplicate or missing sequence | Detect gap and deduplicate notices |
| **X08** Policy revision | P1 Partial <br>[Govern](#ev-govern) · [Dispatch](#ev-dispatch) | Agency changes rule during active scene → Record policy version and reevaluate affected permissions → Continue or revoke with reason | Old authorization in flight | Reject obsolete grant under new profile |
| **X09** Weather and time | P2 Missing <br>[Travel](#ev-travel) · [Observe](#ev-observe) | Visibility or road conditions change → Recompute observation quality and travel estimate → Update approach or defer | Weather feed absent | Neutral fallback reproduces original run |
| **X10** Injury limitations | P1 Partial <br>[Travel](#ev-travel) · [Motion](#ev-motion) | Responder loses mobility short of officer-down → Disable incompatible actions and request support → Limited duty or relief | Pending movement | Cancel run without erasing observations |
| **X11** Stress recovery | P2 Partial <br>[Motion](#ev-motion) · [Plan](#ev-plan) | Demanding incident concludes → Decay stress with rest and modulate delivery → Return to baseline | Repeated spikes | Bound output and keep authority unchanged |
| **X12** Competing speech | P2 Partial <br>[Motion](#ev-motion) · [Radio](#ev-radio) | Urgent radio arrives during local explanation → Pause interruptible phrase and update captions → Resume only relevant dialogue | Listener leaves | Never play obsolete instructions |
| **X13** Gesture adaptation | P2 Partial <br>[Motion](#ev-motion) · [Runtime](#ev-runtime) | Rig lacks requested hand target → Choose supported gesture or neutral layer → Maintain message and report degraded pose | Both hands occupied | No invalid bone writes or false item transfer |
| **X14** Civilian continuity | P2 Partial <br>[Civilian](#ev-civilian) · [Visit](#ev-visit) | Previously reluctant witness returns → Use prior preference and current willingness → Offer alternative channel | Changed preference | Current consent overrides old cooperation |
| **X15** Time acceleration | P2 Partial <br>[Dispatch](#ev-dispatch) · [Save](#ev-save) | Host skips several simulated hours → Order overdue duties by due tick and stable ID → Catch up with bounded work | Several equal deadlines | Compare outcomes with single-tick run |

## Verification record

Existing binaries passed the following CTest runs. These counts overlap. They are baseline checks, not a clean rebuild or execution of the 112 proposed tests.

| Command | Result |
|---|---|
| `ctest --test-dir build/verified --output-on-failure` | 22/22 |
| `ctest --test-dir build/motion-consumer --output-on-failure` | 17/17 |
| `ctest --test-dir build/motion-off --output-on-failure` | 22/22 |

### Reproduced X01 and J02

Compiled the following diagnostic against the local Release static library. The adapter deliberately accepts each step and never completes it automatically. The second callback represents a duplicate from step one. The surrender test uses the compatibility overload with no danger. A zero exit indicates successful reproduction setup. Inspect the printed results to evaluate behavior.

```cpp
#include "civic_sentinel/simulation.hpp"
#include "civic_sentinel/runtime.hpp"
#include <iostream>
using namespace civic_sentinel;
struct Adapter final : IExecutionAdapter {
  bool begin(const ExecutionRequest &) override { return true; }
  void cancel(const ExecutionRequest &) override {}
};
int main() {
  Adapter adapter;
  ActionRuntime r(adapter);
  if (!r.submit({"seq", {{ActionKind::Animation,"a","","first"},
                         {ActionKind::Animation,"a","","second"}}}) ||
      !r.update() || !r.reportCompletion("seq",true) || !r.update()) return 1;
  // Duplicate callback from first. No callback from second.
  std::cout << "duplicate accepted " << r.reportCompletion("seq",true)
            << " completed " << (r.find("seq")->status == ActionStatus::Completed) << '\n';
  InMemoryPersistence db;
  Simulation s(db);
  if (!s.addAgency({"pd","Metro",Service::Police,{{0,0},{100,100}}}) ||
      !s.addOfficer({"a","pd","Alex",{2,2}}) ||
      !s.reportIncident({"x",IncidentKind::Crime,{2,2}}) ||
      !s.beginApprehension({"app","a","driver","x",ApprehensionState::Locating,5})) return 2;
  for (Tick t = 5; t <= 7; ++t) {
    auto d = s.updateApprehension("app",ComplianceSignal::Surrendering,false,t);
    if (!d) return 3;
    std::cout << t << " " << (d->state == ResponseState::PhysicalRestraint ? "restraint" :
      d->state == ResponseState::VerbalDirection ? "direction" : "other") << '\n';
  }
}
```

Save the snippet as `behavior_probe.cpp` in the repository root. With the existing MSVC Release build, run in an x64 developer terminal.

```powershell
cl /nologo /std:c++20 /EHsc /MD /Iinclude behavior_probe.cpp build\verified\civic_sentinel.lib
.\behavior_probe.exe
```

Observed output

```text
duplicate accepted 1 completed 1
5 direction
6 restraint
7 direction
```

The existing runtime test reports success twice with the same ID for a normal two-step sequence. The apprehension test checks the first two surrender inputs. Add the negative cases in X01 and J02 before changing either contract. Other gaps are source-review findings or proposed extensions.
