#pragma once

// Building blocks the experiment families share: workload issues, fault specs,
// config presets and result checks.

#include "experiments/scenario.hpp"

#include <cstdint>
#include <string>

namespace ucie {
struct Config;
}

namespace ucie::experiments {

double clean_write_ns(const Config& c);
Issue mmio(int guest, double delay, double deadline, int priority, Criticality crit);
Issue mem(int guest, double delay, int data, std::uint64_t address);
Issue axis_pkt(AxisSinkKind sink, int beats, int last_valid_bytes = 16);
FaultSpec corrupt_stream_after_beat(int /*beat_hint*/);
void axis_base(Config& config, Scenario& scenario);
void apply_format_resources(Config& config);
void arm_format_fault(Config& config, Scenario& scenario);
Issue format_stream_issue(const Config& config);
void axi5_base(Config& config, Scenario& scenario);
Issue atomic_store_add(int operand, double delay = 0);
FaultSpec corrupt_response(bool fail_retrain);
FaultSpec corrupt_request();
void add_violation_strings(const RunResult& run, Verdict& verdict);
bool has_flag(const Verdict& verdict, const char* flag);
const Transaction* first_guest(const RunResult& run, std::uint32_t guest);
void require(Verdict& verdict, bool cond, const std::string& why);
void load_shared_ffi_workload(Scenario& scenario, Config& config, bool with_deadline);
void arm_guest_storm(Scenario& scenario, int guest);
void require_guest_b_clean(const RunResult& run, Verdict& verdict, const Transaction* b);

}  // namespace ucie::experiments
