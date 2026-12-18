#include "sim/modules.hpp"
#include "sim/bridge_runtime.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string_view>

namespace ucie {
namespace {

std::string json_escape(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  for (char ch : text) {
    switch (ch) {
      case '\\': out += "\\\\"; break;
      case '"': out += "\\\""; break;
      case '\n': out += "\\n"; break;
      default: out += ch; break;
    }
  }
  return out;
}

void mkdir_p(const std::string& path) {
  if (path.empty()) return;
  std::string cur;
  for (std::size_t i = 0; i < path.size(); ++i) {
    cur.push_back(path[i]);
    if (path[i] == '/' || i + 1 == path.size()) {
      if (cur == "/") continue;
      mkdir(cur.c_str(), 0755);
    }
  }
}

constexpr const char* kResultSchema = "response-obs-1";

void write_code(std::ostream& js, bool valid, AxiResp code) {
  if (!valid || code == AxiResp::None) js << "null";
  else js << "\"" << to_string(code) << "\"";
}

void write_time(std::ostream& js, double value) {
  if (value < 0) js << "null";
  else js << value;
}

double pct(std::vector<double> values, double p) {
  if (values.empty()) return -1;
  std::sort(values.begin(), values.end());
  const double rank = p * static_cast<double>(values.size() - 1);
  const auto lo = static_cast<std::size_t>(std::floor(rank));
  const auto hi = static_cast<std::size_t>(std::ceil(rank));
  if (lo == hi) return values[lo];
  const double w = rank - static_cast<double>(lo);
  return values[lo] * (1.0 - w) + values[hi] * w;
}

}  // namespace

// @need-ids: NUVUS_MODEL_RUN_001
void write_run_outputs(const World& world, const RunResult& result, const Verdict& verdict,
                       const std::string& dir) {
  if (dir.empty()) return;
  mkdir_p(dir);
  std::ofstream csv(dir + "/trace.csv");
  csv << "time_ns,event,component,transaction_id,guest_id,state,details\n";
  csv.setf(std::ios::fixed);
  csv.precision(3);
  for (const auto& row : world.trace) {
    csv << row.time_ns << ',' << row.event << ',' << row.component << ',' << row.transaction_id << ','
        << row.guest_id << ',' << row.state << ',' << '"' << json_escape(row.details) << "\"\n";
  }
  std::ofstream text(dir + "/trace.txt");
  text.setf(std::ios::fixed);
  text.precision(3);
  for (const auto& row : world.trace) {
    text << row.time_ns << " ns  " << row.details << "\n";
  }
  std::ofstream occ(dir + "/occupancy.csv");
  occ << "time_ns,queue,occupancy\n";
  occ.setf(std::ios::fixed);
  occ.precision(3);
  for (const auto& sample : world.occupancy) occ << sample.time_ns << ',' << sample.name << ',' << sample.occupancy << "\n";
  std::ofstream states(dir + "/link_state.csv");
  states << "time_ns,state\n";
  states.setf(std::ios::fixed);
  states.precision(3);
  for (const auto& sample : world.states) states << sample.time_ns << ',' << sample.state << "\n";

  if (world.cfg.aou08_basic) {
    std::ofstream raw(dir + "/aou08_wire.csv");
    raw << "time_ns,side,seq,replay,crc_ok,dropped,wire_hex\n";
    for (const auto& record : world.aou08.wire_trace) {
      const auto& f = record.flit;
      raw << std::dec << record.time_ns << ',' << record.side << ',' << unsigned(f.seq) << ','
          << f.replay << ',' << f.crc_ok << ',' << f.drop << ',';
      for (auto b : f.aou08_wire) raw << std::hex << std::setfill('0') << std::setw(2) << unsigned(b);
      raw << '\n';
    }
  }
  std::ofstream js(dir + "/result.json");
  js.setf(std::ios::fixed);
  js.precision(3);
  js << "{\n";
  js << "  \"result_schema\": \"" << kResultSchema << "\",\n";
  js << "  \"experiment\": \"" << json_escape(result.experiment) << "\",\n";
  js << "  \"pass\": " << (verdict.pass ? "true" : "false") << ",\n";
  js << "  \"counter\": " << result.counter << ",\n";
  js << "  \"atomic_value\": " << result.atomic_value << ",\n";
  js << "  \"atomic_ops_applied\": " << result.atomic_ops_applied << ",\n";
  js << "  \"axi5_commit_watermark\": " << result.axi5_commit_watermark << ",\n";
  js << "  \"converged\": " << (result.converged ? "true" : "false") << ",\n";
  js << "  \"deadlock\": " << (result.deadlock ? "true" : "false") << ",\n";
  js << "  \"crc_failures\": " << result.crc_failures << ",\n";
  js << "  \"retrain_events\": " << result.retrain_events << ",\n";
  js << "  \"linkerror_events\": " << result.linkerror_events << ",\n";
  js << "  \"linkreset_events\": " << result.linkreset_events << ",\n";
  js << "  \"max_retry_occupancy\": " << result.max_retry_occupancy << ",\n";
  js << "  \"resources\": {\n";
  js << "    \"retry_buffer_peak\": " << result.resources.retry_buffer_peak << ",\n";
  js << "    \"tx_slot_hold_ns\": [" << result.resources.tx_slot_hold_ns[0] << ", "
     << result.resources.tx_slot_hold_ns[1] << ", " << result.resources.tx_slot_hold_ns[2] << "],\n";
  js << "    \"tx_slot_hold_replay_ns\": [" << result.resources.tx_slot_hold_replay_ns[0] << ", "
     << result.resources.tx_slot_hold_replay_ns[1] << ", " << result.resources.tx_slot_hold_replay_ns[2]
     << "],\n";
  // Key names are the cross-guest study's ("guest B" = protected guest,
  // "guest A" = interfering guest); simulation/experiments/cross_guest_ffi.py reads them.
  js << "    \"guest_b_wait_arbitration_ns\": " << result.watched_guest_waits.arbitration_ns << ",\n";
  js << "    \"guest_b_wait_guest_a_normal_ns\": " << result.watched_guest_waits.interfering_traffic_ns << ",\n";
  js << "    \"guest_b_wait_guest_a_replay_ns\": " << result.watched_guest_waits.interfering_replay_ns << ",\n";
  js << "    \"guest_b_wait_own_replay_ns\": " << result.watched_guest_waits.own_replay_ns << ",\n";
  js << "    \"guest_b_wait_credit_ns\": " << result.watched_guest_waits.credit_ns << ",\n";
  js << "    \"guest_b_wait_target_ns\": " << result.watched_guest_waits.target_ns << ",\n";
  js << "    \"guest_b_wait_response_ns\": " << result.watched_guest_waits.response_ns << ",\n";
  js << "    \"guest_b_wait_recovery_ns\": " << result.watched_guest_waits.recovery_ns << ",\n";
  js << "    \"guest_a_replay_attempts\": " << result.resources.interfering_replay_attempts << ",\n";
  js << "    \"reserved_slots_granted\": " << result.resources.reserved_slots_granted << ",\n";
  js << "    \"yield_events\": " << result.resources.yield_events << ",\n";
  js << "    \"stall_credit_ns\": " << result.resources.stall_credit_ns << ",\n";
  js << "    \"stall_retry_cap_ns\": " << result.resources.stall_retry_cap_ns << ",\n";
  js << "    \"stall_tx_slot_ns\": " << result.resources.stall_tx_slot_ns << ",\n";
  js << "    \"stall_events\": " << result.resources.stall_events << ",\n";
  js << "    \"peak_credits_held\": " << result.resources.peak_credits_held << ",\n";
  js << "    \"peak_retry_slots\": " << result.resources.peak_retry_slots << ",\n";
  js << "    \"peak_occupied_protocol_bytes\": " << result.resources.peak_occupied_protocol_bytes << ",\n";
  js << "    \"peak_occupied_application_bytes\": " << result.resources.peak_occupied_application_bytes << ",\n";
  js << "    \"peak_allocated_protocol_bytes\": " << result.resources.peak_allocated_protocol_bytes << ",\n";
  js << "    \"peak_allocated_raw_protocol_bytes\": " << result.resources.peak_allocated_raw_protocol_bytes << ",\n";
  js << "    \"peak_allocated_wire_bytes\": " << result.resources.peak_allocated_wire_bytes << ",\n";
  js << "    \"peak_occupied_metadata_bytes\": " << result.resources.peak_occupied_metadata_bytes << ",\n";
  js << "    \"peak_occupied_optional_ignored_bytes\": " << result.resources.peak_occupied_optional_ignored_bytes << "\n";
  js << "  },\n";
  js << "  \"fault_time_ns\": " << result.fault_time_ns << ",\n";
  js << "  \"detection_time_ns\": " << result.detection_time_ns << ",\n";
  js << "  \"link_error_time_ns\": " << result.link_error_time_ns << ",\n";
  js << "  \"recovery_time_ns\": " << result.recovery_time_ns << ",\n";
  js << "  \"safe_notify_time_ns\": " << result.safe_notify_time_ns << ",\n";
  js << "  \"safe_entry_time_ns\": " << result.safe_entry_time_ns << ",\n";
  js << "  \"priority_sideband_ns\": " << result.priority_sideband_ns << ",\n";
  js << "  \"normal_sideband_ns\": " << result.normal_sideband_ns << ",\n";
  js << "  \"fate_label_collision_abc\": " << (verdict.fate_label_collision_abc ? "true" : "false") << ",\n";
  js << "  \"fate_label_collision_d\": " << (verdict.fate_label_collision_d ? "true" : "false") << ",\n";
  js << "  \"tx_peak\": " << result.tx_peak << ",\n";
  js << "  \"rx_peak\": " << result.rx_peak << ",\n";
  js << "  \"sideband_peak\": " << result.sideband_peak << ",\n";
  js << "  \"sideband_max_latency_ns\": " << result.sideband_max_latency_ns << ",\n";
  js << "  \"credits_consumed\": " << result.credits_consumed << ",\n";
  js << "  \"credits_returned\": " << result.credits_returned << ",\n";
  js << "  \"format_stalls\": [\n";
  {
    const std::size_t nstall = std::min<std::size_t>(world.format_stalls.size(), 400);
    for (std::size_t i = 0; i < nstall; ++i) {
      const auto& stall = world.format_stalls[i];
      js << "    {\"start_ns\": " << stall.start_ns << ", \"end_ns\": " << stall.end_ns
         << ", \"side\": " << stall.side << ", \"reason\": \"" << json_escape(stall.reason) << "\"}";
      if (i + 1 != nstall) js << ",";
      js << "\n";
    }
  }
  js << "  ],\n";
  js << "  \"l1_events\": " << result.l1_events << ",\n";
  js << "  \"error_log_entries\": " << result.error_log_entries << ",\n";
  js << "  \"txn_watchdog_fires\": " << world.watchdog_stats.txn_watchdog_fires << ",\n";
  js << "  \"late_responses_discarded\": " << world.late_responses_discarded << ",\n";
  js << "  \"txn_watchdog_escalated\": " << (world.watchdog_stats.txn_watchdog_escalated ? "true" : "false") << ",\n";
  js << "  \"recovery_policy\": \"" << static_cast<int>(world.run.policy) << "\",\n";
  js << "  \"fate_equal_abc\": "
     << ((result.transactions.empty() ||
          (result.transactions[0].visible.fate_a == result.transactions[0].visible.fate_b &&
           result.transactions[0].visible.fate_a == result.transactions[0].visible.fate_c))
             ? "true"
             : "false")
     << ",\n";
  js << "  \"single_inflight_slot\": " << (world.cfg.single_inflight_slot ? "true" : "false") << ",\n";
  js << "  \"retry_buffer_entries\": " << world.cfg.retry_buffer_entries << ",\n";
  js << "  \"tx_buffer_entries\": " << world.cfg.tx_buffer_entries << ",\n";
  js << "  \"rx_buffer_entries\": " << world.cfg.rx_buffer_entries << ",\n";
  js << "  \"credit_update_threshold\": " << world.cfg.credit_update_threshold << ",\n";
  js << "  \"early_credit_return\": " << (world.cfg.early_credit_return ? "true" : "false") << ",\n";
  js << "  \"crc_enabled\": " << (world.cfg.crc_enabled ? "true" : "false") << ",\n";
  js << "  \"executable_flit_format\": " << (world.cfg.executable_flit_format ? "true" : "false") << ",\n";
  js << "  \"format_number\": " << world.cfg.format_number << ",\n";
  js << "  \"format_mapping\": \"" << json_escape(world.cfg.format_mapping) << "\",\n";
  js << "  \"format_delivery\": \"" << json_escape(world.cfg.format_delivery) << "\",\n";
  js << "  \"format_kind\": \"" << json_escape(world.cfg.format_kind) << "\",\n";
  js << "  \"format_fault\": \"" << json_escape(world.cfg.format_fault) << "\",\n";
  js << "  \"format_data_bytes\": " << world.cfg.format_data_bytes << ",\n";
  js << "  \"format_response_bytes\": " << world.cfg.format_response_bytes << ",\n";
  js << "  \"format_buffer_mode\": \"" << json_escape(world.cfg.format_buffer_mode) << "\",\n";
  js << "  \"format_buffer_flits\": " << world.cfg.format_buffer_flits << ",\n";
  js << "  \"format_usable_budget_bytes\": " << world.cfg.format_usable_budget_bytes << ",\n";
  js << "  \"format_budget_ok\": " << (world.cfg.format_budget_ok ? "true" : "false") << ",\n";
  js << "  \"format_budget_mode\": \"" << json_escape(world.cfg.format_budget_mode) << "\",\n";
  js << "  \"format_budgeted\": \"" << json_escape(world.cfg.format_budgeted) << "\",\n";
  js << "  \"format_budget_rounding\": \"" << json_escape(world.cfg.format_budget_rounding) << "\",\n";
  js << "  \"format_effective_slots\": " << world.cfg.format_effective_slots << ",\n";
  js << "  \"format_effective_wire_bytes\": " << world.cfg.format_effective_wire_bytes << ",\n";
  js << "  \"format_effective_protocol_bytes\": " << world.cfg.format_effective_protocol_bytes << ",\n";
  js << "  \"format_effective_application_bytes\": " << world.cfg.format_effective_application_bytes << ",\n";
  js << "  \"format_application_per_slot\": " << world.cfg.format_application_per_slot << ",\n";
  js << "  \"format_credit_hold_ns\": " << world.cfg.format_credit_hold_ns << ",\n";
  js << "  \"credit_depth\": " << world.cfg.credit_depth << ",\n";
  js << "  \"format_flush_ns\": " << world.cfg.format_flush_ns << ",\n";
  js << "  \"format_link_width\": " << world.cfg.format_link_width << ",\n";
  js << "  \"format_speed_gts\": " << world.cfg.format_speed_gts << ",\n";
  js << "  \"format_outstanding\": " << world.cfg.format_outstanding << ",\n";
  js << "  \"format_flits_sent\": " << world.format_stats.format_flits_sent << ",\n";
  js << "  \"format_protocol_bytes\": " << world.format_stats.format_protocol_bytes << ",\n";
  js << "  \"format_pad_bytes\": " << world.format_stats.format_pad_bytes << ",\n";
  js << "  \"format_optional_bytes\": \"" << json_escape(world.cfg.format_optional_bytes) << "\",\n";
  js << "  \"format_bridge_encoding\": \"" << json_escape(world.cfg.format_bridge_encoding) << "\",\n";
  js << "  \"format_profile\": \"" << json_escape(world.cfg.format_profile_name) << "\",\n";
  js << "  \"format_bridge_header_bytes\": " << world.cfg.format_bridge_header_bytes << ",\n";
  js << "  \"format_fdi_width_bits\": " << world.cfg.format_fdi_width_bits << ",\n";
  js << "  \"format_raw_protocol_per_slot\": " << world.cfg.format_raw_protocol_per_slot << ",\n";
  js << "  \"format_accepted_per_slot\": " << world.cfg.format_accepted_per_slot << ",\n";
  js << "  \"format_optional_ignored_per_slot\": " << world.cfg.format_optional_ignored_per_slot << ",\n";
  js << "  \"format_first_half_accepted\": " << world.cfg.format_first_half_accepted << ",\n";
  js << "  \"format_v05_provision_header\": " << world.cfg.format_record_provision_header << ",\n";
  js << "  \"format_optional_ignored_bytes\": " << world.format_stats.format_optional_ignored_bytes << ",\n";
  js << "  \"format_metadata_bytes\": " << world.format_stats.format_metadata_bytes << ",\n";
  js << "  \"fdi_protocol_retrain_requests\": " << world.fdi_protocol_retrain_requests << ",\n";
  js << "  \"credit_model\": \"" << (world.cfg.aou08_basic ? "aou08_per_rp_per_type_granules" : "study_one_per_transport_flit") << "\",\n";
  js << "  \"aou08_error\": \"" << json_escape(world.aou08.endpoints[0].error()) << "\",\n";
  js << "  \"aou08_capacity_granules\": " << world.cfg.aou08_capacity << ",\n";
  js << "  \"aou08_available_granules\": [";
  for (int side = 0; side < 2; ++side) {
    if (side) js << ',';
    js << '[';
    for (unsigned t = 1; t <= 5; ++t) {
      if (t > 1) js << ',';
      js << world.aou08.endpoints[side].available(0, static_cast<aou08::Type>(t));
    }
    js << ']';
  }
  js << "],\n";
  js << "  \"aou08_resource_planes\": " << world.cfg.aou08_rps << ",\n";
  js << "  \"aou08_fdi_bytes\": " << world.cfg.aou08_fdi_bytes << ",\n";
  js << "  \"aou08_fdi_tx_beats\": " << world.aou08.fdi_tx_beats << ",\n";
  js << "  \"aou08_fdi_rx_beats\": " << world.aou08.fdi_rx_beats << ",\n";
  js << "  \"aou08_fdi_cancels\": " << world.aou08.fdi_cancels << ",\n";
  js << "  \"aou08_deactivations\": " << world.aou08.deactivations << ",\n";
  js << "  \"aou08_all_available_granules\": [";
  for (unsigned side=0;side<2;++side) {
    if(side) js << ','; js << '[';
    for(unsigned rp=0;rp<world.aou08.endpoints[side].config().rps;++rp) {
      if(rp) js << ','; js << '[';
      for(unsigned type=0;type<5;++type) {
        if(type) js << ','; js << world.aou08.read_register(side,0x200+(rp*5+type)*4);
      }
      js << ']';
    }
    js << ']';
  }
  js << "],\n";
  js << "  \"aou08_basic\": " << (world.cfg.aou08_basic ? "true" : "false") << ",\n";
  js << "  \"aou08_frames_tx\": " << world.aou08.frames_tx << ",\n";
  js << "  \"aou08_frames_rx\": " << world.aou08.frames_rx << ",\n";
  js << "  \"aou08_messages_rx\": " << world.aou08.messages_rx << ",\n";
  js << "  \"aou08_activations\": " << world.aou08.activations << ",\n";
  js << "  \"aou08_settled\": " << (world.aou08.settled() ? "true" : "false") << ",\n";
  js << "  \"early_credit_return_defined\": false,\n";
  js << "  \"axis5_profile\": " << (world.cfg.axis5_profile_enabled ? "true" : "false") << ",\n";
  js << "  \"retry_enabled\": " << (world.cfg.retry_enabled ? "true" : "false") << ",\n";
  js << "  \"ucie_revision\": \"" << json_escape(world.cfg.ucie_revision) << "\",\n";
  js << "  \"error_log\": [\n";
  for (std::size_t i = 0; i < world.error_log.size(); ++i) {
    const auto& e = world.error_log[i];
    js << "    {\"time_ns\": " << e.time_ns << ", \"kind\": \"" << json_escape(e.kind)
       << "\", \"retry_count\": " << e.retry_count << ", \"retry_occupancy\": " << e.retry_occupancy
       << ", \"tx_occupancy\": " << e.tx_occupancy << ", \"rx_occupancy\": " << e.rx_occupancy
       << ", \"credit_available\": " << e.credit_available << ", \"credit_held\": " << e.credit_held
       << ", \"transaction_id\": " << e.transaction_id << ", \"details\": \"" << json_escape(e.details)
       << "\"}";
    if (i + 1 != world.error_log.size()) js << ",";
    js << "\n";
  }
  js << "  ],\n";
  js << "  \"recovery_snapshots\": [\n";
  for (std::size_t i = 0; i < world.recovery_snapshots.size(); ++i) {
    const auto& s = world.recovery_snapshots[i];
    js << "    {\"transition\": \"" << json_escape(s.transition) << "\", \"time_ns\": " << s.time_ns
       << ", \"tx_fifo\": " << s.tx_fifo << ", \"rx_fifo\": " << s.rx_fifo
       << ", \"retry_buffer\": " << s.retry_buffer << ", \"credit_available\": " << s.credit_available
       << ", \"credit_held\": " << s.credit_held << ", \"outstanding_axi\": " << s.outstanding_axi
       << ", \"outstanding_responses\": " << s.outstanding_responses << ", \"classification\": \""
       << json_escape(s.classification) << "\"}";
    if (i + 1 != world.recovery_snapshots.size()) js << ",";
    js << "\n";
  }
  js << "  ],\n";
  js << "  \"transactions\": [\n";
  for (std::size_t i = 0; i < result.transactions.size(); ++i) {
    const auto& tx = result.transactions[i];
    js << "    {\"id\": " << tx.logical_id << ", \"guest\": " << tx.guest_id
       << ", \"op\": \"" << to_string(tx.op) << "\""
       << ", \"commit_count\": " << tx.ground.architectural_commit_count
       << ", \"fate_a\": \"" << to_string(tx.visible.fate_a) << "\""
       << ", \"fate_b\": \"" << to_string(tx.visible.fate_b) << "\""
       << ", \"fate_c\": \"" << to_string(tx.visible.fate_c) << "\""
       << ", \"fate_d\": \"" << to_string(tx.visible.fate_d) << "\""
       << ", \"completed_ok\": " << (tx.visible.axi_completed_ok ? "true" : "false")
       << ", \"completed_err\": " << (tx.visible.axi_completed_err ? "true" : "false")
       << ", \"axi_resp\": ";
    write_code(js, tx.visible.resp_accepted, tx.visible.axi_resp);
    js << ", \"resp_source\": \""
       << (tx.visible.resp_accepted ? to_string(tx.visible.axi_resp_source) : std::string_view("NONE")) << "\""
       << ", \"resp_offered\": " << (tx.visible.resp_offered ? "true" : "false")
       << ", \"resp_offered_code\": ";
    write_code(js, tx.visible.resp_offer_valid, tx.visible.offered_resp);
    js << ", \"resp_offered_source\": \""
       << (tx.visible.resp_offer_valid ? to_string(tx.visible.offered_source) : std::string_view("NONE")) << "\""
       << ", \"resp_offer_ns\": ";
    write_time(js, tx.visible.t_resp_offer_ns);
    js << ", \"resp_accepted\": " << (tx.visible.resp_accepted ? "true" : "false")
       << ", \"resp_accepted_code\": ";
    write_code(js, tx.visible.resp_accepted, tx.visible.axi_resp);
    js << ", \"resp_accept_ns\": ";
    write_time(js, tx.visible.resp_accepted ? tx.t_completion_ns : -1);
    js << ", \"proto_state\": \"" << to_string(tx.proto.state) << "\""
       << ", \"knowledge_a\": \"" << to_string(tx.visible.knowledge_a) << "\""
       << ", \"knowledge_d\": \"" << to_string(tx.visible.knowledge_d) << "\""
       << ", \"late_responses_discarded\": " << tx.bridge.late_responses_discarded
       << ", \"txn_watchdog_fired\": " << (tx.visible.txn_watchdog_fired ? "true" : "false")
       << ", \"burst_len\": " << tx.proto.burst_len
       << ", \"beats_responded\": " << tx.proto.beats_responded
       << ", \"beat_handshake_count\": " << tx.proto.beat_handshake_count
       << ", \"resp_backpressured\": " << (tx.proto.resp_backpressured ? "true" : "false")
       << ", \"resp_ready_to_handshake_ns\": " << tx.proto.resp_ready_to_handshake_ns
       << ", \"deadline_violated\": " << (tx.visible.deadline_violated ? "true" : "false")
       << ", \"latency_ns\": " << tx.latency_ns()
       << ", \"ambiguity_window_ns\": " << tx.ambiguity_window_ns
       << ", \"ambiguity_open\": " << (tx.ambiguity_open ? "true" : "false")
       << ", \"retry_count\": " << tx.retry_count
       << ", \"replay_count\": " << tx.replay_count
       << ", \"software_retries\": " << tx.software_retry_count
       << ", \"completion_received\": " << (tx.completion_received ? "true" : "false")
       << ", \"axi_id\": " << tx.axi_id
       << ", \"bridge_token\": " << tx.bridge.token
       << ", \"bridge_generation\": " << tx.bridge.generation
       << ", \"completing_token\": " << tx.bridge.completing_token
       << ", \"completing_token_set\": " << (tx.bridge.completing_token_set ? "true" : "false")
       << ", \"allow_remote_continue\": " << (tx.bridge.allow_remote_continue ? "true" : "false")
       << ", \"fate_c_without_diag\": \"" << to_string(tx.visible.fate_c_without_diag) << "\""
       << ", \"fate_d_without_diag\": \"" << to_string(tx.visible.fate_d_without_diag) << "\""
       << ", \"diag_never_handed\": " << (tx.visible.diag_never_handed ? "true" : "false")
       << ", \"diag_missing_ack\": " << (tx.visible.diag_missing_ack ? "true" : "false")
       << ", \"cancel_requested\": " << (tx.bridge.cancel_requested ? "true" : "false")
       << ", \"cancel_effective_ns\": " << tx.bridge.cancel_effective_ns
       << ", \"axis_enabled\": " << (tx.axis.enabled ? "true" : "false")
       << ", \"axis_sink\": \"" << (tx.axis.sink == AxisSinkKind::Imm ? "IMM" : "PKT") << "\""
       << ", \"axis_local_beats\": " << tx.axis.local_beats_accepted
       << ", \"axis_local_bytes\": " << tx.axis.local_bytes_accepted
       << ", \"axis_remote_beats\": " << tx.axis.remote_beats_accepted
       << ", \"axis_remote_bytes\": " << tx.axis.remote_bytes_accepted
       << ", \"axis_remote_packet_complete\": " << (tx.axis.remote_packet_complete ? "true" : "false")
       << ", \"axis_processing_started\": " << (tx.axis.processing_started ? "true" : "false")
       << ", \"axis_app_effects\": " << tx.axis.app_effects
       << ", \"axis_bytes_committed\": " << tx.axis.bytes_committed
       << ", \"axis_local_tlast\": " << (tx.axis.local_tlast_accepted ? "true" : "false")
       << ", \"axis_protocol_error\": " << (tx.axis.protocol_error ? "true" : "false")
       << ", \"axis_app_ack_received\": " << (tx.axis.app_ack_received ? "true" : "false")
       << ", \"axis_packet_op_id\": " << tx.axis.packet_op_id
       << ", \"axis_dup_suppress_hit\": " << (tx.axis.dup_suppress_hit ? "true" : "false")
       << ", \"axis5\": " << (tx.axis.axis5 ? "true" : "false")
       << ", \"axis_twakeup\": " << (tx.axis.twakeup ? "true" : "false")
       << ", \"axis_t_wakeup_ns\": " << tx.axis.t_wakeup_ns
       << ", \"axis_parity_error\": " << (tx.axis.parity_error ? "true" : "false")
       << ", \"axis_wakeup_blocked\": " << (tx.axis.wakeup_blocked ? "true" : "false")
       << ", \"axis_parity_policy\": \"" << json_escape(tx.axis.parity_policy) << "\""
       << ", \"t_pack_ready_ns\": " << tx.t_pack_ready_ns
       << ", \"t_tx_start_ns\": " << tx.t_tx_start_ns
       << ", \"t_tx_half_ns\": " << tx.t_tx_half_ns
       << ", \"t_tx_finish_ns\": " << tx.t_tx_finish_ns
       << ", \"t_rx_first_ns\": " << tx.t_rx_first_ns
       << ", \"t_integrity_ns\": " << tx.t_integrity_ns
       << ", \"t_remote_deliver_ns\": " << tx.t_remote_deliver_ns
       << ", \"t_created_ns\": " << tx.t_created_ns
       << ", \"t_axi_accepted_ns\": " << tx.t_axi_accepted_ns
       << ", \"t_completion_ns\": " << tx.t_completion_ns
       << ", \"t_commit_ns\": " << tx.ground.commit_time_ns
       << ", \"transport_flits\": " << tx.transport_flits
       << ", \"axi5_enabled\": " << (tx.axi5.enabled ? "true" : "false")
       << ", \"axi5_form\": \"" << to_string(tx.axi5.form) << "\""
       << ", \"axi5_atomic_op\": \"" << to_string(tx.axi5.atomic_op) << "\""
       << ", \"axi5_awatop\": " << static_cast<int>(tx.axi5.awatop)
       << ", \"axi5_wpoison\": " << (tx.axi5.wpoison ? "true" : "false")
       << ", \"axi5_poison_rejected\": " << (tx.axi5.poison_rejected ? "true" : "false")
       << ", \"axi5_poison_accepted_marked\": " << (tx.axi5.poison_accepted_marked ? "true" : "false")
       << ", \"axi5_awtrace\": " << (tx.axi5.awtrace ? "true" : "false")
       << ", \"axi5_btrace\": " << (tx.axi5.btrace ? "true" : "false")
       << ", \"axi5_trace_used_in_classify\": " << (tx.axi5.trace_used_in_classify ? "true" : "false")
       << ", \"axi5_atomic_effects\": " << tx.axi5.atomic_effects
       << ", \"axi5_value_before\": " << tx.axi5.value_before
       << ", \"axi5_value_after\": " << tx.axi5.value_after
       << ", \"axi5_operand\": " << tx.axi5.operand
       << ", \"axi5_transfer_attempt\": " << tx.axi5.transfer_attempt
       << ", \"axi5_logical_op_id\": " << tx.axi5.logical_op_id
       << ", \"axi5_write_response_created\": " << (tx.axi5.write_response_created ? "true" : "false")
       << ", \"axi5_read_response_created\": " << (tx.axi5.read_response_created ? "true" : "false")
       << ", \"axi5_unsupported_form\": " << (tx.axi5.unsupported_form ? "true" : "false")
       << ", \"axi5_poison_policy\": \"" << to_string(tx.axi5.poison_policy) << "\""
       << ", \"v05_logical\": " << tx.axi_bridge.logical
       << ", \"v05_attempt\": " << tx.axi_bridge.attempt_index
       << ", \"v05_attempt_generation\": " << tx.axi_bridge.attempt_generation
       << ", \"v05_wlast_offered\": " << (tx.axi_bridge.wlast_offered ? "true" : "false")
       << ", \"v05_wlast_accepted\": " << (tx.axi_bridge.wlast_accepted ? "true" : "false")
       << ", \"v05_transport_entered\": " << (tx.axi_bridge.transport_entered ? "true" : "false")
       << ", \"v05_origin\": \"" << json_escape(tx.axi_bridge.origin) << "\""
       << ", \"v05_block_reason\": \"" << json_escape(tx.axi_bridge.block_reason) << "\""
       << ", \"v05_terminal\": \"" << json_escape(tx.axi_bridge.terminal) << "\""
       << ", \"v05_knowledge\": " << tx.axi_bridge.knowledge
       << ", \"v05_knowledge_basis\": \"" << json_escape(tx.axi_bridge.knowledge_basis) << "\""
       << ", \"v05_assumption_violated\": " << (tx.axi_bridge.assumption_violated ? "true" : "false")
       << ", \"v05_internal_deadlock\": " << (tx.axi_bridge.internal_deadlock ? "true" : "false")
       << ", \"t_aw_valid_ns\": " << tx.t_aw_valid_ns
       << ", \"t_aw_hs_ns\": " << tx.t_aw_hs_ns
       << ", \"t_w_valid_ns\": " << tx.t_w_valid_ns
       << ", \"t_w_last_hs_ns\": " << tx.t_w_last_hs_ns
       << ", \"t_resp_valid_ns\": " << tx.t_resp_valid_ns
       << ", \"v05_axi_log\": [";
    for (std::size_t j = 0; j < tx.axi_bridge.axi_log.size(); ++j) {
      if (j) js << ", ";
      js << "\"" << json_escape(tx.axi_bridge.axi_log[j]) << "\"";
    }
    js << "], \"v05_rresp\": [";
    for (std::size_t j = 0; j < tx.axi_bridge.rresp.size(); ++j) {
      if (j) js << ", ";
      js << tx.axi_bridge.rresp[j];
    }
    js << "], \"v05_read_beats\": [";
    for (std::size_t j = 0; j < tx.axi_bridge.read_beats.size(); ++j) {
      const auto& beat = tx.axi_bridge.read_beats[j];
      if (j) js << ", ";
      js << "{\"offered\": " << (beat.offered ? "true" : "false") << ", \"offered_code\": ";
      if (!beat.offer_valid || beat.offered_code < 0) js << "null";
      else js << beat.offered_code;
      js << ", \"offer_ns\": ";
      write_time(js, beat.offer_ns);
      js << ", \"accepted\": " << (beat.accepted ? "true" : "false") << ", \"accepted_code\": ";
      if (!beat.accept_valid || beat.accepted_code < 0) js << "null";
      else js << beat.accepted_code;
      js << ", \"accept_ns\": ";
      write_time(js, beat.accept_ns);
      js << "}";
    }
    const WaitBreakdown waits = i < result.tx_waits.size() ? result.tx_waits[i] : WaitBreakdown{};
    js << "], \"wait_arbitration_ns\": " << waits.arbitration_ns
       << ", \"wait_guest_a_normal_ns\": " << waits.interfering_traffic_ns
       << ", \"wait_guest_a_replay_ns\": " << waits.interfering_replay_ns
       << ", \"wait_own_replay_ns\": " << waits.own_replay_ns
       << ", \"wait_credit_ns\": " << waits.credit_ns
       << ", \"observer_trace_a\": [";
    for (std::size_t j = 0; j < tx.observer_trace_a.size(); ++j) {
      if (j) js << ", ";
      js << "\"" << json_escape(tx.observer_trace_a[j]) << "\"";
    }
    js << "], \"observer_trace_b\": [";
    for (std::size_t j = 0; j < tx.observer_trace_b.size(); ++j) {
      if (j) js << ", ";
      js << "\"" << json_escape(tx.observer_trace_b[j]) << "\"";
    }
    js << "], \"observer_trace_c\": [";
    for (std::size_t j = 0; j < tx.observer_trace_c.size(); ++j) {
      if (j) js << ", ";
      js << "\"" << json_escape(tx.observer_trace_c[j]) << "\"";
    }
    js << "], \"observer_trace_d\": [";
    for (std::size_t j = 0; j < tx.observer_trace_d.size(); ++j) {
      if (j) js << ", ";
      js << "\"" << json_escape(tx.observer_trace_d[j]) << "\"";
    }
    js << "]}";
    if (i + 1 != result.transactions.size()) js << ",";
    js << "\n";
  }
  js << "  ],\n";
  std::vector<double> windows;
  for (const auto& tx : result.transactions) {
    if (tx.ambiguity_window_ns >= 0) windows.push_back(tx.ambiguity_window_ns);
  }
  double sum = 0;
  for (double v : windows) sum += v;
  js << "  \"ambiguity_min_ns\": " << pct(windows, 0) << ",\n";
  js << "  \"ambiguity_max_ns\": " << pct(windows, 1) << ",\n";
  js << "  \"ambiguity_mean_ns\": " << (windows.empty() ? -1 : sum / static_cast<double>(windows.size())) << ",\n";
  js << "  \"ambiguity_p50_ns\": " << pct(windows, 0.50) << ",\n";
  js << "  \"ambiguity_p99_ns\": " << pct(windows, 0.99) << ",\n";
  js << "  \"v05_profile\": \"" << json_escape(result.axi_bridge.profile) << "\",\n";
  js << "  \"v05_cell\": \"" << json_escape(result.axi_bridge.cell) << "\",\n";
  js << "  \"v05_level\": \"" << json_escape(result.axi_bridge.level) << "\",\n";
  js << "  \"v05_master_reissues\": " << result.axi_bridge.master_reissues << ",\n";
  js << "  \"v05_software_reissues\": " << result.axi_bridge.software_reissues << ",\n";
  js << "  \"v05_policy_transport_replays\": " << result.axi_bridge.policy_transport_replays << ",\n";
  js << "  \"v05_link_transparent_retries\": " << result.axi_bridge.link_transparent_retries << ",\n";
  js << "  \"v05_quiesced\": " << (result.axi_bridge.quiesced ? "true" : "false") << ",\n";
  js << "  \"v05_consec\": " << result.axi_bridge.consec << ",\n";
  js << "  \"v05_issues_refused\": " << result.axi_bridge.issues_refused << ",\n";
  js << "  \"v05_retries_aborted_link\": " << result.axi_bridge.retries_aborted_link << ",\n";
  js << "  \"v05_retries_aborted_quiesce\": " << result.axi_bridge.retries_aborted_quiesce << ",\n";
  js << "  \"v05_open_at_quiesce\": " << result.axi_bridge.open_at_quiesce << ",\n";
  js << "  \"v05_read_applies\": " << result.axi_bridge.read_applies << ",\n";
  js << "  \"v05_write_apps\": " << result.axi_bridge.write_apps << ",\n";
  js << "  \"v05_mem_value\": " << result.axi_bridge.mem_value << ",\n";
  js << "  \"v05_addr_window\": " << (result.axi_bridge.addr_window ? "true" : "false") << ",\n";
  js << "  \"v05_exclusive_implemented\": " << (result.axi_bridge.exclusive_implemented ? "true" : "false") << ",\n";
  js << "  \"v05_wdt_mst\": " << (result.axi_bridge.wdt_mst ? "true" : "false") << ",\n";
  js << "  \"v05_generationless_key\": " << (result.axi_bridge.generationless_key ? "true" : "false") << ",\n";
  js << "  \"v05_transport_traversed\": " << (result.axi_bridge.transport_traversed ? "true" : "false") << ",\n";
  js << "  \"v05_tie_applied\": \"" << json_escape(result.axi_bridge.tie_applied) << "\",\n";
  js << "  \"v05_timing_profile\": \"" << json_escape(result.axi_bridge.timing_profile) << "\",\n";
  js << "  \"v05_configured_linkerror_residency_ns\": " << result.axi_bridge.configured_linkerror_residency_ns << ",\n";
  js << "  \"v05_selected_linkerror_minimum_ns\": " << 16000000 << ",\n";
  js << "  \"v05_linkerror_enter_ns\": " << result.axi_bridge.linkerror_enter_ns << ",\n";
  js << "  \"v05_linkerror_exit_ns\": " << result.axi_bridge.linkerror_exit_ns << ",\n";
  js << "  \"v05_retrain_enter_ns\": " << result.axi_bridge.retrain_enter_ns << ",\n";
  js << "  \"v05_retrain_exit_ns\": " << result.axi_bridge.retrain_exit_ns << ",\n";
  js << "  \"v05_linkreset_enter_ns\": " << result.axi_bridge.linkreset_enter_ns << ",\n";
  js << "  \"v05_linkreset_exit_ns\": " << result.axi_bridge.linkreset_exit_ns << ",\n";
  js << "  \"v05_transport_permitted_ns\": " << result.axi_bridge.transport_permitted_ns << ",\n";
  js << "  \"v05_recovery_notes\": [";
  for (std::size_t i = 0; i < result.axi_bridge.recovery_notes.size(); ++i) {
    if (i) js << ", ";
    js << "\"" << json_escape(result.axi_bridge.recovery_notes[i]) << "\"";
  }
  js << "],\n";
  js << "  \"failures\": [";
  for (std::size_t i = 0; i < verdict.failures.size(); ++i) {
    if (i) js << ", ";
    js << "\"" << json_escape(verdict.failures[i]) << "\"";
  }
  js << "],\n  \"violations\": [";
  for (std::size_t i = 0; i < verdict.violations.size(); ++i) {
    if (i) js << ", ";
    js << "\"" << json_escape(verdict.violations[i]) << "\"";
  }
  js << "]\n}\n";
}

void BridgePolicy::accept(Transaction& tx, std::uint32_t slot, std::uint64_t epoch) {
  axi_bridge_accept(world_, tx, slot, epoch);
}
void BridgePolicy::complete(Transaction& tx) {
  axi_bridge_complete(world_, tx);
}
void BridgePolicy::policy_tick() {
  axi_bridge_policy_tick(world_);
}
void BridgePolicy::service_abort(Transaction& tx, bool timed) {
  axi_bridge_service_abort(world_, tx, timed);
}
void BridgePolicy::arm_target_response(Transaction& tx, Flit& response) {
  axi_bridge_arm_target_response(world_, tx, response);
}

static UcieAdapter::State adapter_state(World& world, int side) {
  return {world.run.tx_qos,    world.cfg,
          world.credit[side],  world.credits_consumed[side],
          world.format_stats,  world.reserved_countdown,
          world.resources,     world.retry[side],
          world.rx_peak[side], world.timer_ev[side],
          world.tx_peak[side], world.waits};
}

ModelComponents::ModelComponents(World& world)
    : transactions(world.txns),
      device(world.target),
      policy(world),
      hypervisor("hypervisor",
                 {world.run.guest_outstanding, world.run.issues, world.run.open_workload, world.all_issued,
                  world.cfg, world.origin_ns, world.progress, world.quiescent, world.up_ev}),
      interconnect("interconnect", {world.run.arbitration, world.run.guest_priority, world.run.guest_weight,
                                    world.cfg, world.waits}),
      axi("axi", {world.run.policy, world.cfg, world.late_responses_discarded, world.progress}),
      aou("aou_a", {world.cfg}),
      adapter_a("adapter_a", adapter_state(world, 0), 0),
      adapter_b("adapter_b", adapter_state(world, 1), 1),
      link("link", {[&world] { return world.propagation(); },
                    [&world](std::uint64_t id) {
                      world.log(TraceLevel::Transactions, "drop", "Link", world.find(id), "flit dropped");
                    }}),
      target("target", {world.cfg, world.run.axi_bridge_stimulus.sync_abort_at_commit}),
      lsm("lsm", {world.cfg, world.deadlock, world.in_l1, world.l1_events, world.link, world.progress, world.retry,
                  world.sideband_stats, world.up_ev, world.watchdog_ev}),
      sideband("sideband", {world.run.sideband_saturation, world.cfg, world.sideband_stats, world.progress}),
      safety("safety", {world.run.on_deadline, world.run.on_link_error, world.run.on_shutdown,
                        world.run.on_thermal, world.safety_stats}),
      faults("faults", {world.run.faults, world.origin_ns, world.up_ev}),
      txn_watchdog("txn_watchdog", {world.cfg, world.progress, world.watchdog_stats}) {
  for (int i = 0; i < 3; ++i) hypervisor.guest_q[i].bind(world.guest_q[i]);
  hypervisor.transactions.bind(transactions);
  hypervisor.reissue.bind(world.reissue);
  hypervisor.link_control.bind(world.link);
  hypervisor.timing.bind(world);
  hypervisor.diagnostics.bind(world);
  hypervisor.admission.bind(world);
  hypervisor.remote_access.bind(world);

  for (int i = 0; i < 3; ++i) interconnect.guest_q[i].bind(world.guest_q[i]);
  interconnect.axi_q.bind(world.axi_q);
  interconnect.transactions.bind(transactions);
  interconnect.timing.bind(world);

  axi.axi_q.bind(world.axi_q);
  axi.aou_q.bind(world.aou_q);
  axi.completion_q.bind(world.completion_q);
  axi.transactions.bind(transactions);
  axi.link_control.bind(world.link);
  axi.timing.bind(world);
  axi.diagnostics.bind(world);
  axi.observation.bind(world);
  axi.completion.bind(world);
  axi.remote_access.bind(world);
  axi.bridge.bind(policy);

  aou.aou_q.bind(world.aou_q);
  aou.send_q.bind(world.send_q[0]);
  aou.transactions.bind(transactions);
  aou.link_control.bind(world.link);
  aou.timing.bind(world);
  aou.diagnostics.bind(world);
  aou.observation.bind(world);
  aou.aou08.bind(world.aou08);

  auto bind_adapter = [&](UcieAdapter& adapter, int side) {
    adapter.send_q.bind(world.send_q[side]);
    adapter.replay_q.bind(world.replay_q[side]);
    adapter.ctrl_q.bind(world.ctrl_q[side]);
    adapter.wire.bind(world.wire[side]);
    adapter.arrive.bind(world.arrive[side]);
    adapter.completion_q.bind(world.completion_q);
    adapter.target_q.bind(world.target_q);
    for (int i = 0; i < 3; ++i) adapter.guest_q[i].bind(world.guest_q[i]);
    adapter.transactions.bind(transactions);
    adapter.reassembly.bind(world);
    adapter.link_control.bind(world.link);
    adapter.timing.bind(world);
    adapter.diagnostics.bind(world);
    adapter.observation.bind(world);
    adapter.remote_access.bind(world);
    adapter.requests.bind(world);
    adapter.faults.bind(world);
    adapter.lookup.bind(world);
    adapter.transport.bind(world);
    adapter.scheduling.bind(world);
    adapter.delivery.bind(world);
    adapter.aou08.bind(world.aou08);
  };
  bind_adapter(adapter_a, 0);
  bind_adapter(adapter_b, 1);

  link.link_control.bind(world.link);
  for (int i = 0; i < 2; ++i) link.wire[i].bind(world.wire[i]);
  for (int i = 0; i < 2; ++i) link.arrive[i].bind(world.arrive[i]);

  target.target_q.bind(world.target_q);
  target.send_q.bind(world.send_q[1]);
  target.transactions.bind(transactions);
  target.link_control.bind(world.link);
  target.device.bind(device);
  target.timing.bind(world);
  target.diagnostics.bind(world);
  target.observation.bind(world);
  target.remote_access.bind(world);
  target.aou08.bind(world.aou08);
  target.bridge.bind(policy);

  for (int i = 0; i < 2; ++i) lsm.wire[i].bind(world.wire[i]);
  for (int i = 0; i < 2; ++i) lsm.arrive[i].bind(world.arrive[i]);
  for (int i = 0; i < 2; ++i) lsm.replay_q[i].bind(world.replay_q[i]);
  lsm.sb_out.bind(world.sb_out);
  lsm.transactions.bind(transactions);
  lsm.reissue.bind(world.reissue);
  lsm.reassembly.bind(world);
  lsm.device.bind(device);
  lsm.timing.bind(world);
  lsm.diagnostics.bind(world);
  lsm.recovery.bind(world);
  lsm.faults.bind(world);
  lsm.lookup.bind(world);
  lsm.aou08.bind(world.aou08);

  sideband.sb_out.bind(world.sb_out);
  sideband.sb_in.bind(world.sb_in);
  sideband.send_q.bind(world.send_q[0]);
  sideband.replay_q.bind(world.replay_q[0]);
  sideband.transactions.bind(transactions);
  sideband.link_control.bind(world.link);
  sideband.timing.bind(world);
  sideband.diagnostics.bind(world);

  safety.sb_in.bind(world.sb_in);
  safety.link_control.bind(world.link);
  safety.timing.bind(world);
  safety.diagnostics.bind(world);

  faults.timing.bind(world);
  faults.fault_schedule.bind(world);

  txn_watchdog.transactions.bind(transactions);
  txn_watchdog.link_control.bind(world.link);
  txn_watchdog.timing.bind(world);
  txn_watchdog.diagnostics.bind(world);
  txn_watchdog.requests.bind(world);
  txn_watchdog.timeout.bind(world);
}

// @need-ids: NUVUS_MODEL_RUN_001
void collect_run_result(const World& world, RunResult& result) {
  result.aou08_activations = world.aou08.activations;
  result.aou08_frames_tx = world.aou08.frames_tx;
  result.experiment = world.run.name;
  result.transactions = world.txns;
  result.counter = world.target.counter;
  result.atomic_value = world.target.atomic_value;
  result.atomic_ops_applied = world.target.atomic_ops_applied;
  result.axi5_commit_watermark = world.target.axi5_commit_watermark;
  result.fifo_depth = static_cast<int>(world.target.fifo.size());
  result.dma_starts = world.target.dma_starts;
  result.converged = world.link.converged && world.link.state == LinkState::Active;
  result.deadlock = world.deadlock;
  result.crc_failures = world.link.crc_failures;
  result.retrain_events = world.link.retrain_events;
  result.linkreset_events = world.link.linkreset_events;
  result.linkerror_events = world.link.linkerror_events;
  result.transparent_retries = world.link.transparent_retries;
  result.max_retry_occupancy = std::max(world.retry[0].max_occupancy(), world.retry[1].max_occupancy());
  result.tx_waits = world.waits.per_transaction();
  result.watched_guest_waits = world.waits.watched_total(world.txns);
  result.resources = world.resources;
  result.resources.retry_buffer_peak =
      std::max(result.resources.retry_buffer_peak, result.max_retry_occupancy);
  result.fault_time_ns = world.link.fault_time_ns;
  result.detection_time_ns = world.link.detection_time_ns;
  result.link_error_time_ns = world.link.link_error_time_ns;
  result.recovery_time_ns = world.link.recovery_time_ns;
  result.safe_notify_time_ns = world.safety_stats.safe_notify_ns;
  result.safe_entry_time_ns = world.safety_stats.safe_entry_ns;
  result.priority_sideband_ns = world.sideband_stats.priority_sideband_ns;
  result.normal_sideband_ns = world.sideband_stats.normal_sideband_ns;
  result.rate_scale = world.link.rate_scale;
  result.credit_problems = world.credit_problems;
  result.internal_errors = world.internal_errors;
  result.sideband = world.sideband_stats.sideband_log;
  result.tx_peak = std::max(world.tx_peak[0], world.tx_peak[1]);
  result.rx_peak = std::max(world.rx_peak[0], world.rx_peak[1]);
  result.sideband_peak = world.sideband_stats.sideband_peak;
  result.sideband_max_latency_ns = world.sideband_stats.sideband_max_latency_ns;
  result.credits_consumed = world.credits_consumed[0] + world.credits_consumed[1];
  if (world.cfg.aou08_basic) result.credits_consumed = world.aou08.granules_consumed;
  result.credits_returned = world.credits_returned[0] + world.credits_returned[1];
  if (world.cfg.aou08_basic) result.credits_returned = world.aou08.granules_released;
  result.l1_events = world.l1_events;
  result.error_log_entries = static_cast<int>(world.error_log.size());
  axi_bridge_fill_result(world, result);
  result.txn_watchdog_fires = world.watchdog_stats.txn_watchdog_fires;
  result.late_responses_discarded = world.late_responses_discarded;
  result.txn_watchdog_escalated = world.watchdog_stats.txn_watchdog_escalated;
}

ChipletSystem::ChipletSystem(sc_core::sc_module_name name, Config config, RunSpec run, std::string output)
    : sc_module(name),
      world_(config, std::move(run)),
      parts_(world_),
      output_(std::move(output)) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(campaign);
  SC_THREAD(watchdog);
}

void ChipletSystem::watchdog() {
  // @need-ids: SYSTEMC_EVT_002
  sc_core::wait(world_.cfg.sim_timeout_ns, sc_core::SC_NS);
  if (!world_.finished) {
    world_.deadlock = true;
    world_.log(TraceLevel::Errors, "watchdog", "Sim", nullptr, "simulation timeout");
    world_.watchdog_ev.notify(sc_core::SC_ZERO_TIME);
  }
}

// @need-ids: NUVUS_MODEL_EMB_001
void ChipletSystem::campaign() {
  // @need-ids: SYSTEMC_EVT_002
  sc_core::wait(world_.quiescent | world_.watchdog_ev);
  // Early half delivery can complete a transaction while the full flit, its
  // ACK, and its credit return are still in flight. Settle that pipeline
  // before the credit snapshot. Only classified format runs are drained, and
  // only for a short bound, so a stuck credit still fails the conservation
  // check instead of being waited out.
  bool all_classified = !world_.txns.empty();
  for (const auto& tx : world_.txns) {
    if (!tx.visible.classified) all_classified = false;
  }
  if (world_.cfg.aou08_basic && all_classified && !world_.deadlock) {
    const double deadline = world_.now_ns() + world_.cfg.aou08_activation_timeout_ns;
    while (!world_.aou08.settled() && world_.now_ns() < deadline)
      sc_core::wait(sc_core::sc_time(1, sc_core::SC_NS), world_.watchdog_ev);
    if (!world_.aou08.settled()) world_.internal_errors.push_back("AoU queues/credits did not settle");
  }
  if (world_.cfg.executable_flit_format && all_classified && !world_.deadlock) {
    const double deadline = world_.now_ns() + 2000.0;
    while (world_.now_ns() + 1e-9 < deadline && !world_.deadlock) {
      const bool held = world_.credit[0].held() == 0 && world_.credit[1].held() == 0;
      const bool pending =
          world_.pending_credit_return[0] == 0 && world_.pending_credit_return[1] == 0;
      if (held && pending) break;
      sc_core::wait(sc_core::sc_time(1, sc_core::SC_NS), world_.watchdog_ev);
    }
  }
  if (world_.cfg.aou08_basic && world_.cfg.aou08_shutdown && all_classified && !world_.deadlock)
    if (!world_.aou08.shutdown()) world_.internal_errors.push_back("AoU orderly shutdown failed");
  for (auto& tx : world_.txns) {
    if (!tx.visible.classified) world_.abandon(tx, world_.link.linkerror_events > 0, false);
  }
  // Drain any credits held below the update threshold so conservation audits
  // are not false-failed by an incomplete final batch. Pending frees live on
  // the RX side and credit the peer TX pool.
  for (int side = 0; side < 2; ++side) {
    if (const int n = world_.take_credit_update_force(side)) {
      for (int i = 0; i < n; ++i) world_.credit[1 - side].on_return();
    }
  }
  world_.audit_credits();
  if (world_.retry[0].max_occupancy() > world_.retry[0].capacity() ||
      world_.retry[1].max_occupancy() > world_.retry[1].capacity()) {
    world_.internal_errors.push_back("retry occupancy exceeded capacity");
  }

  world_.resources.retry_buffer_peak =
      std::max(world_.resources.retry_buffer_peak,
               std::max(world_.retry[0].max_occupancy(), world_.retry[1].max_occupancy()));
  collect_run_result(world_, result_);
  result_.finished = true;
  world_.finished = true;
  // The kernel belongs to the embedding application; signal completion only.
  // src/main.cpp stops the standalone run on this event.
  finished_ev_.notify();
}

void ChipletSystem::report(const RunResult& result, const Verdict& verdict) const {
  write_run_outputs(world_, result, verdict, output_);

  std::cout << "experiment: " << result.experiment << "\n";
  std::cout << "counter: " << result.counter << "\n";
  std::cout << "link_error_events: " << result.linkerror_events << "\n";
  std::cout << "retrain_events: " << result.retrain_events << "\n";
  std::cout << "crc_failures: " << result.crc_failures << "\n";
  for (const auto& tx : result.transactions) {
    std::cout << "T" << tx.logical_id << " guest " << tx.guest_id << " commit " << tx.ground.architectural_commit_count
              << " A " << to_string(tx.visible.fate_a) << " D " << to_string(tx.visible.fate_d) << " resp ";
    if (tx.visible.resp_accepted) {
      std::cout << to_string(tx.visible.axi_resp) << "/" << to_string(tx.visible.axi_resp_source);
    } else {
      std::cout << "NONE/NONE";
    }
    if (tx.visible.resp_offered && tx.visible.resp_offer_valid) {
      std::cout << " offered " << to_string(tx.visible.offered_resp);
    }
    std::cout << " proto " << to_string(tx.proto.state) << "\n";
  }
  if (!verdict.violations.empty()) {
    std::cout << "violations:";
    for (const auto& line : verdict.violations) std::cout << " [" << line << "]";
    std::cout << "\n";
  }
  if (verdict.fate_label_collision_abc) {
    std::cout << "FATE_LABEL_COLLISION = true\n";
  }
  if (verdict.pass) std::cout << "PASS\n";
  else {
    std::cout << "FAIL\n";
    for (const auto& why : verdict.failures) std::cout << "  " << why << "\n";
  }
}

}  // namespace ucie
