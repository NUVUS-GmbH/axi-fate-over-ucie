#include "oca/reference_profile.hpp"
#include <algorithm>
#include <stdexcept>
#include <sstream>
namespace oca {
// @need-ids: SYSTEMC_PRC_001
ReferenceProfile::ReferenceProfile(sc_core::sc_module_name name, std::istream& in, std::ostream& out)
 : sc_module(name), in_(in), out_(out) { SC_THREAD(run); }
// Project-derived evidence contract, not normative AoU behavior.
// @need-ids: AOU08_OCA_002
void ReferenceProfile::event(const char* name,int id,int value) {
 out_ << "EV " << cycle_ << ' ' << name << ' ' << id << ' ' << value << '\n';
}
// Experimental 10 ns clock and component stimulus contract.
// @need-ids: AOU08_OCA_001, AOU08_OCA_002
void ReferenceProfile::run() {
 std::string line;
 while(std::getline(in_,line)) {
  Inputs i{}; std::istringstream row(line);
  if(!(row >> i.reset_n >> i.early >> i.always >> i.cache >> i.locked >> i.id >> i.aw >> i.wvalid
            >> i.remote >> i.remote_id >> i.remote_resp >> i.ready >> i.watchdog >> i.threshold))
    throw std::runtime_error("malformed OCA stimulus");
  row >> std::ws;
  if(!row.eof() && !(row >> i.wlast >> i.awlen)) throw std::runtime_error("malformed burst fields");
  row >> std::ws; if(!row.eof()) throw std::runtime_error("extra stimulus fields");
  wait(10,sc_core::SC_NS); tick(i); ++cycle_;
 }
 // @need-ids: SYSTEMC_SIM_002
 sc_core::sc_stop();
}
// RTL-comparison behavior. AoU profile conformance remains a separate assessment.
// @need-ids: AOU08_OCA_002, AOU08_OCA_003, AOU08_PRO_003
void ReferenceProfile::tick(const Inputs& i) {
 if(!i.reset_n) {
  writes_.clear(); early_=false; fired_=false; idle_=0;
  aw_seen_=w_seen_=remote_seen_=false;
  event("RESET"); event("DONE",1); return;
 }
 if(!i.aw) aw_seen_=false;
 if(!i.wvalid) w_seen_=false;
 if(!i.remote) remote_seen_=false;
 bool av=i.aw && !aw_seen_, wv=i.wvalid && !w_seen_, rv=i.remote && !remote_seen_;
 bool ah=av && (!early_ || writes_.size()<4);
 bool has_data_credit=std::any_of(writes_.begin(),writes_.end(),[](const Write& w){return !w.data;});
 bool wh=wv && (has_data_credit || ah);
 if(av && !ah) event("AW_STALL",i.id);
 if(wv && !wh) event("W_STALL");
 bool active=i.watchdog && !writes_.empty();
 if(writes_.empty() && !ah) early_=i.early;
 bool rh=false;
 // Same-ID local responses cannot pass an older unanswered response.
 auto early=writes_.end();
 if(early_) for(auto it=writes_.begin(); it!=writes_.end(); ++it) {
  if(!it->data || !it->eligible || it->answered) continue;
  bool blocked=false;
  for(auto older=writes_.begin(); older!=it; ++older)
   if(older->id==it->id && !older->answered) blocked=true;
  if(!blocked) { early=it; break; }
 }
 auto remote=std::find_if(writes_.begin(),writes_.end(),[&](const Write& w){return w.id==i.remote_id;});
 if(rv && remote==writes_.end()) throw std::runtime_error("unknown remote response");
 if(early!=writes_.end()) {
  event("OFFER",early->id,0);
  if(i.ready) {event("B",early->id,0); out_ << "OBS " << cycle_ << " completion=OKAY origin=LOCAL_EARLY effect_knowledge=INDETERMINATE\n"; early->answered=true;}
  if(rv) event("REMOTE_STALL",i.remote_id,i.remote_resp);
 } else if(rv) {
  if(early_ && remote->answered) {
   event("REMOTE",i.remote_id,i.remote_resp);
   if(i.remote_resp & 2) event("ERROR",i.remote_id,i.remote_resp);
   rh=true; writes_.erase(remote);
  } else {
   event("OFFER",i.remote_id,i.remote_resp);
   if(!i.ready) event("REMOTE_STALL",i.remote_id,i.remote_resp);
   else {
   event("B",i.remote_id,i.remote_resp);
   out_ << "OBS " << cycle_ << " completion=" << (i.remote_resp & 2 ? "ERROR" : "SUCCESS_RESPONSE") << " origin=REMOTE effect_knowledge=INDETERMINATE\n";
   event("REMOTE",i.remote_id,i.remote_resp);
   rh=true; writes_.erase(remote);
   }
  }
 }
 if(ah) {
  if(writes_.size()>=4) throw std::runtime_error("profile outstanding limit");
  writes_.push_back({i.id, bool(((i.cache&1)||i.always)&&!i.locked)}); event("AW",i.id);
 }
 if(wh) {
  auto w=std::find_if(writes_.begin(),writes_.end(),[](const Write& w){return !w.data;});
  if(w==writes_.end()) throw std::runtime_error("W without AW");
  w->data=i.wlast; event("W",0,i.wlast);
 }
 bool clear=!active || ah || rh || fired_;
 if(clear) idle_=0;
 else if(idle_ >= static_cast<unsigned>(i.threshold)) {event("TIMEOUT"); fired_=true;}
 else ++idle_;
 aw_seen_=aw_seen_ || ah; w_seen_=w_seen_ || wh; remote_seen_=remote_seen_ || rh;
 event("DONE",writes_.empty());
}
}
