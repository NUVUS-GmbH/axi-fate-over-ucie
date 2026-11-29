#pragma once
#include <systemc>
#include <deque>
#include <istream>
#include <ostream>

namespace oca {
// Component-level OCA profile; no UCIe transport, target or memory model.
// Inputs are edge-sampled; cycles use an explicitly experimental 10 ns clock.
struct Inputs {
  int reset_n, early, always, cache, locked, id, aw, wvalid;
  int remote, remote_id, remote_resp, ready, watchdog, threshold;
  int wlast=1, awlen=0;
};
class ReferenceProfile : public sc_core::sc_module {
 public:
  ReferenceProfile(sc_core::sc_module_name name, std::istream& in, std::ostream& out);
 private:
  struct Write { int id; bool eligible, data=false, answered=false; };
  std::deque<Write> writes_;
  std::istream& in_; std::ostream& out_;
  bool early_=false, fired_=false;
  bool aw_seen_=false, w_seen_=false, remote_seen_=false;
  unsigned idle_=0, cycle_=0;
  void run();
  void tick(const Inputs& i);
  void event(const char* name, int id=0, int value=0);
};
}
