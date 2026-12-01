#include "axi_bridge/port.hpp"
#include "ucie/slice_identity.hpp"

#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

int fails = 0;

void expect(bool cond, const std::string& text) {
  if (!cond) {
    std::cerr << "FAIL " << text << "\n";
    ++fails;
  }
}

ucie::axi_bridge::Request read_req(int id, std::uint64_t address, bool side = false) {
  ucie::axi_bridge::Request req;
  req.axi_id = id;
  req.address = address;
  req.beats = 1;
  req.side_effecting = side;
  return req;
}

ucie::axi_bridge::Request write_req(int id, std::uint64_t address) {
  ucie::axi_bridge::Request req = read_req(id, address);
  req.is_write = true;
  return req;
}

void arm(ucie::axi_bridge::Master& master) {
  master.retry_delay_ns = 250;
  master.rd_retry_max = 2;
  master.wr_retry_max = 0;
  master.consec_max = 3;
  master.regions.push_back({0x1000ull, 0x1fffull});
}

ucie::axi_bridge::Port port_of(const ucie::axi_bridge::Master& master) {
  ucie::axi_bridge::PortConfig cfg;
  cfg.retry_delay_ns = master.retry_delay_ns;
  cfg.rd_retry_max = master.rd_retry_max;
  cfg.wr_retry_max = master.wr_retry_max;
  cfg.consec_max = master.consec_max;
  cfg.region_enable = !master.regions.empty();
  if (!master.regions.empty()) {
    cfg.region_lo = master.regions.front().first;
    cfg.region_hi = master.regions.front().second;
  }
  ucie::axi_bridge::Port port;
  port.configure(cfg);
  return port;
}

void same_decisions(const std::string& name, const ucie::axi_bridge::Master& discrete, const ucie::axi_bridge::Port& port) {
  const auto a = ucie::axi_bridge::signature_of(discrete);
  const auto b = ucie::axi_bridge::signature_of(port.master);
  expect(a.master_reissues == b.master_reissues, name + " reissues");
  expect(a.software_reissues == b.software_reissues, name + " software");
  expect(a.ucie_transport_replays == b.ucie_transport_replays, name + " transport replays");
  expect(a.quiesced == b.quiesced, name + " quiesce");
  expect(a.consec == b.consec, name + " consec");
  expect(a.decerr_cnt == b.decerr_cnt, name + " decerr");
  expect(a.retries_aborted_link == b.retries_aborted_link, name + " link abort");
  expect(a.retries_aborted_quiesce == b.retries_aborted_quiesce, name + " quiesce abort");
  expect(a.issues_refused == b.issues_refused, name + " refused");
  expect(a.final_resp == b.final_resp, name + " final response");
}

void write_lost() {
  using namespace ucie::axi_bridge;
  Master discrete;
  arm(discrete);
  const int logical = discrete.issue(write_req(1, 0x1000));
  expect(discrete.present_write(logical, true, WriteEnd::LocalSlverr, kOkay) && discrete.accept(logical),
         "discrete write present");
  Port port = port_of(discrete);
  const int id = port.admit(write_req(1, 0x1000));
  const int attempt = port.master.open_index(id);
  expect(port.address_handshake(attempt, 0).address_accepted, "port address");
  expect(port.write_beat(attempt, true, true, 1).final_data, "port final data");
  expect(port.begin_source_abort(attempt, 2), "port abort");
  expect(port.handshake(attempt, true, 2).protocol_complete, "port handshake");
  same_decisions("write_lost", discrete, port);
  expect(port.master.master_reissues == 0, "write retry count");
  expect(port.level() == kLevelAdapter, "adapter level before transport");
}

void read_retry() {
  using namespace ucie::axi_bridge;
  Master discrete;
  arm(discrete);
  const int logical = discrete.issue(read_req(2, 0x1000));
  expect(discrete.present_read(logical, kSlverr, false) && discrete.accept(logical), "discrete read");
  discrete.advance_to(250);
  Port port = port_of(discrete);
  const int id = port.admit(read_req(2, 0x1000));
  const int attempt = port.master.open_index(id);
  expect(port.address_handshake(attempt, 0).address_accepted, "read address");
  expect(port.note_target(attempt, kSlverr, 0, -1, 10).response_valid, "read offer");
  expect(port.handshake(attempt, true, 10).protocol_complete, "read accept");
  port.tick(260);
  same_decisions("read_retry", discrete, port);
  expect(port.master.master_reissues == 1, "read reissue once");
  expect(port.transport_traversed == false, "adapter did not traverse transport");
}

void decerr_and_outside() {
  using namespace ucie::axi_bridge;
  Master discrete;
  arm(discrete);
  const int dec = discrete.issue(read_req(3, 0x1000));
  expect(discrete.present_read(dec, kDecerr, false) && discrete.accept(dec), "discrete decerr");
  Port port = port_of(discrete);
  const int id = port.admit(read_req(3, 0x1000));
  const int attempt = port.master.open_index(id);
  port.address_handshake(attempt, 0);
  port.note_target(attempt, kDecerr, 0, -1, 5);
  port.handshake(attempt, true, 5);
  same_decisions("decerr", discrete, port);
  expect(port.master.master_reissues == 0 && !port.master.addr_window_implemented, "decerr stays unresolved");

  Master out;
  arm(out);
  const int outside = out.issue(read_req(4, 0x3000));
  expect(out.present_read(outside, kSlverr, false) && out.accept(outside), "discrete outside");
  Port port_out = port_of(out);
  const int oid = port_out.admit(read_req(4, 0x3000));
  const int oattempt = port_out.master.open_index(oid);
  port_out.address_handshake(oattempt, 0);
  port_out.note_target(oattempt, kSlverr, 0, -1, 5);
  port_out.handshake(oattempt, true, 5);
  same_decisions("outside", out, port_out);
}

struct NegativeRow {
  const char* name = "";
  bool injected = false;
  bool detected = false;
};

void add_row(std::vector<NegativeRow>& rows, const char* name, bool detected) {
  NegativeRow row;
  row.name = name;
  row.injected = true;
  row.detected = detected;
  rows.push_back(row);
}

// Injects one known violation per row and checks that the bridge policy detectors flag it.
std::vector<NegativeRow> negative_controls() {
  using namespace ucie::axi_bridge;
  using ucie::delivered_slice_key;
  using ucie::delivered_slice_key_without_generation;
  std::vector<NegativeRow> rows;

  Bridge premature;
  premature.now = 10;
  const int w = premature.add_write(1, 4, 100000);
  premature.address(w, true, true);
  premature.write_beat(w, true, true, false, true, {});
  const bool early = !premature.offer_target(w, kSlverr, 0, 10);
  const Txn* early_txn = premature.get(w);
  add_row(rows, "premature_bvalid",
          early && early_txn != nullptr && log_has(*early_txn, Ev::PrematureRefused) && !early_txn->response_valid);

  Bridge dup;
  dup.now = 20;
  const int d = dup.add_write(2, 1, 100000);
  dup.address(d, true, true);
  dup.write_beat(d, true, true, true, true, {});
  const bool first = dup.offer_target(d, kOkay, 1, 20);
  dup.handshake_response(d, true);
  const bool second = !dup.offer_target(d, kSlverr, 1, 30);
  const Txn* dup_txn = dup.get(d);
  add_row(rows, "duplicate_response",
          first && second && dup_txn != nullptr && dup_txn->protocol_complete && dup_txn->resp == kOkay &&
              log_has(*dup_txn, Ev::LateDiscard));

  Bridge order;
  order.now = 5;
  const int older = order.add_write(3, 1, 100000);
  const int younger = order.add_write(3, 1, 100000);
  order.address(older, true, true);
  order.write_beat(older, true, true, true, true, {});
  order.address(younger, true, true);
  order.write_beat(younger, true, true, true, true, {});
  order.offer_target(younger, kOkay, 1, 5);
  const Txn* held = order.get(younger);
  const bool held_ok = held != nullptr && !held->response_valid && log_has(*held, Ev::ResponseHeldForOrder);
  order.offer_target(older, kOkay, 1, 6);
  order.handshake_response(older, true);
  const Txn* released = order.get(younger);
  add_row(rows, "same_id_overtake",
          held_ok && released != nullptr && released->response_valid && order.get(older)->protocol_complete);

  Master retry;
  retry.wr_retry_max = 0;
  Request req;
  req.is_write = true;
  req.axi_id = 4;
  req.beats = 1;
  req.address = 0x10;
  const int id = retry.issue(req);
  retry.present_write(id, false, WriteEnd::LocalSlverr, kSlverr);
  retry.accept(id);
  retry.advance_to(1000);
  Observation injected;
  injected.mechanism = Mechanism::MasterReissue;
  injected.action = Act::Reissue;
  injected.is_write = true;
  injected.triggering_resp = kSlverr;
  std::vector<Observation> poisoned = retry.observations;
  poisoned.push_back(injected);
  const auto violations = detect_violations(poisoned);
  bool saw_write = false;
  bool real_clean = detect_violations(retry.observations).empty();
  for (const char* name : violations) {
    if (std::string(name) == "automatic_write_retry") saw_write = true;
  }
  add_row(rows, "forbidden_automatic_retry", saw_write && real_clean && retry.master_reissues == 0);

  Bridge stale;
  stale.now = 40;
  const int closed = stale.add_write(5, 1, 100000);
  const int reused = stale.add_write(5, 1, 100000);
  stale.address(closed, true, true);
  stale.write_beat(closed, true, true, true, true, {});
  stale.offer_target(closed, kSlverr, 0, 40);
  stale.handshake_response(closed, true);
  stale.address(reused, true, true);
  stale.write_beat(reused, true, true, true, true, {});
  const bool late = !stale.offer_target(closed, kOkay, 1, 50);
  const bool fresh = stale.offer_target(reused, kOkay, 1, 50);
  add_row(rows, "stale_response_attribution",
          late && fresh && stale.get(reused)->resp == kOkay && stale.get(closed)->resp == kSlverr &&
              stale.get(closed)->protocol_complete);

  Master quiet;
  quiet.consec_max = 1;
  quiet.wr_retry_max = 0;
  Request wr;
  wr.is_write = true;
  wr.axi_id = 6;
  wr.beats = 1;
  const int qid = quiet.issue(wr);
  quiet.present_write(qid, false, WriteEnd::LocalSlverr, kSlverr);
  quiet.accept(qid);
  const int refused = quiet.issue(wr);
  Observation accepted_while_quiet;
  accepted_while_quiet.action = Act::Issue;
  accepted_while_quiet.quiesced = true;
  std::vector<Observation> quiet_poisoned = quiet.observations;
  quiet_poisoned.push_back(accepted_while_quiet);
  bool saw_quiesce = false;
  bool quiet_clean = true;
  for (const char* name : detect_violations(quiet_poisoned)) {
    if (std::string(name) == "issue_while_quiesced") saw_quiesce = true;
  }
  for (const char* name : detect_violations(quiet.observations)) {
    if (std::string(name) == "issue_while_quiesced") quiet_clean = false;
  }
  add_row(rows, "issue_during_quiesce",
          refused < 0 && quiet.quiesced && quiet.issues_refused_quiesce == 1 && saw_quiesce && quiet_clean);

  const auto with_gen_a = delivered_slice_key(9, 1, 0, 0, 1);
  const auto with_gen_b = delivered_slice_key(9, 1, 0, 0, 2);
  const auto bare_a = delivered_slice_key_without_generation(9, 1, 0, 0);
  const auto bare_b = delivered_slice_key_without_generation(9, 1, 0, 0);
  Master live;
  live.regions.push_back({0x1000, 0x1fff});
  live.retry_delay_ns = 10;
  live.uses_generationless_key = false;
  Request rd;
  rd.is_write = false;
  rd.address = 0x1000;
  rd.axi_id = 8;
  const int rid = live.issue(rd);
  live.present_read(rid, kSlverr, false);
  live.accept(rid);
  live.advance_to(10);
  const bool suppressed = live.master_reissues == 0 || live.suppressed_valid_attempt;
  add_row(rows, "suppress_legitimate_attempt",
          bare_a == bare_b && with_gen_a != with_gen_b && !live.uses_generationless_key && !suppressed &&
              live.master_reissues == 1);

  const bool leaked = ground_truth_leaked("retry because architectural_commit_count=1 GT:COMMIT");
  const bool clean = !ground_truth_leaked("response_accepted slverr");
  add_row(rows, "ground_truth_leakage", leaked && clean);

  add_row(rows, "lost_credit", credits_lost(4, 2, 1) && !credits_lost(4, 3, 1));
  add_row(rows, "duplicated_credit", credits_duplicated(4, 5, 0) && !credits_duplicated(4, 3, 1));
  return rows;
}

void negatives() {
  const auto rows = negative_controls();
  expect(!rows.empty(), "negative controls produced rows");
  for (const auto& row : rows) {
    expect(row.injected && row.detected, std::string("negative control not detected: ") + row.name);
  }
  expect(ucie::axi_bridge::credits_lost(4, 1, 1), "lost-credit detector");
  expect(!ucie::axi_bridge::credits_lost(4, 3, 1), "conserved credits");
  expect(ucie::axi_bridge::credits_duplicated(4, 5, 0), "duplicated-credit detector");
  expect(ucie::axi_bridge::ground_truth_leaked("saw GT:commit"), "gt leak");
  expect(!ucie::axi_bridge::ground_truth_leaked("retry_queued"), "ordinary reason");
  expect(std::string(ucie::axi_bridge::integrated_config().systemc_integration) == "not_integrated",
         "discrete integration string preserved");
  expect(std::string(ucie::axi_bridge::kSystemCIntegration) == "not_integrated", "legacy integration string");
}

void write_oracle(const char* path) {
  std::ofstream out(path);
  out << "{\n  \"comparison\": \"shared_policy_regression_not_a_spec_oracle\",\n";
  out << "  \"discrete_systemc_integration\": \"not_integrated\",\n";
  out << "  \"adapter_level_without_transport\": \"" << ucie::axi_bridge::kLevelAdapter << "\",\n";
  out << "  \"negative_controls\": [\n";
  const auto rows = negative_controls();
  for (std::size_t i = 0; i < rows.size(); ++i) {
    out << "    {\"name\": \"" << rows[i].name << "\", \"detected\": " << (rows[i].detected ? "true" : "false") << "}";
    if (i + 1 != rows.size()) out << ",";
    out << "\n";
  }
  out << "  ]\n}\n";
}

}  // namespace

// @test-ids: TEST_AXI_BRIDGE_PORT
int main(int argc, char** argv) {
  write_lost();
  read_retry();
  decerr_and_outside();
  negatives();
  if (argc > 1) write_oracle(argv[1]);
  if (fails != 0) {
    std::cerr << fails << " failures\n";
    return 1;
  }
  std::cout << "v05 integrated differential checks passed\n";
  return 0;
}
