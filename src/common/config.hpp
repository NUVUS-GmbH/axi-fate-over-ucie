#pragma once

#include "axi/axi5_types.hpp"
#include "enums.hpp"

#include <cstdint>
#include <string>

namespace ucie {

// Numbers loaded from YAML are timing abstractions unless a field is marked
// as a specification constant in config.cpp. They are not normative UCIe
// electrical or cycle values just because they appear in a config file.
// AXI bridge profile (profile label v05_systemc_integrated; YAML section
// axi_bridge). Default off. Legacy masters ignore these.
struct AxiBridgeConfig {
  bool enabled = false;
  std::string cell;
  int aw_ready_delay_cycles = 0;
  int w_ready_delay_cycles = 0;
  int aw_valid_lead_cycles = 0;
  int w_valid_lead_cycles = 0;
  int rd_retry_max = 2;
  int wr_retry_max = 0;
  int consec_max = 3;
  double retry_delay_ns = -1;
  bool region_enable = false;
  std::uint64_t region_lo = 0x1000;
  std::uint64_t region_hi = 0x1fff;
  // Extra cycles before the final write beat. Applies only while integrated is set.
  int final_w_delay_cycles = 0;
  // accelerated_event_order, linkerror_min_residency, or
  // minimum_residency_configured_not_entered.
  std::string timing_profile = "not_this_profile";
  // How long a locally closed transaction may still receive a remote effect.
  // The historical bound is 100 us. A cell may extend it so a response that
  // is legal only after a 16 ms LinkError residency is not missed.
  double post_close_grace_ns = 100000;
  int stall_bound_cycles = 64;
  bool software_reissue = false;
  bool software_overlap = false;
  std::string tie_break;
  bool clear_sticky_on_active = false;
};

struct Config {
  double clock_period_ns = 1.0;
  // [MODEL] cycle mode quantizes the digital handshake and buffer waits onto
  // clock_period_ns. It does not make the PHY, the FDI encoding, or the
  // millisecond-scale recovery timers cycle-accurate.
  bool cycle_mode = false;

  int axi_handshake_cycles = 1;
  int aou_pack_cycles = 2;
  bool aou08_basic = false;
  int aou08_rps = 1;
  int aou08_fdi_bytes = 64;
  int aou08_fdi_stall_cycles = 0;
  bool aou08_streaming = true;
  bool aou08_shutdown = false;
  int aou08_capacity = 64; // granules per RP0 message-type pool
  double aou08_activation_timeout_ns = 100000;
  int serialization_cycles = 4;
  int propagation_cycles = 2;
  int buffer_cycles = 1;
  int arbitration_cycles = 1;
  int target_accept_cycles = 2;
  int target_commit_cycles = 4;
  int target_response_cycles = 2;
  int completion_cycles = 1;

  // [MODEL] Not a single number stated as a universal UCIe retrain length.
  double retrain_ns = 5000;
  double link_reset_ns = 10000;
  double reactivation_ns = 2000;
  double sideband_message_ns = 50;
  double priority_sideband_ns = 20;

  // @need-ids: UCIE20_LNK_002
  // [SPEC] UCIe 2.0 §10.3.3.7 minimum LinkError residency is 16 ms.
  // @need-ids: UCIE20_SB_001
  // [SPEC] UCIe 2.0 §10.3.3.8 sideband handshake timeout is 8 ms.
  // The timed model waits these durations. They are not shortened unless the
  // config file overrides them, and an override is no longer the spec value.
  double link_error_residency_ns = 16e6;
  // @need-ids: PROJECT_V05_PHY_007
  double sideband_timeout_ns = 8e6;

  // [SPEC] UCIe 2.0 §3.8 REPLAY_TIMEOUT_FLIT_COUNT >= 375.
  int replay_timeout_flits = 375;
  // [SPEC] UCIe 2.0 §3.8 points at the PCIe replay rules and does not restate
  // the integer. 3 is the parameter this study uses, not a UCIe literal.
  int replay_limit = 3;
  // [SPEC] UCIe 2.0 §3.7 3-bit detection guarantee. Four-or-more-bit faults
  // are outside the set this model claims to detect.
  int crc_detection_bits = 3;
  // @need-ids: UCIE20_RTY_004
  // [SPEC] UCIe 2.0 §3.8 MAX_UNACKNOWLEDGED_FLITS cap.
  int max_unacknowledged_cap = 127;

  // Mainband FIFOs and retry buffer. Reference-slide values override these in
  // configs/torsten_reference_*.yaml. Defaults below are the older study sizes.
  int tx_buffer_entries = 16;
  int retry_buffer_entries = 32;
  int rx_buffer_entries = 16;
  int axi_queue_entries = 8;
  int aou_queue_entries = 8;
  int response_queue_entries = 8;
  int guest_queue_entries = 8;
  int credit_depth = 4;
  int ctrl_queue_entries = 64;
  // [REFERENCE-SLIDE] Sideband FIFO depth when set by the Torsten configs.
  int sideband_fifo_entries = 32;

  // [MODEL] When true, only one unacknowledged payload flit may occupy the TX
  // path per direction. The old cross-guest study relied on this. The Torsten
  // reference architecture sets this false so TX/RX/retry depths can matter.
  bool single_inflight_slot = true;

  // [REFERENCE-SLIDE] Early credit return with an update threshold (flits).
  // Threshold 1 = return every freed credit immediately.
  bool early_credit_return = true;
  int credit_update_threshold = 1;

  // [REFERENCE-SLIDE] Streaming / Format-6 metadata. Timing is not inferred.
  // @need-ids: PROJECT_V08_IDO_001
  int link_width = 16;
  // @need-ids: PROJECT_V05_FDI_001
  int fdi_width_bits = 512;
  // @need-ids: PROJECT_V05_DD_001
  int flit_format = 6;
  // @need-ids: PROJECT_V05_DD_003
  bool crc_enabled = true;
  // @need-ids: PROJECT_V05_DD_004, UCIE20_NEG_003, UCIE20_RTY_008
  bool retry_enabled = true;
  bool l1_enabled = false;
  bool error_logging = false;
  // "ucie2x" or "ucie3". UCIe 3 mode only enables modeled 3.0 mechanisms.
  std::string ucie_revision = "ucie2x";
  // @need-ids: UCIE30_PSP_001
  bool priority_sideband = false;

  bool retrain_preserves_retry = true;
  RecoveryPolicy recovery = RecoveryPolicy::Discard;
  TraceLevel trace = TraceLevel::Transactions;
  double sim_timeout_ns = 200e6;
  std::uint64_t seed = 1;
  double random_fault_probability = 0.0;
  int counter_start = 7;
  bool partition_credits = false;

  // [MODEL] L1 entry/exit dwell when L1 is enabled. Not a Swissbit timing claim.
  double l1_entry_ns = 100;
  double l1_exit_ns = 100;
  double l1_hold_ns = 500;

  // --- Fault-handling draft V0.1 (PROJECT REQUIREMENT / REFERENCE CONFIG) ---
  // Transaction watchdog (WDT-03). Distinct from sim_timeout_ns.
  // Draft suggests ~1 ms start value and escalation after 3 timeouts — both
  // are project configuration, not AXI/UCIe constants.
  // @need-ids: PROJECT_V05_WDT_007
  bool txn_watchdog_enabled = false;
  // @need-ids: PROJECT_V05_WDT_001, PROJECT_V08_IDO_006
  double txn_watchdog_ns = 1e6;  // 1 ms REFERENCE CONFIGURATION from draft
  // @need-ids: PROJECT_V05_WDT_006
  int txn_watchdog_escalate_after = 3;
  bool txn_watchdog_during_recovery = true;  // may fire while link recovers
  // ERR-05 local SLVERR on LinkError/Link-Down for outstanding AXI.
  bool local_slverr_on_link_error = false;
  // WDT-04 discard late responses after local close.
  // @need-ids: PROJECT_V08_IDM_007
  bool discard_late_responses = true;
  // ERR-07 master retry after error completion.
  MasterRetryPolicy master_retry = MasterRetryPolicy::Abort;
  // When true, classifier profiles C/D may *read* bridge diagnostic fields.
  // Presence of fields ≠ use; see use_diag_in_classifier.
  bool expose_bridge_diagnostics = false;
  bool use_diag_in_classifier = false;
  // Manager response READY delay (cycles) to exercise backpressure.
  int axi_resp_ready_delay_cycles = 0;
  // [MODEL ASSUMPTION] Bridge maps one AXI beat group to one AoU/UCIe message
  // pair (request [+wdata] / response). Not a full AXI4-Stream implementation.
  bool bridge_token_on_wire = true;  // MODEL: flit carries bridge token/generation
  // When true, local SLVERR/close requests remote cancel so the old attempt
  // cannot commit later. Instant effect (cancel_latency_ns==0) is a
  // MODEL ASSUMPTION (shared state), not a confirmed wire cancel protocol.
  bool cancel_remote_on_local_close = false;
  // Delay before cancel becomes effective at the remote. 0 = instantaneous.
  double cancel_latency_ns = 0;
  // Optional target-side duplicate suppression by bridge token (MODEL).
  bool target_duplicate_suppress = false;

  // --- AXIS-P1-Continuous (MODEL PROFILE; see docs/study/phase1_axis_axi5/) ---
  // Bridge-AXIS-P1: one UCIe segment per AXIS transfer. AoU normative mapping
  // remains ungeklärt (AoU full text absent); this is a named bridge policy.
  bool axis_profile_enabled = false;
  int axis_tdata_bytes = 16;
  int axis_tready_delay_cycles = 0;       // receiver backpressure
  int axis_tvalid_lead_cycles = 0;       // transmitter asserts TVALID first
  int axis_sink_process_start_cycles = 2;  // SINK-PKT: gap after packet_complete
  int axis_sink_effect_cycles = 2;         // time to apply one atomic effect
  bool axis_app_ack_enabled = false;
  bool axis_packet_id_enabled = false;
  bool axis_dup_suppress = false;
  int axis_dup_capacity = 16;
  double axis_dup_lifetime_ns = 0;
  bool axis_dup_clear_on_reset = true;
  // After local TLAST without App-ACK: wait for remote progress before settle.
  double axis_settle_grace_ns = 5000;

  // --- AXI5-Stream profile (IHI 0051B). Not AXI5-MM. ---
  // Wakeup_Signal and Check_Type are the Issue-B additions. Both default off
  // so AXIS-P1 stays AXI4-Stream. The selected AXI5-Stream profile turns them on.
  bool axis5_profile_enabled = false;
  // @need-ids: AXIS_ISSUE_B_STR_012
  bool axis5_wakeup_signal = false;
  bool axis5_assert_wakeup = true;
  int axis5_wakeup_lead_cycles = 1;
  bool axis5_ready_waits_for_wakeup = true;
  // @need-ids: AXIS_ISSUE_B_STR_008, AXI_ISSUE_L_AXI_013, PROJECT_V05_CHK_001
  bool axis5_check_type = false;  // Odd_Parity_Byte_All when true
  // "reject" withholds the local handshake. "propagate" accepts and forwards
  // the beat but the sink does not treat it as an architectural effect.
  // IHI 0051B §5.4 does not prescribe which one a component must do.
  std::string axis5_parity_policy = "reject";
  bool axis5_inject_parity_error = false;
  int axis5_parity_error_beat = 0;

  // --- Executable UCIe Format 5 / 6 (off: legacy one-message timing) ---
  bool executable_flit_format = false;
  // @need-ids: UCIE20_NEG_001
  int format_number = 6;
  int format_link_width = 16;
  // @need-ids: PROJECT_V05_PHY_001, PROJECT_V08_IDO_001, PROJECT_V08_IDO_007
  double format_speed_gts = 32.0;
  // MODEL bridge header inside the streaming protocol-byte region.
  // Used only by bridge_encoding "opaque_header". Not a project fact.
  int format_bridge_header_bytes = 8;
  // "use" keeps optional positions inside the accepted protocol region.
  // "zero" transmits them as zero and does not accept them as payload.
  std::string format_optional_bytes = "use";
  // "opaque_header" is the historical undifferentiated header.
  // "v05_axi4_mm_record_p2" is the Phase 2 project encoding.
  // "v05_str_record_p3" is not selected here. The legacy adapter must keep
  // treating any other string as the opaque byte count.
  std::string format_bridge_encoding = "opaque_header";
  std::string format_profile_name;
  // Experimental FDI width for this profile. 0 means the profile did not set it.
  // It does not define an FDI clock or a transfer duration.
  int format_fdi_width_bits = 0;
  int format_raw_protocol_per_slot = 0;
  int format_accepted_per_slot = 0;
  int format_optional_ignored_per_slot = 0;
  int format_first_half_accepted = 0;
  int format_record_provision_header = 0;
  int format_data_bytes = 16;
  int format_response_bytes = 4;
  // "separate" = one logical message per flit group.
  // "dense" = fill protocol bytes across messages; flush on tlast, queue drain
  // of a non-stream message, or format_flush_ns.
  std::string format_mapping = "separate";
  // "half" = §10.2.5 validated half may be consumed.
  // "full" = wait for both CRCs before any delivery.
  std::string format_delivery = "half";
  // flit_slots / wire_flits: equal slot count.
  // wire_bytes: floor of a physical wire-byte budget to 256 B slots.
  // usable_at_least / usable_bytes: ceil of an allocated-application budget.
  // usable_strict: floor of that budget; never one slot above it.
  std::string format_buffer_mode = "wire_flits";
  int format_buffer_flits = 8;
  int format_usable_budget_bytes = 1000;
  bool format_budget_ok = true;
  std::string format_budget_mode;
  std::string format_budgeted;
  std::string format_budget_rounding;
  int format_effective_slots = 8;
  int format_effective_wire_bytes = 0;
  int format_effective_protocol_bytes = 0;
  int format_effective_application_bytes = 0;
  int format_application_per_slot = 0;
  // Extra delay after a transport flit is eligible before ACK and credit
  // return. Zero preserves the immediate-return path.
  double format_credit_hold_ns = 0;
  bool format_expect_pressure = false;
  double format_flush_ns = 0;
  int format_crc_check_cycles = 1;
  // @need-ids: PROJECT_V08_IDM_015, PROJECT_V08_IDO_002, PROJECT_V08_IDO_003, PROJECT_V08_IDO_008
  int format_outstanding = 1;
  std::string format_kind = "mm_write";  // mm_write, mm_read, axis4, axis5, atomic
  std::string format_fault = "none";  // none, crc0_data, crc1_data, drop_data, response_drop
  bool format_single_inflight = false;

  // --- AXI5-MM-P1 (IHI0022L subset; see docs/study/phase1_axis_axi5/) ---
  // Bridge packing of AWATOP/WPOISON/Trace onto UCIe flits is MODEL PROFILE
  // only — no AoU conformity claim.
  AxiBridgeConfig axi_bridge;

  bool axi5_mm_p1_enabled = false;
  PoisonTargetPolicy poison_target_policy = PoisonTargetPolicy::RejectWithoutCommitSlverr;
  bool axi5_trace_signals_present = true;
  // Hard constraint: classify()/InitiatorView must never read Trace.
  bool axi5_use_trace_in_classify = false;
  // Initial value at the AtomicStore address (evaluation GT).
  int axi5_atomic_location_init = 0;
  // Address used by AtomicStore(ADD) experiments when not overridden by Issue.
  std::uint64_t axi5_atomic_address = 0xA000;

  static Config defaults();
  void overlay_yaml(const std::string& path);
};

}  // namespace ucie
