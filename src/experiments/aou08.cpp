#include "experiments/registry.hpp"
#include "experiments/support.hpp"
#include "common/config.hpp"

namespace ucie::experiments {
namespace {
// @test-ids: TEST_AOU08_CLEAN
void base(Config& c, Scenario& s) {
  c.aou08_basic = true; c.single_inflight_slot = false;
  c.retry_enabled = true; c.crc_enabled = true;
  s.policy = RecoveryPolicy::Discard;
  s.guest_outstanding = {8,8,8};
  for (int i = 0; i < 8; ++i) {
    auto write = mem(0, 0, 0x12340000 + i, 0x2000 + 4*i);
    write.wait_for_previous = true; write.axi_id = 7;
    s.issues.push_back(write);
    auto read = write; read.op = OpKind::MemoryRead; read.data = 0;
    s.issues.push_back(read);
  }
}
// @test-ids: TEST_AOU08_CREDITS
void credits(Config& c, Scenario& s) {
  base(c,s); c.aou08_capacity = 8; c.target_accept_cycles = 50;
  auto pairs = s.issues; s.issues.clear();
  for (std::size_t i = 0; i < pairs.size(); i += 2) {
    auto write = pairs[i]; write.wait_for_previous = false; s.issues.push_back(write);
  }
  for (std::size_t i = 1; i < pairs.size(); i += 2) s.issues.push_back(pairs[i]);
}
// @test-ids: TEST_AOU08_WRAP
void wrap(Config& c, Scenario& s) {
  base(c,s);
  auto pair = s.issues; s.issues.clear();
  for (int i = 0; i < 40; ++i) s.issues.insert(s.issues.end(),pair.begin(),pair.end());
}
// @test-ids: TEST_AOU08_AUTO_IDS
void auto_ids(Config& c,Scenario& s) {
  wrap(c,s);auto duplicate=s.issues;s.issues.insert(s.issues.end(),duplicate.begin(),duplicate.end());
  for(auto& i:s.issues)i.axi_id=-1;
}
// @test-ids: TEST_AOU08_REPLAY
void replay(Config& c, Scenario& s) {
  base(c,s);
  FaultSpec f; f.issue_index = 0; f.trigger = Trigger::Phase; f.phase = Phase::Transmitting;
  f.kind = FaultKind::SingleBit; s.faults.push_back(f);
}
// @test-ids: TEST_AOU08_DUPLICATE
void duplicate(Config& c, Scenario& s) {
  base(c,s);
  FaultSpec f; f.issue_index = 0; f.trigger = Trigger::Phase; f.phase = Phase::Transmitting;
  f.kind = FaultKind::DuplicatedFlit; s.faults.push_back(f);
}
// @test-ids: TEST_AOU08_ACK_LOSS
void ack_loss(Config& c, Scenario& s) {
  base(c,s);
  FaultSpec f; f.issue_index = 0; f.trigger = Trigger::Phase; f.phase = Phase::ResponseTransmitting;
  f.kind = FaultKind::AckNakLoss; f.persistent = false; s.faults.push_back(f);
}
// @test-ids: TEST_AOU08_RETRAIN
void retrain(Config& c, Scenario& s) {
  base(c,s);
  FaultSpec f; f.issue_index = 0; f.trigger = Trigger::Phase; f.phase = Phase::ResponseTransmitting;
  f.kind = FaultKind::ForcedRetrain; s.faults.push_back(f);
}
// @test-ids: TEST_AOU08_RECOVERY
void recovery(Config& c, Scenario& s) {
  base(c,s);
  FaultSpec f; f.issue_index = 0; f.trigger = Trigger::Phase; f.phase = Phase::ArchitecturalCommit;
  f.kind = FaultKind::ForcedLinkError; s.faults.push_back(f);
}
// @test-ids: TEST_AOU08_EXTENDED
void extended(Config& c, Scenario& s) {
  base(c,s); s.issues.clear(); c.aou08_rps=4; c.aou08_capacity=30;
  c.axi_resp_ready_delay_cycles=3;
  for (unsigned rp=0;rp<4;++rp) for (unsigned width:{32u,64u,128u}) {
    Issue w; w.op=OpKind::MemoryWrite; w.address=0x4000; w.axi_id=7;
    w.wait_for_previous=true; w.burst_len=4096/width;
    w.aou.rp=rp; w.aou.data_bytes=width; w.aou.size=width==32?5:width==64?6:7;
    w.aou.user=0xa123+rp; w.aou.prot=5; w.aou.cache=10; w.aou.qos=13;
    w.aou.full_write=true;
    for (int b=0;b<w.burst_len;++b) {
      aou08::AxiBeat beat; beat.data.resize(width); beat.strobes.resize(width/8,255); beat.user=0xb123+b;
      for (unsigned n=0;n<width;++n) beat.data[width-1-n]=(rp*31+b*width+n)&255;
      w.aou.writes.push_back(beat);
    }
    s.issues.push_back(w);
    auto r=w; r.op=OpKind::MemoryRead; r.aou.writes.clear(); s.issues.push_back(r);
  }
}
// @test-ids: TEST_AOU08_ADDRESS64
void address64(Config& c,Scenario& s) {
  extended(c,s);s.issues.resize(2);
  for(auto& i:s.issues) {i.address=~std::uint64_t{0}-31;i.burst_len=1;}
  s.issues[0].aou.writes.resize(1);
}
// @test-ids: TEST_AOU08_FRAGMENTED
void fragmented(Config& c, Scenario& s) { extended(c,s);c.aou08_capacity=257; }
// @test-ids: TEST_AOU08_STROBES
void strobes(Config& c,Scenario& s) {
  extended(c,s);s.issues.resize(2);auto& w=s.issues[0];auto& r=s.issues[1];
  w.burst_len=r.burst_len=4;w.aou.writes.resize(4);w.aou.full_write=false;
  for(auto& b:w.aou.writes) for(auto& strobe:b.strobes) strobe=0x55;
}
// @test-ids: TEST_AOU08_SAME_IDS
void same_ids(Config& c,Scenario& s) {
  base(c,s);auto pairs=s.issues;s.issues.clear();
  for(unsigned n=0;n<8;++n) {auto w=pairs[2*n];w.wait_for_previous=false;s.issues.push_back(w);}
  for(unsigned n=0;n<8;++n)s.issues.push_back(pairs[2*n+1]);
}
// @test-ids: TEST_AOU08_NARROW
void narrow(Config& c, Scenario& s) {
  base(c,s);s.issues.clear();
  for (unsigned size=0;size<5;++size) {
    Issue w; w.op=OpKind::MemoryWrite; w.address=0x8001; w.axi_id=3;
    w.wait_for_previous=true;w.burst_len=8;w.aou.size=size;w.data=0x12345678;
    s.issues.push_back(w);auto r=w;r.op=OpKind::MemoryRead;s.issues.push_back(r);
  }
}
// @test-ids: TEST_AOU08_EXCLUSIVE
void exclusive(Config& c, Scenario& s) {
  base(c,s);s.issues.clear();
  Issue r;r.op=OpKind::MemoryRead;r.address=0x9000;r.axi_id=9;r.wait_for_previous=true;r.aou.lock=true;
  s.issues.push_back(r);
  auto w=r;w.op=OpKind::MemoryWrite;w.data=123;s.issues.push_back(w);
  s.issues.push_back(r);
  auto interfere=w;interfere.aou.lock=false;interfere.axi_id=10;interfere.data=456;s.issues.push_back(interfere);
  s.issues.push_back(w);
  r.aou.lock=false;s.issues.push_back(r);
}
// @test-ids: TEST_AOU08_SHUTDOWN
void shutdown(Config& c, Scenario& s) { base(c,s);c.aou08_shutdown=true; }
// @test-ids: TEST_AOU08_ADDRESS64, TEST_AOU08_EXCLUSIVE, TEST_AOU08_EXTENDED, TEST_AOU08_FRAGMENTED, TEST_AOU08_NARROW, TEST_AOU08_STROBES
void extended_check(const Scenario& s,const RunResult& r,Verdict& v) {
  require(v,r.transactions.size()==s.issues.size(),"all extended requests ran");
  for (std::size_t i=0;i<r.transactions.size();++i) {
    const auto& tx=r.transactions[i];const auto& sent=s.issues[i];const auto& req=tx.aou.received_request;
    require(v,tx.visible.axi_completed_ok,"extended request completed");
    require(v,req.rp==sent.aou.rp && req.size==sent.aou.size && req.len+1==unsigned(sent.burst_len) &&
      req.user==sent.aou.user && req.prot==sent.aou.prot && req.cache==sent.aou.cache && req.qos==sent.aou.qos &&
      req.lock==sent.aou.lock,"request attributes survived wire");
    require(v,tx.aou.accepted_responses==(tx.is_write?1u:unsigned(sent.burst_len)),"AXI accepted every response beat");
    if (tx.is_write && !sent.aou.writes.empty()) for (unsigned b=0;b<sent.aou.writes.size();++b)
      require(v,tx.aou.received_writes.at(b).data==sent.aou.writes[b].data &&
        tx.aou.received_writes.at(b).user==sent.aou.writes[b].user,"write beat and USER survived wire");
    if (!tx.is_write) for (unsigned b=0;b<tx.aou.received_responses.size();++b) {
      const auto& m=tx.aou.received_responses[b];
      require(v,m.user==sent.aou.user && m.last==(b+1==unsigned(sent.burst_len)),"RUSER/RLAST mapping");
      if (s.name=="aou08_extended" || s.name=="aou08_fragmented" || s.name=="aou08_address64") {
        const auto& expected=s.issues[i-1].aou.writes[b].data;
        require(v,m.data==expected,"all wide burst bytes round trip");
      } else if(s.name=="aou08_strobes") {
        auto expected=s.issues[i-1].aou.writes[b].data;
        for(unsigned lane=1;lane<expected.size();lane+=2)expected[expected.size()-1-lane]=0;
        require(v,m.data==expected,"disabled strobes preserve memory bytes");
      } else if(s.name=="aou08_narrow") {
        aou08::Bytes expected(32);
        const auto width=1u<<sent.aou.size;
        const auto address=b==0?sent.address:sent.address/width*width+b*width;
        const auto count=width-(address%width);
        for(unsigned n=0;n<count;++n)expected[31-(address+n)%32]=std::uint32_t(0x12345678)>>(8*(n%4));
        require(v,m.data==expected,"unaligned/narrow byte lanes");
      }
    }
  }
  if(s.name=="aou08_exclusive") {
    require(v,r.transactions.at(1).visible.axi_resp==AxiResp::Exokay,"exclusive success");
    require(v,r.transactions.at(4).visible.axi_resp==AxiResp::Okay &&
      r.transactions.at(4).ground.architectural_commit_count==0,"exclusive failure has no effect");
    require(v,r.transactions.at(5).data==456,"intervening write preserved");
  }
}
// @test-ids: TEST_AOU08_ACK_LOSS, TEST_AOU08_AUTO_IDS, TEST_AOU08_CLEAN, TEST_AOU08_CREDITS, TEST_AOU08_DUPLICATE, TEST_AOU08_RECOVERY, TEST_AOU08_REPLAY, TEST_AOU08_RETRAIN, TEST_AOU08_SAME_IDS, TEST_AOU08_SHUTDOWN, TEST_AOU08_WRAP
void check(const Scenario& s, const RunResult& r, Verdict& v) {
  require(v, r.aou08_activations == (s.name == "aou08_recovery" ? 2u : 1u), "wire activation count");
  if (s.name == "aou08_retrain") require(v, r.retrain_events == 1, "Retrain must fire");
  if (s.name == "aou08_replay") require(v, r.crc_failures == 1, "CRC fault must fire");
  if (s.name == "aou08_duplicate" || s.name == "aou08_ack_loss")
    require(v, r.transparent_retries > 0, "duplicate/replayed flit must be suppressed");
  if (s.name == "aou08_wrap") require(v, r.aou08_frames_tx > 1024, "sequence wrap must be exercised");
  require(v, r.transactions.size() == s.issues.size(), "all AoU requests must run");
  for (std::size_t i = 0; i < r.transactions.size(); ++i) {
    const auto& t = r.transactions[i];
    if (s.name == "aou08_recovery" && i == 0) continue;
    require(v,t.aou.received_request.id==t.axi_id,"wire ID matches local 10-bit interface");
    require(v, t.visible.axi_completed_ok, "AoU request must complete successfully");
    require(v, t.ground.architectural_commit_count == 1, "AoU request must commit exactly once");
    if (t.op == OpKind::MemoryRead)
      require(v, t.data == 0x12340000 + int((t.address - 0x2000)/4), "decoded AoU read data must match write");
  }
}
}
void register_aou08(Registry& r) {
  r.add("aou08_auto_ids",auto_ids,check);
  r.add("aou08_address64",address64,extended_check);
  r.add("aou08_fragmented",fragmented,extended_check);r.add("aou08_strobes",strobes,extended_check);
  r.add("aou08_same_ids",same_ids,check);
  r.add("aou08_extended",extended,extended_check); r.add("aou08_narrow",narrow,extended_check);
  r.add("aou08_exclusive",exclusive,extended_check);r.add("aou08_shutdown",shutdown,check);
  r.add("aou08_clean",base,check); r.add("aou08_credits",credits,check);
  r.add("aou08_replay",replay,check); r.add("aou08_duplicate",duplicate,check);
  r.add("aou08_retrain",retrain,check);
  r.add("aou08_ack_loss",ack_loss,check);
  r.add("aou08_wrap",wrap,check); r.add("aou08_recovery",recovery,check);
}
}
