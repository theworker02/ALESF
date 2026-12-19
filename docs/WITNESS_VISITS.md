# Witness interviews and follow-up

Run `bin\witness_visit.exe` or build [the example](../examples/dispatch_game/witness_visit.cpp). The host chooses known meeting points and supplies observations. A home appointment represents voluntary contact at an agreed location. It grants no entry authority.

## Host contract

1. Open an ordinary police investigation. Call `scheduleWitnessVisit(visitId, caseId, witnessId, place, location, due)` with a unique visit ID. Choose Scene, Home, Workplace or Station. Only one pending visit per case and witness is allowed. Internal Affairs referrals use their existing review workflow.
2. Call `dispatch(now)` at or after the appointment tick. The low-priority visit competes with other incidents for an available officer from the case agency. A route provider can reject inaccessible locations. Use the ordinary travel API for delays and breakdowns. The assigned officer must arrive within five world units of the destination.
3. After host interaction checks, call `interviewWitness(visitId, officerId, contact, now)`. An empty optional indicates rejected input or state. WitnessContact carries the NPC's perceived account, presence, privacy, interpreter need, willingness, distress and reliability. Numbers range from zero to one. Use Automatic for an NPC or Speak, Decline or Later for explicit choices.
4. Play OfficerDialogue and WitnessDialogue in order. The simulation completes one contact per call. Absence produces no speech. Automatic cooperation depends on willingness, distress, officer empathy and prior encounter trust. Missing privacy or an unmet interpreter need defers testimony. Declining, postponing or recalling nothing generates no accusation. WitnessVisitCompleted identifies the visit and officer.
5. Read `incidents().at(visitId).visit->outcome`. When the witness agrees to a different place or time, schedule a fresh visit ID. The host supplies the agreed address and availability. Use `cancelWitnessVisit` to release an assigned unit or withdraw a queued appointment. The library never infers a witness's home address.
6. A statement is appended to the investigation. A different subsequent account is tagged Revised, which also covers added detail. This does not establish dishonesty. The original account stays available. The last recorded reliability per witness contributes once to the case confidence calculation. The interviewing officer receives case-scoped WitnessInterview knowledge excluded from threat assessment. Other units do not receive it automatically.

Keep snapshot v19, ordered statement arrays and Incident::visit together. Save the IPersistence encounter store separately for trust across sessions. Scope host UI and network delivery to authorized recipients. The example uses scripted scene facts. The SDK does not perform navigation, speech playback or interpretation.

## Design references

The open prompt and record of what the witness recalls draw on the [NIJ eyewitness guide](https://www.ojp.gov/pdffiles1/nij/178240.pdf#page=26). Follow-up prompts draw on the [NIJ trainer's manual](https://www.ojp.gov/nij/eyewitness/188678.pdf#page=31). Timing and venue choices are informed by [College of Policing interview guidance](https://www.college.police.uk/app/investigation/investigative-interviewing/investigative-interviewing). Numerical thresholds and NPC responses are simulation design decisions.
