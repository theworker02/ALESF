# Pedestrian encounters · Domain 4

A person filming a voluntary conversation can decline a name request, correct an officer's recollection or walk away. A detention is a separate decision. A protective check needs a second decision. Use the same interface for user input and NPC decisions.

## Evidence and scope

The catalog uses [East Haven policy 427.4, May 2023](https://www.easthaven-ct.gov/DocumentCenter/View/478/Policy-4274---Field-Stops-24511-KB-PDF) as a local reference. Section V.A covers voluntary interviews, including refusal, recording and avoiding coercion. V.B covers observations. V.C covers investigative stops and protective checks. [Terry v. Ohio, 392 U.S. 1 (1968)](https://www.law.cornell.edu/supremecourt/text/392/1) informs the separate weapons-safety gate.

These sources establish principles for the simulation. Dialogue, gesture keys, radio requests, decision thresholds, timers and exact transitions are game designs. No BWC study or universal legal standard is asserted. The policy references in the table identify the closest subsection, including broader courtesy and time-limit provisions for listening and dispatch variations.

## Integration

Use the existing civic_sentinel::high_risk namespace and one StopDirector per active encounter. Construct with a real incident reference and an available police officer. The host owns assignment exclusivity and must end or hand off sessions when the unit is reassigned. The director does not reserve officers across independent directors.

```cpp
StopDirector contact(city, "Park report", "Alpha");
if (contact.beginPedestrian("visitor", now)) {
    contact.advancePedestrian("Approach", now);
    // After navigation confirms there is a clear way past the officer
    contact.advancePedestrian("Clear", now);
}
```

Feed one confirmed event at a time. Inspect current(Layer::Pedestrian) and lookup(state). Generic compliance never supplies a missing observation. Decline or Leave ends voluntary questioning. Pressing record is a dialogue branch. Passive resistance, declining identification and timeout create no grounds. A voluntary departure does not start a chase. A credible imminent threat hands off to Layer::Assessment. The host must resolve that handoff separately. No force, custody, inventory search or arrest is triggered here.

### Independent authority checks

Use trusted simulation-side decisions to classify specific facts. Never concatenate raw player chat into authority claims. A caller must determine whether the fact actually supports its classification. The SDK checks provenance, matching subject, current confidence and timing. It cannot adjudicate the truth of prose.

```cpp
// Example after Alpha receives a relevant dispatch report.
// reviewBy and expires are absolute simulation ticks chosen by host policy.
city.shareKnowledge({"Alpha", "visitor", KnowledgeSource::Dispatch,
                     "offense:reported window damage", confidence, now, expires});
bool stopped = contact.advancePedestrian("Detain", now,
                                          "reported window damage", reviewBy);
```

- Detain from observation or a continuing voluntary conversation needs an exact offense: claim and a future review deadline. Another officer's knowledge, expired claims and uncorroborated witness interviews do not satisfy this gate. Both gates accept direct observation or delivered dispatch with decayed confidence at least city.policy().reasonableSuspicion.
- Safety while detained requires a separate danger: claim indicating armed **and** dangerous circumstances. Pass its suffix as the third argument. Explained enables the exterior check. Safe or loss of safety grounds withdraws contact. Concern hands off for assessment. There is no object extraction and no repeated check within one stop.
- Supply advancePedestrian("Refresh", now) on each simulation update, including silent frames, or supply WorldStimulus.simulationTick on Layer::Pedestrian. Simulation ticks and animation seconds are independent. Disproved, Complete, expiry, lost confidence or reaching the review deadline releases immediately. Read pedestrianDetained() for the current restriction. Release dialogue never delays liberty.
- Release saves an officer-specific EncounterMemory with zero trust penalty. Persist closedPedestrianGrounds in custom stores. Reuse of the same grounds requires a newer observation. Voluntary refusals create no memory. Live director state is session-local. If the host changes identity or assigns another officer, retire the old director.

### Animation and audio

Follow [the motion guide](MOTION_VOICE.md). Set Layer::Pedestrian, face, hands, mic, additiveWeight and model-space anchors matching Stack. BADGE, SAFE_POINT, NOTES and OUTER_CLOTHING are right-hand targets. Supply an exterior point only for an authorized check. No automatic belt reach occurs on this layer. Clip assets, locomotion, collision and contact validation are host responsibilities. The integration test uses sample walk and curl clips.

Supply topic on invitation and detail only when the person has supplied it. Use director.pedestrianSlots(context) with preRender on a worker. Submit the one-shot provider to actor.speakPedestrian(context, stress, rate, rendered). The example in [motion_voice.cpp](../examples/dispatch_game/motion_voice.cpp) covers the entire catalog. Speak on entry, respect cooldowns and cancel ongoing mixer playback when interrupted. Pending lines are discarded on state changes. Demeanor and stable encounter identifiers vary the greeting, choice, questions and closing lines.

## Catalog

All IDs have the LE_PED_ prefix. END closes the layer. HANDOFF transfers to the existing threat assessment. The global interrupts above apply in addition to the listed events.

| State | Behavior | Event → destination | V subsection |
|---|---|---|---|
| OBSERVE | Observe without initiating contact | Approach → SPACE, Leave → END | B |
| SPACE | Make room to pass | Clear → IDENTIFY, Blocked → END | A.3h |
| IDENTIFY | Introduce officer and agency | Introduced → CHOICE | A.3a |
| CHOICE | Explain voluntary status | Interested → INVITE | A.3b |
| INVITE | Ask permission to talk | Yes → ACCOUNT, Recording → FILM, Name → NAME, Repeat → REPHRASE | A.1a |
| FILM | Respect open recording | Continue → ACCOUNT | A.3g5 |
| NAME | Invite a preferred name | Answered → ACCOUNT, Skip → ACCOUNT | A.1b |
| ACCOUNT | Invite an account | Answer → LISTEN, Repeat → REPHRASE | A.3d |
| REPHRASE | Clarify a misunderstood request | Understood → ACCOUNT | A.3c |
| LISTEN | Listen without interrupting | Finished → THANK, Detail → CHECKBACK | A.3c |
| CHECKBACK | Check an account for accuracy | Confirmed → THANK, Correction → LISTEN | A.3d |
| THANK | Close a voluntary interview | Closed → END | A.3c |
| DECLINE | Accept a refusal or departure | Clear → END | A.3g |
| NOTICE | Announce temporary detention | Heard → BASIS | C.4 |
| BASIS | Explain specific grounds | Explained → INQUIRY, Hazard → MOVE | C.12 |
| MOVE | Address a traffic hazard | Safe → INQUIRY | C.10 |
| INQUIRY | Ask a focused stop question | Answer → COMPARE, Silent → COMPARE, Witness → WITNESS | C.16 |
| COMPARE | Compare account with known facts | Check → RADIO, Consistent → REASSESS, Witness → WITNESS | C.12 |
| RADIO | Request a dispatch clarification | Reply → REASSESS | C.17 |
| WITNESS | Await a nearby witness check | Response → REASSESS | C.11 |
| SAFETY | Explain protective scope | Explained → FRISK | C.18a |
| FRISK | Limited outer clothing check | Clear → WITHDRAW, Concern → HANDOFF | C.18f |
| WITHDRAW | End protective contact | Clear → REASSESS | C.18m |
| REASSESS | Reevaluate continuing necessity | Complete → RELEASE | C.17b |
| RELEASE | End detention explicitly | Closed → END | C.17a |

See [compiled behavior definitions](../include/civic_sentinel/policy/pedestrian_catalog.inc) and [regression tests](../tests/core/pedestrian_tests.cpp).
