#pragma once

// Adapter around the bridge manager policy (reviewed against project draft
// V0.5). SystemC and the differential
// tests call these methods. Decision, retry, quiesce, ordering, and the
// watchdog rules stay in Master / Bridge. This file does not apply a
// second target memory and does not schedule a second reissue.

#include "axi_bridge/manager_policy.hpp"

#include <set>
#include <string>
#include <utility>
#include <vector>

namespace ucie {
namespace axi_bridge {

inline constexpr const char* kIntegratedProfile = "v05_systemc_integrated";
inline constexpr const char* kLevelIntegrated = "integrated";
inline constexpr const char* kLevelTimedMaster = "timed_master_no_transport";
inline constexpr const char* kLevelAdapter = "policy_event_adapter";
inline constexpr const char* kLevelDiscrete = "discrete_only";

struct PortConfig {
  int rd_retry_max = kDraftRdRetryMax;
  int wr_retry_max = kDraftWrRetryMax;
  int consec_max = kDraftConsecMax;
  long long retry_delay_ns = -1;
  bool region_enable = false;
  std::uint64_t region_lo = 0;
  std::uint64_t region_hi = 0;
};

struct Hs {
  bool ok = false;
  bool refused = false;
  bool held = false;
  bool address_accepted = false;
  bool final_data = false;
  bool response_valid = false;
  bool protocol_complete = false;
  bool premature = false;
  const char* terminal = "";
};

struct PolicySignature {
  int master_reissues = 0;
  int software_reissues = 0;
  int ucie_transport_replays = 0;
  bool quiesced = false;
  int consec = 0;
  int slverr_cnt = 0;
  int decerr_cnt = 0;
  int issues_refused = 0;
  int retries_aborted_link = 0;
  int retries_aborted_quiesce = 0;
  std::vector<int> final_resp;
  std::vector<std::string> actions;
};

class Port {
 public:
  Master master;
  bool transport_traversed = false;
  int local_responses_published = 0;
  std::set<int> spawned_attempts;

  void configure(const PortConfig& cfg);
  const char* level() const;

  int admit(const Request& req);
  void arm_watchdog(int logical, long long timeout_ns);
  Hs address_handshake(int attempt, long long now);
  Hs write_beat(int attempt, bool wlast, bool discard, long long now);
  // ready=false records WVALID without a handshake. Profile-local pin model.
  Hs write_beat(int attempt, bool wlast, bool ready, bool discard, long long now);
  bool ready_for_transport(int attempt) const;
  void mark_transport();
  // policy_resp is the AXI response class. DECERR is offered to the bridge
  // as SLVERR because that bridge has no DECERR terminal. The attempt keeps
  // DECERR so retry stays blocked. observed_effects is recorded, not read
  // by decide().
  Hs note_target(int attempt, int policy_resp, int observed_effects, long long commit_ns, long long now);
  Hs handshake(int attempt, bool ready, long long now);
  bool begin_source_abort(int attempt, long long now);
  void tick(long long now);
  // Master-reissue and software-directed attempts that do not yet have a
  // timed transaction. Initial attempts are owned by the caller.
  std::vector<int> take_unspawned();
  Txn* bridge_of(int attempt);
  const Txn* bridge_of(int attempt) const;
  int logical_of(int attempt) const;
};

PolicySignature signature_of(const Master& master);
bool credits_lost(int issued, int returned, int held);
bool credits_duplicated(int issued, int returned, int held);
bool ground_truth_leaked(const std::string& decision_note);

}  // namespace axi_bridge
}  // namespace ucie
