# Traffic tickets and court appearances

Run `bin/traffic_court.exe` and choose `pay`, `contest` or `summons`. The [example host](../examples/dispatch_game/traffic_court.cpp) drives a simulated traffic stop through document return and release. It supplies example hearing dates and rulings so each route can be reproduced.

## Roadside integration

At LE_ROUTINE_DECIDE choose one action. Prices are fictional credits. Dates are absolute simulation ticks. The last TicketTerms field is the number of additional ticks allowed for check-in.

```cpp
TicketTerms terms{"Turnaquil Municipal Court", "TR-14", 100, true, 5};
bool served = director.advanceRoutine("Summon", now, "C-27", 80, terms);
```

Use `Cite` with mandatory set to false for a payable citation. A mandatory summons can carry a zero fine. Payable tickets need a positive amount. The issuing officer, reason, driver and investigation come from the existing stop. A failed issuance leaves the decision pending. Continue with Explained, Returned and Reentered. Warn remains available without creating a case.

Summon uses the existing PointForm hand anchor, DOCUMENT gaze target and Add_PointForm layer. Use routineSlots for the venue and grounds and the [motion and speech runtime](MOTION_VOICE.md) for playback. Render the date and offense code from `city.trafficCases().at(id).court` on the ticket in the host UI. Render only after successful issuance. An issued notice represents service in this game model. It does not require a signature or simulate mail.

Direct core clients can pass TicketTerms as the final argument to recordTrafficAction for a citation on an active stop. Omitting terms retains legacy citation and payment behavior. Court scheduling is opt-in. No court file is attached to arrests.

## Court workflow

- Query courtCalendar(person) for outstanding case IDs sorted by next deadline then ID. The driver sees payable tickets and hearings. An officer sees hearings where their attendance was requested. Read CourtFile::dueAt() for the current date, and hearings for continuances, reasons, attendance and statements.
- Use openFineAccount and payFine for partial payments or settlement. Receipts must be unique. Full payment closes the ordinary payable track. To contest before or on the response deadline call contestTicket(id, driver, now, date). A scheduled appearance blocks payment until an upheld ruling.
- Call processCourtDeadlines(now, reminderWindow) on a simulation clock. It emits CourtReminder once per date to each outstanding participant. Late unpaid tickets emit TicketOverdue. Missing a scheduled check-in window emits AppearanceMissed for each absent party. Neither creates a warrant, conviction or use-of-force authorization. A court can schedule another hearing with rescheduleHearing, including for an overdue ticket.
- Use rescheduleHearing(id, now, date, reason, true) to summon the issuing officer for a later trial. The appointment emits OfficerSummoned. The host handles travel, scene presence, shift coverage and calendar conflicts. An unavailable officer cannot check in. The simulation does not reserve personnel or automatically drive officers to court.
- Call checkInCourt(id, person, now) during the inclusive check-in window. giveTestimony records one statement per checked-in participant per hearing and adds it to the case investigation. A statement is optional. The host can present photographs or camera evidence using existing investigation systems.
- A trusted court controller calls decideTicket with Upheld or Dismissed and a reason after required parties attend. No automatic verdict is inferred from statements. Dismissal uses the existing refund, record clearing and notification systems. A sustained ticket has court.decidedAt set and court.dismissed false. TrafficCase.state remains Recorded for independent internal review. When Internal Affairs reopens a case, its review supersedes the court workflow. The court file remains available for history.

Treat commands as server-side APIs. Authenticate callers, validate geography and game policy, and assign dates and decisions in the trusted host. Do not expose privileged scheduling or ruling methods directly to a multiplayer client.

## Persistence and testing

Snapshot v21 adds optional TrafficCase.court. Serialize the complete TicketTerms, ordered Hearing vector, reminder and overdue times, updatedAt, decision time, dismissal flag and ruling. Older snapshots must omit the field. Rebuild all C++ consumers. [Regression tests](../tests/core/court_tests.cpp) exercise invalid issuance, payment bypass attempts, officer attendance, partial payment relief and invalid saved hearing data.

## References and design boundaries

[Dallas Municipal Court](https://dallascityhall.com/departments/courtdetentionservices/Pages/Pre-Trial-Hearings-Contest-My-Citation.aspx) describes contesting citations and progressing from pretrial to trial. [Sutter Superior Court](https://www.sutter.courts.ca.gov/divisions/traffic/contest-citation) distinguishes mandatory appearances and describes the citing officer attending trial. The SDK combines these ideas for fictional gameplay. Deadlines, reminders, check-in windows, payment restrictions and case resolution rules are design choices.
