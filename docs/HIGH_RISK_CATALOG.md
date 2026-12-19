## 1. Receive a possible plate match

1. **ID** — `LE_TRAFFIC_RECEIVE_PLATE_LEAD`
2. **Domain / Phase** — 3 / High-risk vehicle stops / lead intake · Assessment
3. **Role Assignment** — `SOLO`
4. **Preconditions & World Stimuli** — `alert.delivered && alert.recipient == self && watch.active && !clip.expired`. An addressed alert was delivered to this unit. Check report, clip and watch expiry before displaying a candidate.
5. **Spatial, Kinematic & Cover Geometry** — Maintain the current lane and safe traffic spacing. Anchor the search to the camera observation, never to a hidden actor transform. Game constraint — `0 m target displacement, 0 deg steering from receipt`.
6. **Micro-Actions & Procedural Tells** — alert_chime once, eye_target_road, partner_read_terminal if staffed. Defer display interaction while driving. Clear stale highlights.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Drive_Scan`
   - UPPER_BODY_ADDITIVE — `Add_RadioListen`
   - IK_HAND_ANCHORS — dominant `WHEEL`, non-dominant `WHEEL`
   - LOOK_AT_PRIORITY — 1. ROAD → 2. MIRRORS → 3. DISPLAY_WHEN_PARKED
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “Dispatch, {unit_id}. Received possible match near {location}.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 1.00× rate, 0 semitones, 2.0 s after playback. Quiet radio. “Seven, possible stolen vehicle near Market. Confirm the read.” Unit replies after channel grant. “Seven received.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_VERIFY_PLATE`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_RECEIVE_PLATE_LEAD`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_RECEIVE_PLATE_LEAD`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_RECEIVE_PLATE_LEAD`
    - Observed guards — `CandidateVisible` → `LE_TRAFFIC_VERIFY_PLATE`, `ReportWithdrawn` → `LE_TRAFFIC_RECONCILE_SCENE`, `NoSight` → `LE_TRAFFIC_RECEIVE_PLATE_LEAD`.
11. **Administrative & Post-Action Failsafes** — Expire undelivered leads. Do not broadcast hidden actor IDs.
12. **Real-World Reference / Doctrine Basis** — A reader match opens an inquiry. No identity or stop authority follows from the alert alone. [Covington County · LPR hit verification](https://www.covingtoncountyal.gov/315/License-Plate-Readers-LPR). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 2. Check plate and vehicle separately

1. **ID** — `LE_TRAFFIC_VERIFY_PLATE`
2. **Domain / Phase** — 3 / High-risk vehicle stops / identification · Assessment
3. **Role Assignment** — `SOLO`
4. **Preconditions & World Stimuli** — `candidate.visible && plate.visible && record.available`. Officer sees a candidate. Plate jurisdiction, readable characters and reported description are independent fields. Unknown differs from mismatch.
5. **Spatial, Kinematic & Cover Geometry** — Require a visible plate surface and an unobstructed view of the features being compared. Do not move into traffic to finish a read. Game constraint — `plateDistance <= observationRange_m, viewAngle <= cameraHalfFov_deg`.
6. **Micro-Actions & Procedural Tells** — focus_plate, glance_body_profile, readback_pending. Pause at an uncertain character. Do not autocomplete obscured letters from the report.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Drive_Scan`
   - UPPER_BODY_ADDITIVE — `Add_Readback`
   - IK_HAND_ANCHORS — dominant `WHEEL`, non-dominant `WHEEL`
   - LOOK_AT_PRIORITY — 1. ROAD → 2. PLATE → 3. VEHICLE_PROFILE
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “Dispatch, {unit_id}. {phonetic_plate}. {vehicle_color} {vehicle_make}. Confirm status.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 0.92× rate, -1 semitones, 2.5 s after playback. Even, digit by digit. “Dispatch, Seven. Tango Quebec, four eight one. Blue Courier. Confirm current status.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_CLASSIFY_RISK`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_VERIFY_PLATE`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_VERIFY_PLATE`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_VERIFY_PLATE`
    - Observed guards — `Mismatch` → `LE_TRAFFIC_RECEIVE_PLATE_LEAD`, `Unclear` → `LE_TRAFFIC_VERIFY_PLATE`, `RecordAndVisualMatch` → `LE_TRAFFIC_CLASSIFY_RISK`, `Recovered` → `LE_TRAFFIC_RECONCILE_SCENE`.
11. **Administrative & Post-Action Failsafes** — Block on any mismatch or missing feature. Recheck report withdrawal.
12. **Real-World Reference / Doctrine Basis** — Visual and records checks come from the policy. Exact make, model and color equality is an ALESF rule. [Covington County · LPR hit verification](https://www.covingtoncountyal.gov/315/License-Plate-Readers-LPR). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 3. Separate theft from immediate risk

1. **ID** — `LE_TRAFFIC_CLASSIFY_RISK`
2. **Domain / Phase** — 3 / High-risk vehicle stops / classification · Assessment
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `visualMatch && report.active && descriptionMatch`. A live stolen report and independent observation agree. Record the source and time of any separate safety concern.
5. **Spatial, Kinematic & Cover Geometry** — Preserve following distance. Keep emergency equipment idle until the decision to signal. Do not convert a database confidence score to a posture. Game constraint — `0 m forced advance, 0 deg automatic change`.
6. **Micro-Actions & Procedural Tells** — look_ahead, risk_note, jaw_release. Keep hands on normal controls. Cancel queued aggressive clips when a report is corrected.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Drive_Scan`
   - UPPER_BODY_ADDITIVE — `Add_Listen`
   - IK_HAND_ANCHORS — dominant `WHEEL`, non-dominant `WHEEL`
   - LOOK_AT_PRIORITY — 1. ROAD → 2. OCCUPANTS → 3. TRAFFIC
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{unit_id}, vehicle verified. {observed_risk}.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 1.00× rate, 0 semitones, 2.0 s after playback. Measured briefing. “Seven, theft confirmed. No additional threat seen.” If supported, replace the final sentence with the specific observation.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_FOLLOW_OBSERVED`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_CLASSIFY_RISK`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_CLASSIFY_RISK`
    - Observed guards — `MonitorAndRequest` → `LE_TRAFFIC_FOLLOW_OBSERVED`, `OrdinaryGrounds` → `OrdinaryStop`, `GroundsGone` → `LE_TRAFFIC_RECONCILE_SCENE`.
11. **Administrative & Post-Action Failsafes** — Log source and timestamp of risk. No high-risk branch without independent observations.
12. **Real-World Reference / Doctrine Basis** — Visalia cautions against routine high-risk treatment based only on a theft report. OrdinaryStop is an external policy branch. [Visalia PD · stolen-vehicle risk bulletin, p. 1](https://www.visalia.gov/DocumentCenter/View/1571/High-Risk-Stop-Based-Solely-on-Belief-That-Vehicle-May-Be-Stolen-Training-Bulletin-PDF#page=1). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 4. Follow and request assistance

1. **ID** — `LE_TRAFFIC_FOLLOW_OBSERVED`
2. **Domain / Phase** — 3 / High-risk vehicle stops / mobile coordination · Coordination
3. **Role Assignment** — `PURSUIT_PRIMARY`
4. **Preconditions & World Stimuli** — `verified && contact.current && lead.assigned`. Lead has confirmed the vehicle and elected to coordinate. Open one follow incident and reserve the lead. Reuse the same ID on retries.
5. **Spatial, Kinematic & Cover Geometry** — Track only visible motion. Send updated positions as the vehicle moves. Do not treat a unit at the previous location as present here. Game constraint — `distance <= observationRange_m, spacing >= hostStoppingDistance_m`.
6. **Micro-Actions & Procedural Tells** — follow_vehicle, radio_request, mirror_check, resume_scan. Suppress stop lights and siren until separately authorized. Listen for the assigned call sign.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Drive_Follow`
   - UPPER_BODY_ADDITIVE — `Add_RadioRequest`
   - IK_HAND_ANCHORS — dominant `WHEEL`, non-dominant `VEHICLE_MIC`
   - LOOK_AT_PRIORITY — 1. ROAD → 2. MIRRORS → 3. VEHICLE
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{unit_id}, following {direction} on {street}. Request cover.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 1.08× rate, 1 semitones, 2.0 s after playback. Short radio bursts. “Seven following east on Market. Request cover.” Pause for reply. “Nine, advise when with us.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_CHECK_STOP_SITE`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_FOLLOW_OBSERVED`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_FOLLOW_OBSERVED`
    - Observed guards — `CoverPresent` → `LE_TRAFFIC_CHECK_STOP_SITE`, `CoverDelayed` → `LE_TRAFFIC_FOLLOW_OBSERVED`, `VisualLost` → `LE_TRAFFIC_RECONCILE_SCENE`, `VehicleFlees` → `VehiclePursuit`.
11. **Administrative & Post-Action Failsafes** — Reroute on new reported positions. Clear sight target on loss of view.
12. **Real-World Reference / Doctrine Basis** — Training supports following and coordinating help. ALESF uses actual resource and travel state. [Morgan Hill PD · field training, high-risk car stops](https://www.morganhill.ca.gov/DocumentCenter/View/35898/Morgan-Hill-Police-Dept-Field-Training-Manual#page=138), [Acton PD · Traffic Enforcement §4, high-risk stops](https://www.actonma.gov/DocumentCenter/View/10996/501-Traffic-Enforcement#page=6). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 5. Recheck the prospective stop location

1. **ID** — `LE_TRAFFIC_CHECK_STOP_SITE`
2. **Domain / Phase** — 3 / High-risk vehicle stops / site decision · Geometry
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `backup.onScene && observation.tick == now`. Backup is physically present. Use a current observation and a separate risk basis. Check people, traffic, sightlines and room to stop.
5. **Spatial, Kinematic & Cover Geometry** — Test swept paths for both vehicles, opening doors and probable walking routes. Reject an active crossing, blocked shoulder or blind bend. Refresh after every material movement. Game constraint — `clearance_m >= doorSweepRadius_m + actorRadius_m, 0 intersecting paths`.
6. **Micro-Actions & Procedural Tells** — look_crosswalk, mirror_return, head_turn_partner, hold_signal. Lift the foot off the accelerator only through the driving controller.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Drive_Scan`
   - UPPER_BODY_ADDITIVE — `Add_MirrorCheck`
   - IK_HAND_ANCHORS — dominant `WHEEL`, non-dominant `WHEEL`
   - LOOK_AT_PRIORITY — 1. CROSSWALK → 2. TRAFFIC → 3. MIRRORS
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{cover_id}, confirm ready at {location}.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 0.98× rate, 0 semitones, 2.0 s after playback. Low radio. “Hold the stop. People in the crossing.” Once clear, “Nine, confirm ready.” Wait for an actual reply.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_SIGNAL_STOP`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_CHECK_STOP_SITE`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_FOLLOW_OBSERVED`
    - Observed guards — `Unsafe` → `LE_TRAFFIC_FOLLOW_OBSERVED`, `BackupLost` → `LE_TRAFFIC_FOLLOW_OBSERVED`, `RiskReduced` → `LE_TRAFFIC_CLASSIFY_RISK`, `ReadyAndJustified` → `LE_TRAFFIC_SIGNAL_STOP`.
11. **Administrative & Post-Action Failsafes** — No signal while unsafe. Reevaluate on traffic changes.
12. **Real-World Reference / Doctrine Basis** — A safe setting and adequate support are policy goals. Swept-volume tests are implementation choices. [Acton PD · Traffic Enforcement §4, high-risk stops](https://www.actonma.gov/DocumentCenter/View/10996/501-Traffic-Enforcement#page=6), [Morgan Hill PD · field training, high-risk car stops](https://www.morganhill.ca.gov/DocumentCenter/View/35898/Morgan-Hill-Police-Dept-Field-Training-Manual#page=138). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 6. Signal the vehicle and watch for a stop

1. **ID** — `LE_TRAFFIC_SIGNAL_STOP`
2. **Domain / Phase** — 3 / High-risk vehicle stops / initiation · Coordination
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `risk.articulated && cover.ready && site.safe && observation.current`. Lead has a positive risk decision, safe site, current visual contact and ready backup. Record the reason before initiating.
5. **Spatial, Kinematic & Cover Geometry** — Keep a stopping corridor free. Use observed wheel speed and vehicle translation to distinguish slowing, rolling and stationary. Freeze pedestrian exit tasks while moving. Game constraint — `vehicleSpeed_mps == 0 before dismount, 0 m foot movement while rolling`.
6. **Micro-Actions & Procedural Tells** — lights_on, stop_signal, check_brake_lamps, glance_traffic. End the siren pattern when it masks speech and local policy permits. Wait for physics acknowledgment.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Drive_Brake`
   - UPPER_BODY_ADDITIVE — `Add_Signal`
   - IK_HAND_ANCHORS — dominant `WHEEL`, non-dominant `LIGHT_SWITCH`
   - LOOK_AT_PRIORITY — 1. ROAD → 2. VEHICLE → 3. MIRRORS
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “Driver of the {vehicle_color} {vehicle_make}, pull over when safe.”
   - DELIVERY_MODE — `COMMAND_VOICE`
   - STRESS_MODULATION — 0.95× rate, 1 semitones, 3.5 s after playback. Clear PA. “Driver of the blue Courier, pull over when safe.” Pause. Radio after observed halt. “Seven, stopped at Market and Pine.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_SELECT_POSITION`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_SIGNAL_STOP`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_SIGNAL_STOP`
    - Observed guards — `Rolling` → `LE_TRAFFIC_SIGNAL_STOP`, `Stopped` → `LE_TRAFFIC_SELECT_POSITION`, `SiteUnsafe` → `LE_TRAFFIC_CHECK_STOP_SITE`, `ConfirmedFlight` → `VehiclePursuit`.
11. **Administrative & Post-Action Failsafes** — Reassess if the driver seeks a safer location. Do not equate a slow stop with flight.
12. **Real-World Reference / Doctrine Basis** — The agency examples support dispatch notification and controlled stops. A light or brake animation does not prove the vehicle has halted. [Acton PD · Traffic Enforcement §4, high-risk stops](https://www.actonma.gov/DocumentCenter/View/10996/501-Traffic-Enforcement#page=6), [Pittsburgh Police · radio order §§3.10–3.12](https://www.pittsburghpa.gov/files/assets/city/v/1/public-safety/documents/manual-procedural-orders/66-01-radio-communications-general-regulations.pdf#page=3). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 7. Choose a protected observation position

1. **ID** — `LE_TRAFFIC_SELECT_POSITION`
2. **Domain / Phase** — 3 / High-risk vehicle stops / stationary setup · Geometry
3. **Role Assignment** — `COVER_OFFICER`
4. **Preconditions & World Stimuli** — `vehicle.stopped && doorSweep.clear && traffic.checked`. Vehicle is stopped. Recheck traffic and nearby pedestrians before any door opens. Host distinguishes visual screening from rated protection.
5. **Spatial, Kinematic & Cover Geometry** — Choose navigable positions near available protection with a view of the vehicle. Reject overlapping officer paths, blocked exits and exposure to passing vehicles. No fixed angle or offset. Game constraint — `doorSweep_deg = rigDoorLimit_deg, path clearance >= capsuleRadius_m`.
6. **Micro-Actions & Procedural Tells** — park_confirm, shoulder_check, door_clearance_test, weight_shift, settle_stance. Abort dismount if a cyclist enters the opening arc.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Exit_To_Stand`
   - UPPER_BODY_ADDITIVE — `Add_DoorCheck`
   - IK_HAND_ANCHORS — dominant `DOOR_HANDLE`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. TRAFFIC → 2. DOOR_ARC → 3. VEHICLE
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{unit_id}, in place at {location}.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 1.00× rate, 0 semitones, 1.5 s after playback. Quiet team channel. “Hold there. Traffic coming through.” After repositioning, “Seven in place.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_ASSIGN_SPEAKER`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_SELECT_POSITION`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_SELECT_POSITION`
    - Observed guards — `BothReady` → `LE_TRAFFIC_ASSIGN_SPEAKER`, `Blocked` → `LE_TRAFFIC_SELECT_POSITION`, `VehicleMoves` → `LE_TRAFFIC_SIGNAL_STOP`.
11. **Administrative & Post-Action Failsafes** — Confirm actual arrival. Abort a blocked door motion.
12. **Real-World Reference / Doctrine Basis** — The training sources address patrol vehicle positioning and observation. Specific pose and collision queries belong to the host. [Acton PD · Traffic Enforcement §4, high-risk stops](https://www.actonma.gov/DocumentCenter/View/10996/501-Traffic-Enforcement#page=6), [San Bernardino County · LD22 vehicle pullovers, H and high-risk cover duties](https://www.sbcounty.gov/uploads/Sheriff/SB978/Training/Basic%20Academy/LEARNING%20DOMAIN%2022%20EXPANDED%20COURSE%20OUTLINE.pdf#page=3). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 8. Assign one speaker and a separate observer

1. **ID** — `LE_TRAFFIC_ASSIGN_SPEAKER`
2. **Domain / Phase** — 3 / High-risk vehicle stops / contact and cover · Coordination
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `contact.ready && cover.ready && contact.id != cover.id`. At least two capable officers acknowledge distinct assignments. Contact owns the current speech token. Cover may interrupt for an immediate hazard.
5. **Spatial, Kinematic & Cover Geometry** — Use separate non-overlapping standing areas. Preserve a common view of the vehicle and enough separation for either officer to move without blocking the other. Game constraint — `separation_m >= contactRadius_m + coverRadius_m, 0 overlapping paths`.
6. **Micro-Actions & Procedural Tells** — contact_mic_raise, cover_ack_nod, cover_scan, speaker_token_set. Cover watches visible occupants and surroundings without echoing instructions.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_TeamPoint`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. PARTNER → 2. VEHICLE → 3. TRAFFIC
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “I will speak. {cover_id}, watch the vehicle.”
   - DELIVERY_MODE — `CALM_DIRECT`
   - STRESS_MODULATION — 0.95× rate, 0 semitones, 2.0 s after playback. Team voice. “I’ll talk. You watch the vehicle.” Reply, “I have the vehicle.” Keep the PA closed during the exchange.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_REQUEST_VISIBLE_HANDS`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_ASSIGN_SPEAKER`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_ASSIGN_SPEAKER`
    - Observed guards — `RolesConfirmed` → `LE_TRAFFIC_REQUEST_VISIBLE_HANDS`, `OverlappingSpeech` → `LE_TRAFFIC_RESET_CONFLICT`, `PositionLost` → `LE_TRAFFIC_SELECT_POSITION`.
11. **Administrative & Post-Action Failsafes** — Require explicit role acknowledgement. Interrupt competing speech.
12. **Real-World Reference / Doctrine Basis** — ICAT separates listening and contact duties from supporting responsibilities. Token ownership is a software safeguard. [PERF ICAT · module 4, communication and listening](https://www.policeforum.org/assets/ICAT/Module%204_April%202018.pdf#page=16), [San Bernardino County · LD22 vehicle pullovers, H and high-risk cover duties](https://www.sbcounty.gov/uploads/Sheriff/SB978/Training/Basic%20Academy/LEARNING%20DOMAIN%2022%20EXPANDED%20COURSE%20OUTLINE.pdf#page=3). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 9. Request visible hands and wait

1. **ID** — `LE_TRAFFIC_REQUEST_VISIBLE_HANDS`
2. **Domain / Phase** — 3 / High-risk vehicle stops / initial contact · Assessment
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `speaker == self && vehicle.stopped && audio.available`. The speaker has a usable channel. Record each observed occupant and confidence separately. A blocked view is unknown.
5. **Spatial, Kinematic & Cover Geometry** — Keep the speaker in the protected area. Test visibility per hand through glazing, headrests and other people. Do not infer a hidden object from occlusion. Game constraint — `0 m advance, head yaw clamped to rigLimit_deg`.
6. **Micro-Actions & Procedural Tells** — pa_press, single_open_palm, pause_for_motion, gaze_return. Avoid looping the gesture over a response. Release the PA to listen.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_OpenPalm`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `PA_MIC`
   - LOOK_AT_PRIORITY — 1. HANDS → 2. FACE → 3. PASSENGERS
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “Everyone, please show me your hands.”
   - DELIVERY_MODE — `COMMAND_VOICE`
   - STRESS_MODULATION — 0.92× rate, 1 semitones, 3.5 s after playback. Firm, intelligible. “Everyone, please show me your hands.” Pause for movement. “Thank you. Keep them where I can see them.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_REQUEST_SHUTDOWN`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - Observed guards — `Visible` → `LE_TRAFFIC_REQUEST_SHUTDOWN`, `CommunicationBarrier` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`, `ConflictingOrders` → `LE_TRAFFIC_RESET_CONFLICT`, `NoResponse` → `LE_TRAFFIC_LISTEN_AND_WAIT`, `ObservedDanger` → `LE_TRAFFIC_REASSESS_THREAT`.
11. **Administrative & Post-Action Failsafes** — Unknown hand visibility stays unknown. Pause for observable movement.
12. **Real-World Reference / Doctrine Basis** — Visible-hand instructions are documented. The uncertainty model deliberately separates loss of view from a threat. [Acton PD · Traffic Enforcement §4, high-risk stops](https://www.actonma.gov/DocumentCenter/View/10996/501-Traffic-Enforcement#page=6), [PERF ICAT · module 4, communication and listening](https://www.policeforum.org/assets/ICAT/Module%204_April%202018.pdf#page=16). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 10. Resolve the engine-control reach

1. **ID** — `LE_TRAFFIC_REQUEST_SHUTDOWN`
2. **Domain / Phase** — 3 / High-risk vehicle stops / vehicle controls · Coordination
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `speaker == self && vehicle.stopped && engine.running`. Vehicle is stationary. Ask whether the engine is running. Skip a shutdown request when already off. Determine whether the instruction is physically possible.
5. **Spatial, Kinematic & Cover Geometry** — Check that the driver can reach the control without leaving the seat. Do not require a removable key in a push-button vehicle. Hold any exit route until movement stops. Game constraint — `reach_m <= driverArmLength_m, controlAngle_deg within rig limits`.
6. **Micro-Actions & Procedural Tells** — gesture_hold, listen_reply, acknowledge_reach, watch_return. Suspend the prior still-hands constraint for the agreed action only. Recheck observed vehicle motion.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_HoldGesture`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `PA_MIC`
   - LOOK_AT_PRIORITY — 1. DRIVER_HANDS → 2. CONTROLS → 3. WHEELS
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “Driver, can you switch the engine off?”
   - DELIVERY_MODE — `REQUEST_TONE`
   - STRESS_MODULATION — 0.90× rate, 0 semitones, 3.0 s after playback. One clause at a time. “Driver, can you switch it off?” Wait. “Go ahead.” After the action, “Bring your hand back into view.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_ORDER_SINGLE_EXIT`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`
    - Observed guards — `PowerSafe` → `LE_TRAFFIC_ORDER_SINGLE_EXIT`, `Unable` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`, `ConflictingOrders` → `LE_TRAFFIC_RESET_CONFLICT`, `VehicleMoves` → `LE_TRAFFIC_SIGNAL_STOP`.
11. **Administrative & Post-Action Failsafes** — Withdraw incompatible commands before a permitted reach. Skip when already off.
12. **Real-World Reference / Doctrine Basis** — Acton covers shutdown. The video chronology illustrates conflicting requests. The explicit reach permission is a proposed recovery mechanism. [Acton PD · Traffic Enforcement §4, high-risk stops](https://www.actonma.gov/DocumentCenter/View/10996/501-Traffic-Enforcement#page=6), [Fourth Circuit · Nazario, video chronology pp. 6–8](https://www.ca4.uscourts.gov/opinions/231620.P.pdf#page=6). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 11. Identify an access or comprehension barrier

1. **ID** — `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`
2. **Domain / Phase** — 3 / High-risk vehicle stops / communication · Assessment
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `barrier.observed || aid.requested`. No observable progress, a hearing or mobility cue, language difficulty or an explicit request for help interrupts the current instruction.
5. **Spatial, Kinematic & Cover Geometry** — Preserve the safe distance already established. Choose a visible speaker or accessible text channel. Check glare and sightlines. Do not demand a person reach for a device unexpectedly. Game constraint — `displayAngle_deg <= viewerHalfFov_deg, 0 m compulsory approach`.
6. **Micro-Actions & Procedural Tells** — pa_release, point_to_ear, open_hand_wait, text_display. Reduce background audio during the reply. Give time to identify the requested aid.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Listen`
   - UPPER_BODY_ADDITIVE — `Add_TextOffer`
   - IK_HAND_ANCHORS — dominant `DISPLAY`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. FACE → 2. GESTURE → 3. PARTNER
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “What would help us communicate?”
   - DELIVERY_MODE — `REQUEST_TONE`
   - STRESS_MODULATION — 0.85× rate, -1 semitones, 4.0 s after playback. Calm and slower. “Can you hear me?” Wait. “What would help us communicate?” Offer text or an interpreter if appropriate.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_RESET_CONFLICT`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`
    - Observed guards — `ChannelRestored` → `Resume`, `NeedAssistance` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`, `Distress` → `LE_TRAFFIC_REQUEST_MEDICAL`, `ConflictingOrders` → `LE_TRAFFIC_RESET_CONFLICT`.
11. **Administrative & Post-Action Failsafes** — Request language or accessibility support. Never require a hazardous reach.
12. **Real-World Reference / Doctrine Basis** — Communication aids depend on the person and circumstances. A delay is not evidence of defiance. [DOJ · communicating with deaf or hard-of-hearing people](https://www.ada.gov/PCALawEnfGuide.htm), [PERF ICAT · module 4, communication and listening](https://www.policeforum.org/assets/ICAT/Module%204_April%202018.pdf#page=16). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 12. Withdraw incompatible instructions

1. **ID** — `LE_TRAFFIC_RESET_CONFLICT`
2. **Domain / Phase** — 3 / High-risk vehicle stops / command repair · Coordination
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `speakerCount > 1 || instructions.conflict || clarification.requested`. Two talkers overlap, a reach conflicts with a stillness request, or the person asks which instruction applies. Save the last uncompleted safe task.
5. **Spatial, Kinematic & Cover Geometry** — Hold the existing protected positions. Stop any queued approach motion. Do not force a moving occupant to snap to a previous pose. Game constraint — `0 m root motion, 0 deg queued turn until reset`.
6. **Micro-Actions & Procedural Tells** — cut_pa_queue, partner_stop_talking, palm_hold, reset_gaze. Discard stale utterances including subtitles. Assign one speaker before restarting.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Pause`
   - UPPER_BODY_ADDITIVE — `Add_PalmHold`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `PA_MIC`
   - LOOK_AT_PRIORITY — 1. PERSON → 2. PARTNER → 3. DOOR
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “Pause. Listen to one instruction at a time.”
   - DELIVERY_MODE — `CALM_DIRECT`
   - STRESS_MODULATION — 0.88× rate, -1 semitones, 3.0 s after playback. Lower volume. “Pause. I gave you two instructions. Listen to me now.” Then state only the next achievable action and wait.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_REQUEST_VISIBLE_HANDS`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`
    - Observed guards — `OneSpeakerReady` → `Resume`, `StillConfused` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`, `ConditionsChanged` → `LE_TRAFFIC_REASSESS_THREAT`.
11. **Administrative & Post-Action Failsafes** — Discard contradictory queue entries and resume the interrupted safe instruction.
12. **Real-World Reference / Doctrine Basis** — The court describes overlapping and inconsistent commands in a recorded encounter. The recovery behavior is a design correction. [Fourth Circuit · Nazario, video chronology pp. 6–8](https://www.ca4.uscourts.gov/opinions/231620.P.pdf#page=6), [PERF ICAT · module 4, communication and listening](https://www.policeforum.org/assets/ICAT/Module%204_April%202018.pdf#page=16). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 13. Select and address exactly one seat

1. **ID** — `LE_TRAFFIC_ORDER_SINGLE_EXIT`
2. **Domain / Phase** — 3 / High-risk vehicle stops / sequential exit · Coordination
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `vehicle.stopped && exitToken.free && roster.nextKnown && cover.ready`. Stopped vehicle, confirmed team readiness, no active exit token. Select driver first by default, then the next observed occupied seat. Skip confirmed runners.
5. **Spatial, Kinematic & Cover Geometry** — Compute door sweep and accessible standing space. Check passing traffic and barriers before selecting a door. Hold when the intended path is blocked. Game constraint — `sweepClearance_m >= doorRadius_m + occupantRadius_m`.
6. **Micro-Actions & Procedural Tells** — select_seat, orient_head, pa_key, name_seat, wait_ack. Disable other exit prompts. A reply from the wrong passenger does not transfer the token.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_SeatAddress`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `PA_MIC`
   - LOOK_AT_PRIORITY — 1. SELECTED_SEAT → 2. DOOR → 3. OTHERS
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{seat_label}, only you. Please open your door slowly.”
   - DELIVERY_MODE — `COMMAND_VOICE`
   - STRESS_MODULATION — 0.90× rate, 1 semitones, 4.0 s after playback. Firm, short phrases. “Driver, you alone. Everyone else stay seated.” Pause. “When ready, open your door slowly.” Substitute a seat label, never a guessed name.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_VERIFY_EXIT`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`
    - Observed guards — `Understood` → `LE_TRAFFIC_VERIFY_EXIT`, `DoorBlocked` → `LE_TRAFFIC_LISTEN_AND_WAIT`, `Barrier` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`, `Runner` → `LE_TRAFFIC_REPORT_RUNNER`, `NoKnownOccupants` → `LE_TRAFFIC_RECONCILE_SCENE`.
11. **Administrative & Post-Action Failsafes** — Lock token to one seat. Block other prompts until confirmed or reported flight.
12. **Real-World Reference / Doctrine Basis** — One-at-a-time directions are documented. Driver-first order and the token are game choices. [Acton PD · Traffic Enforcement §4, high-risk stops](https://www.actonma.gov/DocumentCenter/View/10996/501-Traffic-Enforcement#page=6), [San Bernardino County · LD22 vehicle pullovers, H and high-risk cover duties](https://www.sbcounty.gov/uploads/Sheriff/SB978/Training/Basic%20Academy/LEARNING%20DOMAIN%2022%20EXPANDED%20COURSE%20OUTLINE.pdf#page=3), [Elkhart Lake PD · high-risk vehicle contacts](https://elkhartlakewi.gov/wp-content/uploads/2022/04/06_07_TRAFFIC_STOPS_AND_APPROACH_TO_VIOLATORS_VEHICLE.pdf#page=5). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 14. Observe an actual exit

1. **ID** — `LE_TRAFFIC_VERIFY_EXIT`
2. **Domain / Phase** — 3 / High-risk vehicle stops / transition to standing · Geometry
3. **Role Assignment** — `COVER_OFFICER`
4. **Preconditions & World Stimuli** — `seatToken.active && door.open && actor.id == selected`. The selected occupant starts moving or requests assistance. An open door, empty-looking seat or completed animation alone is insufficient.
5. **Spatial, Kinematic & Cover Geometry** — Test foot placement against curb, slope and surface. Keep clearance for mobility devices. Confirm that the same actor left the seat and is stable outside the door arc. Game constraint — `feetHeight_m within groundTolerance_m, slope_deg <= hostWalkLimit_deg`.
6. **Micro-Actions & Procedural Tells** — door_ajar, feet_ground, weight_transfer, gait_settle. Allow partial movement and reversal. Hold the next command until the current person is oriented.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_BalanceCheck`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. FEET → 2. HANDS → 3. DOOR
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{seat_label} is {observed_status}.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 1.00× rate, 0 semitones, 2.0 s after playback. Measured. “Take your time stepping out.” Wait. “Are you steady?” Allow an answer before giving another direction.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_CONFIRM_HANDOFF`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`
    - Observed guards — `StableOutside` → `LE_TRAFFIC_CONFIRM_HANDOFF`, `StillSeated` → `LE_TRAFFIC_LISTEN_AND_WAIT`, `AssistanceNeeded` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`, `Runner` → `LE_TRAFFIC_REPORT_RUNNER`, `Injury` → `LE_TRAFFIC_REQUEST_MEDICAL`.
11. **Administrative & Post-Action Failsafes** — Use observed actor state. A door signal cannot complete this task.
12. **Real-World Reference / Doctrine Basis** — Controlled exits are supported. The seat, foot and balance checks are animation and physics contracts. [San Bernardino County · LD22 vehicle pullovers, H and high-risk cover duties](https://www.sbcounty.gov/uploads/Sheriff/SB978/Training/Basic%20Academy/LEARNING%20DOMAIN%2022%20EXPANDED%20COURSE%20OUTLINE.pdf#page=3), [Elkhart Lake PD · high-risk vehicle contacts](https://elkhartlakewi.gov/wp-content/uploads/2022/04/06_07_TRAFFIC_STOPS_AND_APPROACH_TO_VIOLATORS_VEHICLE.pdf#page=5). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 15. Wait through hesitation or refusal

1. **ID** — `LE_TRAFFIC_LISTEN_AND_WAIT`
2. **Domain / Phase** — 3 / High-risk vehicle stops / voluntary cooperation · Assessment
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `reply.pending && !immediateThreat && (hesitation || refusal || question)`. A response window elapsed, movement stopped mid-task, the person asks why, or expresses fear. Stop the countdown during speech or physical progress.
5. **Spatial, Kinematic & Cover Geometry** — Hold distance where safe. Reposition for a clearer communication path only after verifying cover and traffic. Do not close distance solely because a timeout elapsed. Game constraint — `0 m closure during listening, head yaw within rigLimit_deg`.
6. **Micro-Actions & Procedural Tells** — relax_shoulders, release_mic, listen_head_turn, acknowledge_nod. Interrupt the repeat line as soon as the person starts speaking. Avoid an endless bark loop.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Listen`
   - UPPER_BODY_ADDITIVE — `Add_Nod`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. FACE → 2. HANDS → 3. PARTNER
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “I hear you. What is stopping you from doing that?”
   - DELIVERY_MODE — `REQUEST_TONE`
   - STRESS_MODULATION — 0.88× rate, -2 semitones, 4.0 s after playback. Conversational. “I hear you. What’s stopping you from doing that?” Reflect the answer, then offer one feasible next action. Ask for support if unresolved.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_RESET_CONFLICT`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`
    - Observed guards — `Progress` → `Resume`, `Barrier` → `LE_TRAFFIC_ACCOMMODATE_COMMUNICATION`, `ConflictingOrders` → `LE_TRAFFIC_RESET_CONFLICT`, `ContinuedRefusal` → `LE_TRAFFIC_REASSESS_THREAT`, `Distress` → `LE_TRAFFIC_REQUEST_MEDICAL`.
11. **Administrative & Post-Action Failsafes** — Suppress repeat lines while the person speaks. Preserve the current seat token.
12. **Real-World Reference / Doctrine Basis** — Listening and reassessment guide this state. No fixed number of seconds or repeats establishes resistance. [PERF ICAT · module 4, communication and listening](https://www.policeforum.org/assets/ICAT/Module%204_April%202018.pdf#page=16), [Fourth Circuit · Nazario, video chronology pp. 6–8](https://www.ca4.uscourts.gov/opinions/231620.P.pdf#page=6). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 16. Run a continuous cover and surroundings check

1. **ID** — `LE_TRAFFIC_WATCH_SCENE`
2. **Domain / Phase** — 3 / High-risk vehicle stops / concurrent safety · Geometry
3. **Role Assignment** — `COVER_OFFICER`
4. **Preconditions & World Stimuli** — `cover.assigned && contact.active`. Run beside the speaking officer whenever assigned. Wake on an opening door, movement at another seat, approaching pedestrian, lost view or partner displacement.
5. **Spatial, Kinematic & Cover Geometry** — Track visible changes without walking into the speaker’s path. Preserve a view of the wider scene. If the view is blocked, mark it unknown rather than tracking through the obstruction. Game constraint — `visibility ray length_m <= hostViewRange_m, bearing_deg inside sensor FOV`.
6. **Micro-Actions & Procedural Tells** — gaze_return_vehicle, short_head_scan, hand_signal_hold, glance_partner. Interrupt the current scan for a material hazard. Never play a weapon draw for a missing observation.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Scan`
   - UPPER_BODY_ADDITIVE — `Add_HoldSignal`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. DOORS → 2. PASSENGERS → 3. TRAFFIC → 4. PARTNER
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{unit_id}, {observed_change}.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 1.05× rate, 0 semitones, 1.5 s after playback. Private team channel unless urgent. “Rear door opening.” Or “View blocked, hold.” State the observation without claiming intent.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_WATCH_SCENE`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_WATCH_SCENE`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_WATCH_SCENE`
    - Observed guards — `ViewStable` → `LE_TRAFFIC_WATCH_SCENE`, `PositionLost` → `LE_TRAFFIC_SELECT_POSITION`, `SecondExit` → `LE_TRAFFIC_RESET_CONFLICT`, `ObservedDanger` → `LE_TRAFFIC_REASSESS_THREAT`, `Runner` → `LE_TRAFFIC_REPORT_RUNNER`.
11. **Administrative & Post-Action Failsafes** — Keep the contact voice channel free. Interrupt only on a material change.
12. **Real-World Reference / Doctrine Basis** — The cover role includes observation and communication. The scan order and animations are artistic choices. [San Bernardino County · LD22 vehicle pullovers, H and high-risk cover duties](https://www.sbcounty.gov/uploads/Sheriff/SB978/Training/Basic%20Academy/LEARNING%20DOMAIN%2022%20EXPANDED%20COURSE%20OUTLINE.pdf#page=3), [PERF ICAT · module 4, communication and listening](https://www.policeforum.org/assets/ICAT/Module%204_April%202018.pdf#page=16). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 17. Transfer responsibility for one person

1. **ID** — `LE_TRAFFIC_CONFIRM_HANDOFF`
2. **Domain / Phase** — 3 / High-risk vehicle stops / controlled handoff · Coordination
3. **Role Assignment** — `COVER_OFFICER`
4. **Preconditions & World Stimuli** — `selected.outside && receiver.ready && scene.covered`. An identified occupant has exited. A receiving officer must acknowledge responsibility. Confirm sufficient staff remain with the vehicle.
5. **Spatial, Kinematic & Cover Geometry** — Keep the standing person clear of live traffic and the next door swing. Reserve a clear destination and avoid intersecting actor trajectories. No movement through occupied space. Game constraint — `separation_m >= bothCapsuleRadii_m, 0 crossing paths`.
6. **Micro-Actions & Procedural Tells** — recipient_ack, speaker_gaze_shift, slow_walk_sync, stop_marker. Require matching person and recipient IDs. Do not emit secured on proximity alone.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Walk_Matched`
   - UPPER_BODY_ADDITIVE — `Add_Acknowledge`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. PERSON → 2. GROUND → 3. RECEIVER
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “I have {seat_label}.”
   - DELIVERY_MODE — `CALM_DIRECT`
   - STRESS_MODULATION — 1.00× rate, 0 semitones, 2.0 s after playback. Team. “I have the driver.” Contact replies, “Driver accounted for.” To occupant, “Please stay here while we check what happened.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_CHECK_RESTRAINTS`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_CONFIRM_HANDOFF`
    - Observed guards — `RestraintAuthorized` → `LE_TRAFFIC_CHECK_RESTRAINTS`, `SafeAndAccounted` → `LE_TRAFFIC_ORDER_SINGLE_EXIT`, `AllAccounted` → `LE_TRAFFIC_RECONCILE_SCENE`, `NoReceiver` → `LE_TRAFFIC_LISTEN_AND_WAIT`, `Runner` → `LE_TRAFFIC_REPORT_RUNNER`.
11. **Administrative & Post-Action Failsafes** — If restraints lack authorization skip FIT. Verify the receiving officer and person IDs.
12. **Real-World Reference / Doctrine Basis** — Controlling each exit is a procedural aim. A custody decision is separate from an occupant being accounted for. [San Bernardino County · LD22 vehicle pullovers, H and high-risk cover duties](https://www.sbcounty.gov/uploads/Sheriff/SB978/Training/Basic%20Academy/LEARNING%20DOMAIN%2022%20EXPANDED%20COURSE%20OUTLINE.pdf#page=3), [Elkhart Lake PD · high-risk vehicle contacts](https://elkhartlakewi.gov/wp-content/uploads/2022/04/06_07_TRAFFIC_STOPS_AND_APPROACH_TO_VIOLATORS_VEHICLE.pdf#page=5). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 18. Check authorized restraints and record exceptions

1. **ID** — `LE_TRAFFIC_CHECK_RESTRAINTS`
2. **Domain / Phase** — 3 / High-risk vehicle stops / equipment · Administration
3. **Role Assignment** — `CONTACT_OFFICER`
4. **Preconditions & World Stimuli** — `restraint.authorized && restraint.applied && subject.stable`. Only after an independent restraint decision and host confirmation that restraints were applied. Recheck after a complaint or equipment adjustment.
5. **Spatial, Kinematic & Cover Geometry** — Use a stable supported pose and actor-specific wrist sockets. Stop if the animation exceeds joint limits or a limb is obstructed. Never snap arms through clothing or seats. Game constraint — `anchorError_m <= rigTolerance_m, no joint beyond rigLimit_deg`.
6. **Micro-Actions & Procedural Tells** — restraint_fit_check_left, restraint_fit_check_right, double_lock_check, record_exception. Track each completion independently. An interrupted check remains pending.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Supported`
   - UPPER_BODY_ADDITIVE — `Add_FitCheck`
   - IK_HAND_ANCHORS — dominant `CUFF_ANCHOR`, non-dominant `WRIST_ANCHOR`
   - LOOK_AT_PRIORITY — 1. WRISTS → 2. FACE → 3. PARTNER
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “I am checking the fit. Tell me about pain or numbness.”
   - DELIVERY_MODE — `CALM_DIRECT`
   - STRESS_MODULATION — 0.92× rate, -1 semitones, 3.0 s after playback. Calm. “I’m checking the fit. Tell me if you feel pain or numbness.” Listen. A response prompts a physical recheck and welfare assessment.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_MONITOR_WELFARE`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_CHECK_RESTRAINTS`
    - Observed guards — `ChecksComplete` → `LE_TRAFFIC_MONITOR_WELFARE`, `FitComplaint` → `LE_TRAFFIC_CHECK_RESTRAINTS`, `CheckInterrupted` → `LE_TRAFFIC_REASSESS_THREAT`, `Distress` → `LE_TRAFFIC_REQUEST_MEDICAL`.
11. **Administrative & Post-Action Failsafes** — Require separate fit and double-lock confirmations or a documented exception. Record complaints.
12. **Real-World Reference / Doctrine Basis** — Fit, double locking and documented exceptions appear in these agency examples. No simulated sound alone certifies a physical check. [Saginaw PD · PP-3.0 restraints and transport](https://www.cityofsaginawmi.gov/758/PP-30-ARRESTS-SEARCH-AND-TRANSPORT), [DuPont PD · handcuff fit and documented exceptions](https://www.dupontwa.gov/DocumentCenter/View/8946/RELEASE_20250721_T134112_DuPont-PD-Policy-Manual#page=62). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 19. Monitor the restrained person

1. **ID** — `LE_TRAFFIC_MONITOR_WELFARE`
2. **Domain / Phase** — 3 / High-risk vehicle stops / continuing care · Administration
3. **Role Assignment** — `EMS_LIAISON`
4. **Preconditions & World Stimuli** — `restrained || exertion.observed || complaint.received`. Start after restraint and continue during waiting, transfer and transport. Trigger a fresh observation after exertion, a complaint, altered responsiveness or posture change.
5. **Spatial, Kinematic & Cover Geometry** — Maintain an unobstructed observation position. Avoid compressive poses. Use host-approved supported posture clips. Keep the person observable during any transfer of responsibility. Game constraint — `observationDistance_m <= hostWelfareRange_m, 0 compressive pose blend`.
6. **Micro-Actions & Procedural Tells** — watch_breathing, verbal_check, listen_reply, welfare_log, handover_ack. Missing sensor data stays unknown. Do not infer wellness from a silent character or a finished idle clip.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_Listen`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. FACE → 2. RESPONSIVENESS → 3. PARTNER
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “How are you feeling? Are you having trouble breathing?”
   - DELIVERY_MODE — `REQUEST_TONE`
   - STRESS_MODULATION — 0.86× rate, -1 semitones, 4.0 s after playback. Quiet, direct. “How are you feeling? Are you having trouble breathing?” Relay the person’s own words if they report symptoms.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_MONITOR_WELFARE`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_MONITOR_WELFARE`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_REQUEST_MEDICAL`
    - Observed guards — `Distress` → `LE_TRAFFIC_REQUEST_MEDICAL`, `RestraintComplaint` → `LE_TRAFFIC_CHECK_RESTRAINTS`, `MonitorAssigned` → `Resume`, `TransferAccepted` → `Done`.
11. **Administrative & Post-Action Failsafes** — Never infer normal breathing from a null signal. Assign a monitor through handoff.
12. **Real-World Reference / Doctrine Basis** — Monitoring and evaluation duties vary by agency and restraint context. A named monitor continues independently of the vehicle sequence. [Salt Lake City PD · restraint monitoring and medical distress](https://police.slc.gov/wp-content/uploads/2026/12/RELEASE_20261202_T161622_Salt-Lake-City-Police-Department-Policy-Manual.pdf#page=65), [Saginaw PD · PP-3.0 restraints and transport](https://www.cityofsaginawmi.gov/758/PP-30-ARRESTS-SEARCH-AND-TRANSPORT). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 20. Report a runner and preserve vehicle coverage

1. **ID** — `LE_TRAFFIC_REPORT_RUNNER`
2. **Domain / Phase** — 3 / High-risk vehicle stops / split response · Coordination
3. **Role Assignment** — `COVER_OFFICER`
4. **Preconditions & World Stimuli** — `flight.observed && roster.contains(person) && !person.secured`. An observed roster member flees before being secured. Mark that seat departed. Do not mark the runner arrested. Continue handling the remaining people.
5. **Spatial, Kinematic & Cover Geometry** — Keep lead and one eligible backup at the vehicle. Only a third available on-scene officer may separate under this preset. Update the last observed position without hidden tracking. Game constraint — `onSceneDistance_m <= observationRange_m, sceneCount >= 2 after split`.
6. **Micro-Actions & Procedural Tells** — break_exit_pair, radio_ptt, glance_cover, begin_foot_pursuit only after approval. On loss of sight cancel target tracking. Require return travel for a distant officer.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Scan`
   - UPPER_BODY_ADDITIVE — `Add_RadioKey`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `SHOULDER_MIC`
   - LOOK_AT_PRIORITY — 1. RUNNER → 2. VEHICLE → 3. PARTNER
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{unit_id}, one on foot toward {direction}. Last seen at {location}.”
   - DELIVERY_MODE — `RADIO_URGENT_SIGNAL100`
   - STRESS_MODULATION — 1.12× rate, 2 semitones, 1.5 s after playback. Radio, concise. “Seven, one ran toward Market. Last seen near the bus stop. Two remain here.” Correct the count on new observations. Announce termination.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_WATCH_SCENE`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_WATCH_SCENE`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REPORT_RUNNER`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_WATCH_SCENE`
    - Observed guards — `SafeFreshBasisAndCover` → `FootPursuit`, `InsufficientStaff` → `Resume`, `LostSight` → `Resume`, `OfficerDown` → `Emergency`.
11. **Administrative & Post-Action Failsafes** — Request support. No pursuit on the report alone. Keep last seen separate from live position.
12. **Real-World Reference / Doctrine Basis** — Risk reassessment and scene coverage are documented. The three-person minimum is the ALESF preset. Flight alone does not establish a separate offense. [Virginia DCJS · vehicle stops, fleeing occupants](https://www.dcjs.virginia.gov/sites/dcjs.virginia.gov/files/sample_curriculum.pdf#page=62), [South Pasadena PD · foot pursuit decisions and communications](https://www.southpasadenaca.gov/files/assets/public/v/1/police/documents/release_20250423_t162207_south-pasadena-pd-ca-policy-manual.pdf#page=448). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 21. Reevaluate the response and step it down

1. **ID** — `LE_TRAFFIC_REASSESS_THREAT`
2. **Domain / Phase** — 3 / High-risk vehicle stops / continuous review · Assessment
3. **Role Assignment** — `SUPERVISOR_FLS`
4. **Preconditions & World Stimuli** — `threat.changed || resistance.changed || peer.excessObserved`. Run on a new threat observation, reduced resistance, surrender, contradictory reports, a colleague’s excessive response or lost contact. Keep source, time and confidence separate.
5. **Spatial, Kinematic & Cover Geometry** — Stop advancing when a safe pause is possible. Maintain protection while the current observation is checked. Cancel any obsolete movement and queued force animations immediately. Game constraint — `0 m auto-advance, 0 deg forced aim, unsafe layer weight = 0 on cessation`.
6. **Micro-Actions & Procedural Tells** — halt_action, hand_open, posture_soften, listen, partner_intervene. Recheck the subject and bystanders. Emit a review event for reportable conduct. A raised voice alone never authorizes fire.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_StopGesture`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. PERSON → 2. PEERS → 3. BYSTANDERS
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “Hold. Reassess. {current_observation}.”
   - DELIVERY_MODE — `CALM_DIRECT`
   - STRESS_MODULATION — 0.95× rate, 0 semitones, 2.0 s after playback. Firm on interruption. “Stop. I’ve got communication.” Softer to the occupant, “I see you’re cooperating. We’ll go one step at a time.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=true`, `IS_RADIO_BUS=false`, `APPLY_BANDPASS_300_3400HZ=false`, `INJECT_SQUELCH_BEEP=false`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - Observed guards — `RiskSubsides` → `Resume`, `Unclear` → `LE_TRAFFIC_LISTEN_AND_WAIT`, `ImmediateThreat` → `ForceReview`, `MedicalNeed` → `LE_TRAFFIC_REQUEST_MEDICAL`, `GroundsGone` → `LE_TRAFFIC_RECONCILE_SCENE`.
11. **Administrative & Post-Action Failsafes** — Cancel stale force output immediately. Intervene on observed excess, notify command and preserve the review record.
12. **Real-World Reference / Doctrine Basis** — Force should decrease when resistance ends. ForceReview is an external policy evaluation, with no automatic weapon action. [Hilliard Police · use of force, de-escalation](https://hilliardohio.gov/wp-content/uploads/2020/06/Use-of-Force-Policy.pdf#page=4), [PERF ICAT · module 4, communication and listening](https://www.policeforum.org/assets/ICAT/Module%204_April%202018.pdf#page=16), [PERF ICAT Module 2 CDM](https://www.policeforum.org/assets/ICAT/Module%202_website.pdf#page=23), [Graham v. Connor, 490 U.S. 386, 396-97](https://tile.loc.gov/storage-services/service/ll/usrep/usrep490/usrep490386/usrep490386.pdf#page=11), [Howard County PD, intervention policy](https://www.howardcountymd.gov/police/use-force-transparency-training-and-community-outreach). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 22. Interrupt routine processing for medical care

1. **ID** — `LE_TRAFFIC_REQUEST_MEDICAL`
2. **Domain / Phase** — 3 / High-risk vehicle stops / urgent assistance · Administration
3. **Role Assignment** — `EMS_LIAISON`
4. **Preconditions & World Stimuli** — `distress.observed || injury.reported || medicalPolicy.required`. Reported breathing difficulty, loss of responsiveness, visible injury, or an agency-required assessment after force. A prior dispatch request does not prove care arrived.
5. **Spatial, Kinematic & Cover Geometry** — Keep a safe access route available for responders. Maintain observation. Stop routine transport or exit animations for the affected person. Delegate remaining scene coverage explicitly. Game constraint — `accessWidth_m >= hostMedicClearance_m, no blocked approach path`.
6. **Micro-Actions & Procedural Tells** — radio_priority, stop_routine, track_response, observe_responsiveness, medical_handoff_ack. Keep the request active until accepted. Record symptoms, times and reported force exposure separately.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_RadioKey`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `SHOULDER_MIC`
   - LOOK_AT_PRIORITY — 1. PATIENT → 2. RESPONDERS → 3. ACCESS
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{unit_id}, medical requested at {location}. {observed_symptoms}.”
   - DELIVERY_MODE — `RADIO_URGENT_SIGNAL100`
   - STRESS_MODULATION — 1.05× rate, 1 semitones, 1.5 s after playback. Priority radio. “Seven, send medical to Market and Pine. One person reports trouble breathing.” To the person, “Help is coming.” Use that assurance only after confirmation.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_REQUEST_MEDICAL`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_REQUEST_MEDICAL`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REQUEST_MEDICAL`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_REQUEST_MEDICAL`
    - Observed guards — `NoAcknowledgment` → `LE_TRAFFIC_REQUEST_MEDICAL`, `RespondersEnRoute` → `LE_TRAFFIC_REQUEST_MEDICAL`, `CareAccepted` → `MedicalHandoff`, `ReturnAuthorized` → `LE_TRAFFIC_MONITOR_WELFARE`.
11. **Administrative & Post-Action Failsafes** — Keep urgent care active through other interrupts. Require acceptance of handoff and record any delay.
12. **Real-World Reference / Doctrine Basis** — Medical triggers are agency and context dependent. Host policy supplies specific post-force requirements. This entry models coordination and observation. [Cambridge PD · 4.1.5 medical aid](https://www.cambridgema.gov/-/media/files/policedepartment/policies/2025policies/wdpolicy41useofforce.pdf#page=6), [Salt Lake City PD · restraint monitoring and medical distress](https://police.slc.gov/wp-content/uploads/2026/12/RELEASE_20261202_T161622_Salt-Lake-City-Police-Department-Policy-Manual.pdf#page=65). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 23. Reconcile people, grounds and incident disposition

1. **ID** — `LE_TRAFFIC_RECONCILE_SCENE`
2. **Domain / Phase** — 3 / High-risk vehicle stops / closeout · Administration
3. **Role Assignment** — `SUPERVISOR_FLS`
4. **Preconditions & World Stimuli** — `grounds.withdrawn || roster.accounted || disposition.changed`. Vehicle roster is exhausted, an identification fails, or authority to continue ends. Check unresolved flights, medical care, property, reports, recordings and any independent custody grounds.
5. **Spatial, Kinematic & Cover Geometry** — Move released actors to a safe accessible area. Keep traffic and door clearance. Never teleport a runner or a distant backup back into place. Preserve a route for departing occupants. Game constraint — `0 m forced actor movement, release route clearance >= capsuleRadius_m`.
6. **Micro-Actions & Procedural Tells** — count_reconcile, release_prompt, property_return_ack, close_radio, save_report. Keep separate flags for vehicle clear, person released and incident resolved. Do not hold a cleared person for paperwork.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Review`
   - UPPER_BODY_ADDITIVE — `Add_Report`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `TABLET`
   - LOOK_AT_PRIORITY — 1. PEOPLE → 2. TRAFFIC → 3. TEAM
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{unit_id}, {verified_disposition}. {remaining_tasks}.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 0.95× rate, 0 semitones, 2.0 s after playback. Explain a correction promptly. “We confirmed this is the wrong vehicle. You’re free to go.” Radio only when accurate. “Seven, stop concluded. Report pending.”
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_RECONCILE_SCENE`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_LISTEN_AND_WAIT`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_RECONCILE_SCENE`
    - Observed guards — `PendingFlight` → `LE_TRAFFIC_REPORT_RUNNER`, `MedicalPending` → `LE_TRAFFIC_REQUEST_MEDICAL`, `Unaccounted` → `LE_TRAFFIC_REASSESS_THREAT`, `LegalHandoff` → `Custody`, `Complete` → `Done`.
11. **Administrative & Post-Action Failsafes** — Do not announce completion with outstanding tasks. Release promptly when authority ends.
12. **Real-World Reference / Doctrine Basis** — Verification, radio status and recording policy inform closeout. The checklist and independent completion flags are SDK design. [Covington County · LPR hit verification](https://www.covingtoncountyal.gov/315/License-Plate-Readers-LPR), [Pittsburgh Police · radio order §§3.10–3.12](https://www.pittsburghpa.gov/files/assets/city/v/1/public-safety/documents/manual-procedural-orders/66-01-radio-communications-general-regulations.pdf#page=3), [Idaho State Police · EHP-06-24 equipment and activation](https://isp.idaho.gov/wp-content/uploads/Procedures/EHP-06-24-Body-Worn-Cameras.pdf#page=2). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 24. Queue a transmission and verify delivery

1. **ID** — `LE_TRAFFIC_KEY_RADIO`
2. **Domain / Phase** — 3 / High-risk vehicle stops / concurrent communications · Coordination
3. **Role Assignment** — `SOLO`
4. **Preconditions & World Stimuli** — `message.queued && channel.granted && !message.superseded`. A new stop, cover request, correction, flight or emergency creates a message with sender, recipients, observation time and priority. Deduplicate retries by message ID.
5. **Spatial, Kinematic & Cover Geometry** — Use the vehicle microphone or shoulder socket appropriate to the rig. Do not couple the officer’s feet to the mic animation. Defer nonessential manual interaction while driving. Game constraint — `micError_m <= rigTolerance_m, 0 deg root turn from keying`.
6. **Micro-Actions & Procedural Tells** — channel_listen, ptt_down, channel_grant, speech_start, ptt_up, wait_ack. On interference keep recipient knowledge unchanged. On a newer location, supersede an unsent old update.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_RadioKey`
   - IK_HAND_ANCHORS — dominant `NONE`, non-dominant `SHOULDER_MIC`
   - LOOK_AT_PRIORITY — 1. SCENE → 2. PARTNER → 3. RADIO
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “{unit_id}, {location}, {vehicle_color} {vehicle_make}, {phonetic_plate}, {occupant_count} visible. Request cover.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 1.02× rate, 0 semitones, 2.0 s after playback. Full call sign, short groups. “Unit Seven, Market at Pine. Tango Quebec four eight one. Blue Courier. Two visible, rear unknown. Request cover.” Leave a reply gap.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_KEY_RADIO`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_KEY_RADIO`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_KEY_RADIO`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_KEY_RADIO`
    - Observed guards — `Busy` → `LE_TRAFFIC_KEY_RADIO`, `Interference` → `LE_TRAFFIC_KEY_RADIO`, `DeliveryConfirmed` → `Done`, `EmergencyPreempted` → `LE_TRAFFIC_KEY_RADIO`.
11. **Administrative & Post-Action Failsafes** — Hold publication until delivery. Retry without duplicating assignments. Give urgent traffic priority.
12. **Real-World Reference / Doctrine Basis** — Call signs and stop information follow agency examples. Plain language, phonetics, priority queues and latency are proposed presentation and transport settings. [Pittsburgh Police · radio order §§3.10–3.12](https://www.pittsburghpa.gov/files/assets/city/v/1/public-safety/documents/manual-procedural-orders/66-01-radio-communications-general-regulations.pdf#page=3), [Acton PD · Traffic Enforcement §4, high-risk stops](https://www.actonma.gov/DocumentCenter/View/10996/501-Traffic-Enforcement#page=6). Pose, rig dimensions, words, timing and transitions are simulation choices.

## 25. Activate recording and manage a failed start

1. **ID** — `LE_TRAFFIC_ACTIVATE_BWC`
2. **Domain / Phase** — 3 / High-risk vehicle stops / concurrent recording · Administration
3. **Role Assignment** — `SOLO`
4. **Preconditions & World Stimuli** — `recordingRequired && !clip.confirmed`. A qualifying dispatch, stop, interview or arrest begins under the selected agency policy. Check whether an existing recording already covers it. Maintain a reason set for overlap.
5. **Spatial, Kinematic & Cover Geometry** — Use the actor’s actual mounting point and keep the lens direction tied to the torso. Distinguish the officer’s gaze from the camera view. No captured image is implied by line of sight. Game constraint — `mountOffset_m = rigChestSocket_m, lens yaw_deg = torsoYaw_deg + mountYaw_deg`.
6. **Micro-Actions & Procedural Tells** — camera_activate, status_check, clip_open_ack, fault_notify, clip_close_ack. A failed start creates a gap record. Reuse an active clip. Close only after all applicable recording reasons end.
7. **Animation Layer Stack** — proposed rig bindings
   - BASE_LOCOMOTION — `Stand_Observe`
   - UPPER_BODY_ADDITIVE — `Add_CameraPress`
   - IK_HAND_ANCHORS — dominant `BWC_BUTTON`, non-dominant `NONE`
   - LOOK_AT_PRIORITY — 1. SCENE → 2. STATUS → 3. SCENE
8. **Voice Synthesis Template & Stress Parameters**
   - TEMPLATE — “Supervisor, {unit_id}. Camera fault. Recording unavailable.”
   - DELIVERY_MODE — `RADIO_ROUTINE`
   - STRESS_MODULATION — 1.00× rate, 0 semitones, 2.0 s after playback. Quiet status cue as configured. If equipment fails, “Supervisor, Seven. Camera fault. Recording unavailable.” Do not play a success tone before backend confirmation.
9. **Audio DSP & Routing Flags** — `IS_3D_LOCAL_VOICE=false`, `IS_RADIO_BUS=true`, `APPLY_BANDPASS_300_3400HZ=true`, `INJECT_SQUELCH_BEEP=true`, `OPEN_MIC_BACKGROUND=false`
10. **State Transitions**
    - `ON_COMPLY` → `LE_TRAFFIC_ACTIVATE_BWC`
    - `ON_PASSIVE_RESISTANCE` → `LE_TRAFFIC_ACTIVATE_BWC`
    - `ON_ACTIVE_RESISTANCE_OR_FLIGHT` → `LE_TRAFFIC_ACTIVATE_BWC`
    - `ON_IMMINENT_LETHAL_THREAT` → `LE_TRAFFIC_REASSESS_THREAT`
    - `ON_TIMEOUT_NO_RESPONSE` → `LE_TRAFFIC_ACTIVATE_BWC`
    - Observed guards — `RecordingConfirmed` → `LE_TRAFFIC_ACTIVATE_BWC`, `FaultReported` → `LE_TRAFFIC_ACTIVATE_BWC`, `OverlappingDuty` → `LE_TRAFFIC_ACTIVATE_BWC`, `AuthorizedEnd` → `Done`.
11. **Administrative & Post-Action Failsafes** — Speak only on a confirmed fault. Never report a recording without a valid backend acknowledgment.
12. **Real-World Reference / Doctrine Basis** — Idaho State Police documents trigger events and equipment reporting. Mount geometry and acknowledgment hooks are proposed adapter behavior. [Idaho State Police · EHP-06-24 equipment and activation](https://isp.idaho.gov/wp-content/uploads/Procedures/EHP-06-24-Body-Worn-Cameras.pdf#page=2). Pose, rig dimensions, words, timing and transitions are simulation choices.
