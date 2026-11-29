# V0.5 SystemC integration

Source, binary and script names follow the current tree. When this was recorded, the AXI bridge sources were `src/ucie/v05_*` and `src/sim/v05_runtime.*`, the campaigns were `simulation/experiments/v05_*.py` and `v08_exclusive_mapping.py`, and the bridge experiment was `v05_integrated` with `configs/v05_systemc_integrated.yaml`.

Profile `v05_systemc_integrated`. The reviewed master and bridge stay the only policy. SystemC supplies timed AXI events and performs the actions that policy returns. The discrete harness still calls `present_read` / `present_write`. Its `systemc_integration` string remains `not_integrated`.

Legacy fault-handling, AXIS and AXI5 profiles leave `v05_integrated` false and keep their previous master path, including BlindRetry where that profile already used it. This run did not rewrite `simulation/results/v05_final` or earlier phase trees.

## Boundary

`ucie::axi_bridge::Master` decides retry, escalation, quiesce and per-id fault state. `ucie::axi_bridge::Bridge` decides handshake legality, same-channel same-ID order, the single watchdog and local abort. `ucie::axi_bridge::Port` is the adapter. `src/sim/bridge_runtime.cpp` is the only timed caller.

One place schedules a master reissue: `Master::launch_due`, reached from the policy thread through `Port::tick`. The new attempt is pushed to the guest queue. The hypervisor reissue deque is not used for these attempts. One place publishes each local response. The legacy transaction watchdog is not armed in this profile. UCIe retry-buffer replay stays in the link and is counted as `transparent_retries`, separate from `master_reissues` and `software_reissues`.

A logical operation keeps its slice id across master reissues. Each attempt gets a new generation. That generation is copied onto the SystemC transaction and used to drop a late response. It is a simulator identity. It does not show that a real bridge can tell late responses apart. The SystemC `logical_id` is the slot id, not the policy logical id.

`integration_level` is `integrated` only after a request is pushed toward UCIe. `partial_write_link` stops while source write data is still being drained and is `timed_master_no_transport`. The differential unit test drives the same `Master` without SystemC and is `policy_event_adapter`. It is a regression of the shared decisions, not a specification oracle.

## What the timed path actually models

For AXI4 memory-mapped traffic the master pin log separates address valid, address handshake, each write-data valid, each write-data handshake, `WLAST`, response valid and response handshake. A clean write in this run accepted the address at 2002 ns and the last write beat at 2003 ns. Independent AW and W ready delays move those times further apart. Offered address and data are checked for stability while a ready delay is running.

`BVALID` is offered only after the address and the final write beat have been accepted, or by a local abort that has reached that same point. A probe that offers a target response before the final beat is refused and the real write then continues. Completion of a normal transfer is the response handshake. A second offer after that handshake is refused and the first response is left as it was.

Reads record one RRESP per beat and `RLAST` on the last beat. In `partial_read_beats` the accepted beat kept RRESP 0 and the three beats completed after the local abort were RRESP 2. Already accepted read data was not issued again.

The UCIe path still carries one packed request after both the address and the final write beat exist. A link failure during the source write burst therefore does not create a partial remote write. FDI clock and ready/valid are not modeled, and no FDI transfer time was added to make the path look cycle-accurate. Delivery for this profile is full-flit. Half-flit effects stay off. This is an AXI4-MM pin and transaction model on the existing UCIe flit schedule. It is not an AXI conformance claim and not a UCIe conformance claim.

The accept thread handshakes one transaction's pins at a time. Once a request is in the transport, the response thread requeues a backpressured completion instead of holding every other id. The target thread is still serial. Different-id progress in this run is progress at the master response pins.

## Policy that now runs on that path

Defaults in the profile are the reviewed draft starts: read retry limit 2, write retry limit 0, consecutive-error limit 3. Retry delay stays unresolved (`-1`) and the retry region stays off unless a cell turns them on and names the values. Experimental delay values were 100 ns, 250 ns and 1000 ns. The experimental region was `0x1000`–`0x1fff`. `quiesce_drops_retry` alone set the consecutive limit to 1 so a queued retry could meet quiesce; that value is not the draft start.

Writes did not get an automatic second master issue. That includes the committed increment whose response was replaced by local SLVERR (`counter` 7 to 8, one commit, zero reissues) and the write that entered the link and was flushed before commit (zero commits, zero reissues). A read inside the experimental region with delay 250 ns reissued once, executed twice, and the second attempt completed OKAY. The same read outside the region, a side-effecting read inside the region, a read with the delay left unresolved, a DECERR, and an exclusive-tagged read did not reissue. DECERR here is an injected response after a real target execution. Address-window decoding was not added. The exclusive tag did not become Exclusive Access.

Retries are queued at response acceptance. A retry whose due time fell during LinkError, or after the link was Active again while the sticky link-error bit was still set, was aborted and not issued. The quiesce cell dropped its queued read the same way. With the draft limit of 3, three write SLVERRs quiesced the master while a read was still open (`v05_open_at_quiesce` 1) and a later write was refused.

Software reissue is a new logical operation. An idempotent store of `0xA5` ran twice and the location remained `0xA5`, with two write applications. An increment issued again while the first attempt was in flight changed the counter from 0 to 2. Neither cell incremented `master_reissues`.

## Watchdog and ordering

The bridge timer starts at the address handshake. The selected stop for a response that arrives in time is response availability; acceptance is the later handshake. If the timer expires while a response is already available, the tick records suppression and does not create a second response. The tie between a response and the timer is the named rule `watchdog_then_offer` or `offer_then_watchdog`, applied at the response instant. Process registration order is not the rule. In this run the watchdog-first tie completed with the watchdog SLVERR. The offer-first tie kept the target OKAY.

An experimental timer of 200 ns fired before a response that had been delayed by 3000 target cycles. The late target response was discarded and did not complete the attempt. A timer of 1 ms of simulated time, and one of 1,000,000 ns, did not fire on the ordinary path. None of these values is `WDT_MST_TIMEOUT`. The composition used by `evaluate_timeouts` is unchanged: one-attempt lower figure 16,009,500 ns, logical-read lower figure 48,028,500 ns, with `any_proven_sufficient` and `candidate_covers_recovery_completion` still false. The 16 ms term is the UCIe minimum LinkError residency used in that sum. It is not an upper bound on completion, and a watchdog of 17 ms is not shown to be sufficient merely because it is larger than that minimum.

If the master accepts a write beat without `WLAST`, or never accepts a response that is already valid, the run stops that transaction with `assumption_violated` and `internal_deadlock` false. The response schema below is what makes an unresolved row distinguishable from OKAY. The committed effect was not rolled back.

Same-channel same-id responses stayed in order: the younger write was held, then B completed at 2114 ns and 2115 ns. A different id with no ready delay completed at 2045 ns while an older id with a 40-cycle ready delay completed at 2076 ns. B and R are not ordered against each other because their ids match.

`commit_before` committed at 2022 ns and completed the local SLVERR at 2024 ns. `commit_at` used no added wait after `commit()` and both timestamps are 2022 ns. That is one thread with no extra wait, not a claim that the two events are physically simultaneous. The late-commit case is reconstructed in the review section. The local SLVERR did not prove that the write had not executed, and it did not cause a second master issue.

## Recovery

Retrain, LinkReset and LinkError stay different. At a forced Retrain the retry buffer held one flit (`retry0` 1). Retrain did not flush it, did not emit a local SLVERR, and the writes completed OKAY. The link reported two transparent replays and zero master reissues.

LinkError and LinkReset each entered with `retry0` 1, one credit held, and `reinit_credits` false. After the destructive flush the snapshot was `retry0` 0, sequence 0, `delivered_slices` 0, and credits were still not reinitialized (`credit_avail` 15, `credit_held` 1). The in-flight write had not committed and completed once, locally, with SLVERR. This does not verify credit rules. The PCIe retry text incorporated by reference is still not in the tree, and the replay limit of 3 remains a parameter.

The generation-less delivered-slice key exists in the negative control, where it collides two generations. The live read-retry path keeps generation in the key and does reissue. A late response after id reuse was discarded; the new attempt completed from its own target response.

## Observers

Local protocol outcome, target effect, effect count, observer knowledge and termination are stored separately. A target OKAY is `SURE_EFFECT` only under the existing basis `assumption_target_okay_certifies_effect_not_exactly_once`. SLVERR and DECERR stay `INDETERMINATE`. `decide()` does not read commit counts or ground-truth notes. The timed path records observed effects on the target model and passes zeros into the policy offer.

Equal final labels are not treated as equal traces. The checks compare the response code, the AXI log, and the timestamps separately. Ground truth remains an evaluation input for the checker and is rejected if it appears in a policy reason.

## Differential result

The unit test `ucie_axi_bridge_port_tests` drives a lost-response write, a read that becomes due for retry, a DECERR and an out-of-region read through `Master` directly and through `Port`. Reissue counts, quiesce, abort counts and final responses matched. SystemC cells that implement the same decisions matched those counts. Timing differs, as it should: the timed path adds pin delays, link time and the experimental timer. No semantic mismatch remained after the retry-due wake and the separate AW/W waits were fixed.

Negative controls that the checker must catch, and did catch, are premature BVALID, a duplicate response, same-id overtake, an injected automatic write retry, stale response attribution, an accepted issue during quiesce, suppression of a new attempt by the generation-less key, a ground-truth leak, a lost credit and a duplicated credit. The live credit audit on the 44 cells reported no loss. That is not a proof of the UCIe credit rules.

## Suite

The first integration tree remains `simulation/results/v05_systemc_integration/` (44 cells, historical). The review tree is `simulation/results/v05_systemc_integration_review/`: 61 cells, 0 failures. That is the tree this section describes. Base commit `2d8e6f8c890bfc4d915d40ddcce1849854e87d23`, with the integration and this review uncommitted. Fresh results use schema `response-obs-1`. `ctest` 59/59, including the shared policy, discrete bridge, MM, AXIS, AXI5 and format tests. Python `simulation/tests` 26 tests OK. The review campaign command is `python3 simulation/experiments/axi_bridge_systemc_campaign.py`.

## Review of the three remaining issues

Result schema `response-obs-1`. `axi_resp` is the accepted response code. Before acceptance the in-memory value is `NONE` and the JSON value is null. A separate offer records whether a code was presented, which code, which source, and when. Acceptance has its own flag, code and timestamp. Per-beat read records use the same split. Historical result trees were not rewritten; they do not carry this schema.

An offered response is not an accepted completion. A missing response is not OKAY. An accepted SLVERR or DECERR is an error completion and is not a successful completion. `UNKNOWN` and `INDETERMINATE` stay fate and knowledge labels. They are not protocol response codes.

### Missing WLAST

The previous report mixed three different facts under the name missing-`WLAST`.

The historical cell never offered the older write's final beat. Its terminal was `UnresolvedMasterData`, not `UnresolvedMasterWlast`. The injection skipped the beat. It did not suppress `WLAST` on a beat the master had already presented. That is why the older write had no transport and no commit.

The younger write shared AXI id 60, completed its own address handshake and its own `WLAST`, and was packed only after that handshake. The target then committed that younger attempt once. Its B response was held by same-channel same-id order and was not accepted. The commit belonged to the younger logical operation. The transport note printed `logical_op=0` because it read AXI5 fields that this profile leaves at zero. The SystemC slot id was the younger transaction.

The packed request was not sent before an accepted final beat. The store-and-forward guards added for this profile fail the run if a write is enqueued before the address handshake and the accepted `WLAST`, or if the target commits a write that never entered transport with that `WLAST`. Those guards are not a claim about every AXI bridge.

The review separates the cases. `missing_wlast` accepts the only data beat with `WLAST` absent (`W_HS_0` at 2003 ns, `WLAST_ABSENT`, terminal `UnresolvedMasterWlast`), does not transport it, does not commit it, and offers no response. A different id completes OKAY. `missing_final_beat` never offers the beat (`FINAL_BEAT_ABSENT`, `UnresolvedMasterData`). `wlast_ready_low` offers `WLAST` while `WREADY` stays low, records no `W` handshake and no commit, and lets another id complete. `delayed_final_beat` packs only after the delayed final handshake and then completes OKAY. `older_incomplete_same_id` is the old scenario under its real name: the older write never sends the final beat; the younger same id accepts `WLAST`, enters transport, commits once at 2052 ns, and is closed on `BlockedOnOlderSameId` without an accepted B. `different_id_while_stalled` lets the other id complete. None of these stalls is reported as an internal deadlock.

### Response fields

`withheld_ready` offers OKAY and does not accept it. `slverr_offered_held` offers SLVERR and does not accept it. Both export `axi_resp` null, `completed_ok` false and `completed_err` false. `partial_read_held` accepts the first beat as OKAY and leaves the next beat offered and unaccepted; the transaction itself is not an accepted completion. `partial_read_beats` keeps the accepted first beat at RRESP 0 and completes the unread beats at RRESP 2. The transaction-level offer stays the first OKAY; the accepted transaction code is SLVERR. `offer_held_through_wdt` keeps the offered OKAY across the 200 ns watchdog and accepts that same OKAY at 2834 ns. `offer_replace_probe` refuses a second code. A later event does not replace an already offered write response.

### Accelerated time and the 16 ms residency

`accelerated_event_order` sets LinkError residency, LinkReset and Retrain to 2,000 ns, except `retry_link_down`, which uses 80,000 ns. Those runs are scheduling tests. They are deviations from the selected 16 ms LinkError minimum. The checker requires the observed LinkError exit minus entry to be at least the configured value, and the configured value to be below 16 ms.

`linkerror_min_residency` sets only the LinkError residency to 16,000,000 ns. Retrain and LinkReset stay at their own 2,000 ns waits. Observed LinkError occupancy in that group is 16,000,000 ns (entry 2022 ns and exit 16,002,022 ns on `min_commit_lost_resp`; the other cells differ only by when the fault is reached). Observed Retrain is 2005 ns to 4005 ns. Observed LinkReset is 2005 ns to 4005 ns. The 16 ms requirement is not applied to those states.

What reproduces at that minimum, in this model:

- `min_commit_lost_resp`: one committed increment, accepted local SLVERR at 2024 ns, zero reissues, knowledge indeterminate. Transport is permitted again at 16,004,022 ns. The local error does not wait for that.
- `min_discard_before_commit`: zero commits, accepted local SLVERR at 2007 ns, zero reissues.
- `min_retry_during_linkerror`: the queued read retry is still live at LinkError entry and is gone before the flush. It is not issued.
- `min_retry_sticky`: the retry is still live after the flush at 16,006,002 ns. Its configured due time is the SLVERR acceptance at 2029 ns plus 20 ms, which is after Active at 16,008,002 ns. It is then aborted because the sticky condition remains, and it is not issued. The abort itself has no separate trace row.
- `min_same_id_recovery`: both same-id writes accept local SLVERR, the older at 2024 ns and the younger at 2026 ns. Zero reissues and zero Retrain. The older write is the one that committed.
- `min_late_after_close`: accepted local SLVERR at 2024 ns, commit at 2022 ns, zero reissues. The target response is created at 17,002,022 ns, after Active at 16,004,022 ns, and is discarded at 17,002,031 ns. A response queued during the residency would have been removed by the flush instead. That is a different event from this late discard.
- `min_recovery_occupied`: LinkError with an occupied retry buffer, residency 16 ms, no Retrain and no LinkReset, credits not reinitialized.

A local error time, the time the target acts, the time recovery permits new transport, and the time a logical operation reaches its reported end are four different times. The minimum residency is not a maximum recovery bound.

### Late commit

`commit_after` is `accelerated_event_order` only because that is the profile default. The cell does not enter LinkError. `commit_after_min_cfg` configures the 16 ms residency and does not enter LinkError either. Both measure the same transaction:

- SystemC id 1, policy logical 0, attempt 0, attempt generation 1, AXI id 10.
- Address handshake 2002 ns, accepted `WLAST` 2003 ns, packed after that beat.
- `BVALID` 2202 ns, `B` handshake 2203 ns, accepted SLVERR from the 200 ns experimental watchdog. The code was offered and accepted. It is not an initializer.
- Target commit 12,022 ns on that same logical operation and attempt generation, through the target thread's extra 10,000 cycles. `v05_master_reissues` is 0. There is no second master issue.
- The response flit is created afterwards. Its `bridge_generation` is 2 because local completion increments that field. `attempt_generation` stays 1. The flit is discarded at 12,033 ns as late after local close.
- Ground-truth notes are not an input to the retry decision. The watchdog decision is the expired experimental timer.

The 16 ms configuration does not move these times. The case does not depend on LinkError residency. The supported statement is only: a local error completion can precede a later remote effect in this model under this configuration. It is not a statement about every bridge or about commercial IP.

## What this still does not settle

This profile collects the write burst and transports one packed request after the address handshake and the accepted final beat. The target process is still serial. FDI clock and ready/valid are not modeled, and half-flit delivery stays off. Attempt generation is a simulator identity. Credit rules and the PCIe retry text are not verified. The replay limit of 3 remains a parameter.

Product retry delay, the retry region, address-window decoding, `WDT_MST_TIMEOUT`, data width, `TDEST` width, the databook, the system clock, exclusive-monitor behavior, SECDED, the CSR map, and the PCIe retry text are unchanged open items. Passing this profile does not move them to verified. The result is not a commercial-IP validation, not a complete AXI or UCIe conformance result, and not a universal safety argument.

## Kurz für Torsten

1. Die alte „missing WLAST“-Zeile war eine Berichtsunschärfe, keine Sendung vor dem letzten Write-Beat. Der ältere Write hat den letzten Beat nie angeboten. Der jüngere Write mit derselben AXI-ID hat sein eigenes `WLAST` abgeschlossen und durfte committen; seine Antwort blieb durch die Reihenfolge blockiert. Ein echter fehlender-`WLAST`-Fall wird jetzt getrennt geprüft und nicht transportiert.
2. Eine ungelöste Transaktion kann nicht mehr als OKAY gelesen werden. `axi_resp` ist null, bis eine Antwort angenommen wurde. Ein nur angebotener Code zählt nicht als Abschluss.
3. Mit der beobachteten LinkError-Mindestverweildauer von 16 ms bleiben diese Aussagen stehen: lokales SLVERR nach einem Commit und vor erneut erlaubtem Transport, Verwerfen vor dem Commit, abgebrochene Read-Retries während LinkError und danach bei sticky Fehler, Same-ID-Reihenfolge, eine späte Antwort nach lokalem Abschluss, und Flush bei belegtem Retry-Puffer. Retrain und LinkReset bleiben bei ihrer eigenen kürzeren Zeit. 16 ms ist keine obere Schranke, und 17 ms ist damit kein belegter Watchdog.
4. Das Gegenbeispiel bleibt: angenommenes lokales SLVERR bei 2203 ns, Ziel-Commit derselben Operation bei 12022 ns, keine zweite Master-Ausgabe. Es hängt nicht an der LinkError-Verweildauer.
5. Gegenüber Torsten tragfähig ist nur: in diesem store-and-forward-Modell kann ein lokaler Fehlerabschluss einem späteren Remote-Effekt vorausgehen. Annahmen: ein gepackter Write erst nach Adresse und angenommenem `WLAST`, serielles Ziel, kein vollständiges FDI-Timing, abstrakte Generationsidentität, ungeklärte Credit- und Retry-Regeln. Das ist keine Aussage über jede Bridge und kein kommerzielles IP.
