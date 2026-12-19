# Civilian relief after dismissal

Use the same driver ID for a player and an NPC. The host server authenticates the participant. Amounts use whole unsigned game credits. Choose a smallest unit such as cents and use it consistently. No money moves outside the simulation.

## Record a payment

```cpp
// Initialize once. The account balance survives a snapshot.
if (!city.openFineAccount(driver, 500)) return false;

// During the driver's active traffic stop
if (!city.recordTrafficAction(ticket, driver, officer, TrafficAction::Citation,
                              "Failure to yield", now, 150)) return false;
if (!city.payFine(driver, ticket, receiptId, 100, now)) return false;
```

Use a globally unique receipt ID for each installment. Only the named driver can pay a recorded or upheld fine. The library rejects zero amounts, duplicate receipts, overpayment, insufficient funds and stale payments. Use fineBalance(driver) to read the remaining credits. A missing account returns nullopt. The optional final fine argument defaults to zero, including for arrests.

## Deliver relief

Use the [existing authority and case review process](INTERNAL_AFFAIRS.md#suspension-and-case-correction). On dismissal the balance automatically excludes payments against that case. In the example, 100 credits return to the driver, 50 unpaid credits are cancelled and the balance is 500 again. Read payment totals as `entry.paid()`, `entry.refunded()` and `entry.outstanding()` on a TrafficCase.

- Read `trafficRecord(driver)` for routine checks. It returns only non-dismissed traffic case IDs. Keep trafficCases(), custody history, investigations and snapshots restricted to trusted systems for audit and appeals.
- For both citations and arrests, DismissalNotified and RecordCleared carry case ID and driver ID. FineRefunded fires only for an actual payment and carries the credit amount in detail. Do not credit the SDK balance again. An external economy should reconcile using case ID as the refund key.
- Read `dismissalNotices(driver)` on login and after an event. Display the action, ruling, timestamp and refund. Call `acknowledgeDismissal(driver, caseId)` after the player reads it or the NPC processes it. Read status survives reload.
- Snapshot v15 uses openingBalances and per-case receipts. Older saves have no inferred payments. Historical dismissals appear as unread notices with zero refund. Use an external migration for amounts tracked only by the host.

The Windows footage viewer's --remedies mode uses fictional partially paid citations. [Sherwood’s citation dismissal FAQ](https://www.sherwoodoregon.gov/wp-content/uploads/2025/03/faq_s_photo_radar_dismissal.pdf) describes refunds for dismissed citations. [New York Courts](https://www.nycourts.gov/help/criminal/sealed-records-good-result-favorable-disposition-cpl-ss16050) describes sealing after favorable outcomes. This game policy uses a filtered routine record with retained audit history.
