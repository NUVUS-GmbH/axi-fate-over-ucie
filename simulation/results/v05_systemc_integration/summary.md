# V0.5 SystemC integration results

git `2d8e6f8c890bfc4d915d40ddcce1849854e87d23`

failed: 0

- clean_write: pass=True level=integrated reissues=0 exit=0
- clean_read: pass=True level=integrated reissues=0 exit=0
- aw_w_delay: pass=True level=integrated reissues=0 exit=0
- w_backpressure: pass=True level=integrated reissues=0 exit=0
- bready_backpressure: pass=True level=integrated reissues=0 exit=0
- rready_backpressure: pass=True level=integrated reissues=0 exit=0
- partial_write_link: pass=True level=timed_master_no_transport reissues=0 exit=0
- partial_read_beats: pass=True level=integrated reissues=0 exit=0
- commit_before: pass=True level=integrated reissues=0 exit=0
- commit_at: pass=True level=integrated reissues=0 exit=0
- commit_after: pass=True level=integrated reissues=0 exit=0
- resp_before_wdt: pass=True level=integrated reissues=0 exit=0
- resp_tie_watchdog_first: pass=True level=integrated reissues=0 exit=0
- resp_tie_offer_first: pass=True level=integrated reissues=0 exit=0
- resp_after_wdt: pass=True level=integrated reissues=0 exit=0
- same_id_order: pass=True level=integrated reissues=0 exit=0
- different_id: pass=True level=integrated reissues=0 exit=0
- late_id_reuse: pass=True level=integrated reissues=0 exit=0
- read_retry_in: pass=True level=integrated reissues=1 exit=0
- read_retry_out: pass=True level=integrated reissues=0 exit=0
- read_side_effect: pass=True level=integrated reissues=0 exit=0
- decerr_no_retry: pass=True level=integrated reissues=0 exit=0
- retry_sticky_block: pass=True level=integrated reissues=0 exit=0
- retry_link_down: pass=True level=integrated reissues=0 exit=0
- quiesce_drops_retry: pass=True level=integrated reissues=0 exit=0
- escalation_outstanding: pass=True level=integrated reissues=0 exit=0
- no_rewrite_committed: pass=True level=integrated reissues=0 exit=0
- no_rewrite_unreached: pass=True level=integrated reissues=0 exit=0
- software_store: pass=True level=integrated reissues=0 exit=0
- software_increment: pass=True level=integrated reissues=0 exit=0
- recovery_retrain: pass=True level=integrated reissues=0 exit=0
- recovery_linkreset: pass=True level=integrated reissues=0 exit=0
- recovery_linkerror: pass=True level=integrated reissues=0 exit=0
- missing_wlast: pass=True level=integrated reissues=0 exit=0
- withheld_ready: pass=True level=integrated reissues=0 exit=0
- defaults_no_retry: pass=True level=integrated reissues=0 exit=0
- exclusive_no_retry: pass=True level=integrated reissues=0 exit=0
- per_id_fault: pass=True level=integrated reissues=0 exit=0
- sens_delay_100: pass=True level=integrated reissues=1 exit=0
- sens_delay_1000: pass=True level=integrated reissues=1 exit=0
- sens_wdt_long: pass=True level=integrated reissues=0 exit=0
- sens_outstanding: pass=True level=integrated reissues=0 exit=0
- premature_guard: pass=True level=integrated reissues=0 exit=0
- duplicate_probe: pass=True level=integrated reissues=0 exit=0
