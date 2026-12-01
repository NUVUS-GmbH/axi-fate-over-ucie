#include "aou08/protocol.hpp"
#include "aou08/fdi.hpp"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace aou08;
namespace {
int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; ++failures; } } while (false)
void rejects(const std::function<void()>& fn) { bool bad=false; try {fn();} catch(const std::invalid_argument&) {bad=true;} CHECK(bad); }
Message request(Type t=Type::WriteReq, unsigned rp=0) { Message m; m.type=t; m.rp=rp; return m; }
Message data(Type t, unsigned bytes=32, unsigned rp=0) { Message m; m.type=t; m.rp=rp; m.data.resize(bytes,0xa5); if(t==Type::WriteData) m.strobes.resize(bytes/8,0xff); return m; }
Message control(Op op) { Message m; m.type=Type::Misc; m.op=op; return m; }
Config config(unsigned rps=1, unsigned fdid=0) { Config c; c.rps=rps; c.fdid=fdid; for(unsigned r=0;r<rps;++r) c.capacity[r]={128,128,128,128,8}; return c; }
void deliver(Endpoint& dst, const std::vector<Wire>& frames) { for(const auto& f:frames) dst.receive(f); }
void pump(Endpoint& a, Endpoint& b) {
  for(unsigned step=0;step<200;++step) {
    auto ab=a.transmit(),ba=b.transmit(); deliver(b,ab);deliver(a,ba);
    if(ab.empty()&&ba.empty()) return;
  }
  CHECK(false);
}
void boot(Endpoint& a, Endpoint& b) { validate_pair(a.config(),b.config()); a.transport_ready(6,true);b.transport_ready(6,true);a.activate();b.activate();pump(a,b);CHECK(a.state()==State::Enabled);CHECK(b.state()==State::Enabled); }
void fdi_boundary() {
  Wire wire{};for(unsigned i=0;i<256;++i)wire[i]=i;
  for(unsigned width:{32u,64u,128u,256u}) {
    for(unsigned cancel_at=0;cancel_at<256/width;++cancel_at) {
      FdiReceiver fdi(width);std::optional<Wire> out;
      for(unsigned n=0;n<=cancel_at;++n) {
        Bytes beat(wire.begin()+n*width,wire.begin()+(n+1)*width);
        CHECK(!fdi.tick(beat,false,true,false));
        out=fdi.tick(beat,true,true,n==cancel_at);CHECK(!out);
      }
      CHECK(fdi.pending_bytes()==0);
      for(unsigned n=0;n<256/width;++n) {
        Bytes beat(wire.begin()+n*width,wire.begin()+(n+1)*width);
        out=fdi.tick(beat,true,true,false);
        CHECK(bool(out)==(n+1==256/width));
      }
      CHECK(out && *out==wire);
      fdi.tick(Bytes(width),true,true,false);
      CHECK(!fdi.tick({},false,false,false));CHECK(fdi.pending_bytes()==0);
    }
  }
}
void codec_vectors() {
  // Independent literal vector from table 2 / figure 6, not encoder->decoder only.
  Message m=request(Type::WriteReq,2);m.lock=true;m.user=0xabcd;m.id=0x155;m.size=5;m.prot=3;m.len=7;m.cache=9;m.qos=6;m.address=0x0123456789abcdefULL;
  Bytes expected{0x19,0xab,0xcd,0x55,0x6b,0x07,0x96,0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef};
  CHECK(encode(m)==expected);auto d=decode(expected);CHECK(d.address==m.address&&d.id==m.id&&d.rp==2&&d.user==0xabcd&&d.lock);
  m.type=Type::ReadReq;expected[0]=0x29;CHECK(encode(m)==expected);
  m=request(Type::WriteResp,3);m.user=0x1234;m.id=0x3ff;m.response=2;
  CHECK(encode(m)==Bytes({0x5c,0x12,0x34,0xff,0xe0}));
  const unsigned wg[]={8,15,30},rg[]={8,14,27},fg[]={7,14,27};
  for(unsigned width=0;width<3;++width) for(Type t:{Type::WriteData,Type::ReadData,Type::WriteDataFull}) {
    m=data(t,32u<<width,3);m.user=0xbeef;m.id=1023;m.response=3;m.last=true;
    auto b=encode(m); CHECK(b.size()==5*(t==Type::WriteData?wg[width]:t==Type::ReadData?rg[width]:fg[width]));
    CHECK(b[0]==((unsigned(t)<<4)|12|width));CHECK(b[1]==0xbe&&b[2]==0xef);
    d=decode(b); CHECK(d.data==m.data&&d.user==m.user&&d.rp==3);
    if(t==Type::WriteData)CHECK(d.strobes==m.strobes);
    if(t==Type::ReadData)CHECK(d.last&&d.response==3&&d.id==1023);
    if(b.size()>3+m.data.size() && t==Type::WriteDataFull) {b.back()=1;rejects([&]{decode(b);});}
  }
  CHECK(encode(control(Op::ActivateReq))==Bytes({4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}));
  CHECK(encode(control(Op::ActivateAck))==Bytes({4,0x20,0,0,0}));
  CHECK(encode(control(Op::DeactivateReq))==Bytes({4,0x40,0,0,0}));
  CHECK(encode(control(Op::DeactivateAck))==Bytes({4,0x60,0,0,0}));
  Message grant;grant.type=Type::Misc;grant.misc=4;grant.grants[0][0]=1;
  CHECK(encode(grant)==Bytes({8,0x40,0,0,0,0,0,0,0,0}));
  for(unsigned e=0;e<8;++e) {grant.grants={};grant.grants[3][3]=credit_value(e);CHECK(decode(encode(grant)).grants==grant.grants);}
  m=request();m.id=1024;rejects([&]{encode(m);});
  m=data(Type::WriteData,16);rejects([&]{encode(m);});
  m=data(Type::WriteDataFull);m.strobes={0,0,0,0};rejects([&]{encode(m);});
  rejects([]{decode(Bytes{0x33,0,0,0,0});});
  CHECK(read_data_bytes(0)==32&&read_data_bytes(5)==32&&read_data_bytes(6)==64&&read_data_bytes(7)==128);
}
void geometry_and_packing() {
  Wire w{}; Header h{3,(std::uint64_t{1}<<47)|(std::uint64_t{1}<<24)|(std::uint64_t{1}<<12)|1,0xa55a}; header(w,h);
  CHECK(w[62]==0x13&&w[63]==0&&w[64]==0x10&&w[65]==0&&w[190]==0x10&&w[191]==0&&w[192]==0&&w[193]==0x80);
  CHECK(w[128]==0x5a&&w[129]==0xa5);CHECK(header(w).starts==h.starts);
  CHECK(granule_offset(0)==2&&granule_offset(11)==57&&granule_offset(12)==66&&granule_offset(47)==249);
  Packer pack(3); Unpacker unpack;
  // 30 + 30 + 3 granules: continuation occupies G0..G11 in second flit.
  std::vector<Message> input{data(Type::WriteData,128),data(Type::WriteData,128,1),request(Type::ReadReq,1)};
  auto frames=pack.pack(input);CHECK(frames.size()==2);CHECK(header(frames[0]).starts==(1ULL|(1ULL<<30)));CHECK(header(frames[1]).starts==(1ULL<<12));
  auto first=unpack.accept(frames[0]);CHECK(first.size()==1&&unpack.partial());auto second=unpack.accept(frames[1]);CHECK(second.size()==2&&!unpack.partial());CHECK(second[0].rp==1&&second[0].data==input[1].data);
  for(unsigned off=0;off<48;++off) { // every message start position across every supported size
    for(auto t:{Type::WriteReq,Type::WriteData,Type::ReadData,Type::WriteDataFull}) for(unsigned bytes:{32,64,128}) {
      std::vector<Message> msgs(off,request(Type::WriteResp)); msgs.push_back(t==Type::WriteReq?request():data(t,bytes));
      Unpacker u;unsigned n=0;for(const auto& f:pack.pack(msgs)) n+=u.accept(f).size();CHECK(n==off+1&&!u.partial());
    }
  }
  auto f=pack.pack({request(),control(Op::ActivateReq),request()});CHECK(f.size()==3);CHECK(header(f[1]).starts==1);CHECK(unpack.accept(f[1]).size()==1);
  Message grant;grant.type=Type::Misc;grant.misc=4;
  auto many=pack.pack(std::vector<Message>(5,grant));CHECK(many.size()==2);
  CHECK(header(many[0]).starts==(1ULL|(1ULL<<2)|(1ULL<<24)|(1ULL<<26)));
  CHECK(header(many[1]).starts==1);
  Wire empty{};header(empty,Header{3,0,0});CHECK(unpack.accept(empty).empty());
  Unpacker u;u.accept(frames[0]);auto corrupt=frames[1];auto hh=header(corrupt);hh.starts|=1;header(corrupt,hh);rejects([&]{u.accept(corrupt);});
  u.reset();u.accept(frames[0]);corrupt=frames[1];hh=header(corrupt);hh.fdid=2;header(corrupt,hh);rejects([&]{u.accept(corrupt);});
  u.reset();corrupt=f[1];hh=header(corrupt);hh.starts|=(1ULL<<10);header(corrupt,hh);rejects([&]{u.accept(corrupt);});
}
void credits() {
  CreditBank c(4,255);
  CHECK(c.available(0,Type::WriteReq)==0);c.grant(0,0,4);CHECK(!c.consume(0,Type::WriteReq,5));CHECK(c.available(0,Type::WriteReq)==4);
  CHECK(c.consume(0,Type::WriteReq,3));CHECK(c.available(0,Type::WriteReq)==1);
  c.grant(1,2,30);CHECK(c.consume(1,Type::WriteDataFull,27));CHECK(c.available(1,Type::WriteData)==3);CHECK(c.available(0,Type::WriteData)==0);
  CHECK(c.consume(0,Type::Misc,100));c.grant(0,0,~0u);CHECK(c.available(0,Type::WriteReq)==255);
  const unsigned values[]={0,1,4,8,16,32,64,128};
  for(unsigned rp=0;rp<4;++rp)for(unsigned t=0;t<5;++t)for(unsigned e=0;e<(t==4?4u:8u);++e) {
    c.reset();c.apply_header((rp<<14)|(e<<(3*t)));CHECK(c.available(rp,Type(t+1))==values[e]);
  }
  c.reset();c.apply_header(2);Pools p{};p[0][0]=8;c.apply(p);CHECK(c.available(0,Type::WriteReq)==12);
  CreditBank one;rejects([&]{one.apply_header(1<<14);});p={};p[1][0]=1;rejects([&]{one.apply(p);});
  c.reset();CHECK(c.available(0,Type::WriteReq)==0);rejects([]{credit_encoding(3);});
}
void activation_and_errors() {
  auto c=config();Endpoint a(c),b(c);
  CHECK(!a.send(request()));CHECK(a.transmit().empty());rejects([&]{a.activate();});rejects([&]{a.transport_ready(5,true);});rejects([&]{a.transport_ready(6,false);});
  a.transport_ready(6,true);b.transport_ready(6,true);a.activate();
  auto req=a.transmit();CHECK(a.state()==State::Activate);deliver(b,req);CHECK(b.state()==State::Activate);
  auto req_b=b.transmit();deliver(a,req_b);auto ack_a=a.transmit();CHECK(a.state()==State::Activate);deliver(b,ack_a);
  CHECK(b.state()==State::Activate);CHECK(!a.send(request()));
  auto ack_b=b.transmit();CHECK(b.state()==State::Enabled);deliver(a,ack_b);CHECK(a.state()==State::Enabled);pump(a,b);
  CHECK(a.available(0,Type::WriteReq)==128&&b.available(0,Type::WriteResp)==8);
  CHECK(a.peer_profiles()[0]==Profile{});
  // Inconsistent ActivateReq while enabled -> ERROR; no transmission or receive effects.
  deliver(a,Packer().pack({control(Op::ActivateReq)}));CHECK(a.state()==State::Error);
  auto before=a.available(0,Type::WriteReq);CHECK(a.transmit().empty());CHECK(!a.send(request()));
  deliver(a,Packer().pack({request()}));CHECK(a.drain().empty());CHECK(a.available(0,Type::WriteReq)==before);
  a.recover();CHECK(a.state()==State::Disabled&&a.available(0,Type::WriteReq)==0);rejects([&]{a.activate();});
  b.fail("adapter link-down");b.recover();boot(a,b);
  Endpoint lone(config());lone.transport_ready(6,true);lone.activate();lone.transmit();for(int i=0;i<100;++i)CHECK(lone.transmit().empty());CHECK(lone.state()==State::Activate);
  Endpoint early(config());early.transport_ready(6,true);deliver(early,Packer().pack({request()}));CHECK(early.state()==State::Error);
  auto wrong=config();wrong.profiles[0].id=16;rejects([&]{Endpoint ep(wrong);});
  auto fewer=config(1),more=config(4);rejects([&]{validate_pair(fewer,more);});
  Endpoint wrongid(config(1,1));wrongid.transport_ready(6,true);deliver(wrongid,Packer(0).pack({control(Op::ActivateReq)}));CHECK(wrongid.state()==State::Error);
}
void paired_flow() {
  auto c=config(2);c.capacity[0][0]=4;c.capacity[0][2]=30;c.capacity[1][0]=8;
  Endpoint a(c),b(c);boot(a,b);
  CHECK(a.send(request()));CHECK(a.send(request()));CHECK(a.send(data(Type::WriteData,128)));CHECK(a.send(request(Type::WriteReq,1)));pump(a,b);
  auto got=b.drain();CHECK(got.size()==3);CHECK(a.available(0,Type::WriteReq)==1);CHECK(a.available(0,Type::WriteData)==0);pump(a,b);CHECK(b.drain().size()==1);
  // Return every last residual granule: encoded grants 1+1+1, not rounded up.
  pump(a,b);CHECK(a.available(0,Type::WriteReq)==4);CHECK(a.available(0,Type::WriteData)==30);
  auto asym=config();asym.capacity[0]={0,0,0,128,8};Endpoint initiator(asym),target(config());boot(initiator,target);
  CHECK(target.available(0,Type::WriteReq)==0&&target.available(0,Type::ReadData)==128);
  // Identical type/RP on a different FDId is a different endpoint's credit bank.
  Endpoint other(config(1,1));CHECK(other.available(0,Type::WriteReq)==0);
}
void deactivation() {
  Endpoint a(config()),b(config());boot(a,b);
  CHECK(!a.deactivate(false));CHECK(a.state()==State::Enabled);CHECK(a.deactivate(true));
  deliver(b,a.transmit());CHECK(a.state()==State::Deactivate&&b.state()==State::Deactivate);CHECK(!a.send(request()));
  // Late incoming request after local DeactivateReq still requires a response.
  CHECK(b.send(request()));deliver(a,b.transmit()); // DeactivateAck first
  deliver(a,b.transmit());CHECK(a.drain().size()==1);CHECK(a.send(data(Type::ReadData)));
  pump(a,b);CHECK(b.drain().size()==1);pump(a,b);
  CHECK(a.state()==State::Deactivate);CHECK(b.deactivate(true));pump(a,b);
  CHECK(a.state()==State::Disabled&&b.state()==State::Disabled);CHECK(a.available(0,Type::WriteReq)==0);CHECK(a.transmit().empty());
}
void retained_receive_credit() {
  Endpoint a(config()), b(config()); boot(a,b);
  CHECK(a.send(request())); pump(a,b);
  const auto held = b.take_received(); CHECK(held.size()==1);
  CHECK(a.available(0,Type::WriteReq)==125);
  pump(a,b); CHECK(a.available(0,Type::WriteReq)==125);
  // Downstream-held storage remains occupied after removing the decode queue.
  CHECK(a.deactivate(true)); CHECK(b.deactivate(true)); pump(a,b);
  CHECK(b.state()==State::Deactivate);
  b.release(held.front()); CHECK(b.state()==State::Disabled);
}
void adversarial_and_recovery() {
  Endpoint a(config()),b(config());boot(a,b);
  // Both credit methods contribute, assigned to this endpoint, with saturation.
  Message grant;grant.type=Type::Misc;grant.misc=4;grant.grants[0][0]=8;
  auto frames=Packer().pack({grant});auto h=header(frames[0]);h.credit=2;header(frames[0],h);
  auto prior=a.available(0,Type::WriteReq);a.receive(frames[0]);CHECK(a.available(0,Type::WriteReq)==prior+12);
  // An unsupported resource plane is not silently merged into RP0.
  grant.grants[3][1]=1;deliver(a,Packer().pack({grant}));CHECK(a.state()==State::Error);
  // Failure during a cross-flit message suppresses its remaining pieces.
  auto msg=data(Type::WriteData,128);auto two=Packer().pack({msg,msg});
  b.receive(two[0]);b.fail("integrity failure on second flit");b.receive(two[1]);CHECK(b.drain().empty());CHECK(b.transmit().empty());
  a.recover();b.recover();boot(a,b);CHECK(a.send(request()));pump(a,b);CHECK(b.drain().size()==1);pump(a,b);
  // Malformed header is rejected before message delivery.
  auto broken=Packer().pack({request()})[0];broken[62]|=4;b.receive(broken);CHECK(b.state()==State::Error);
  // Excess Misc messages in a half-flit are rejected by the receiver.
  Unpacker u;Wire bad{};header(bad,Header{0,1ULL|(1ULL<<2)|(1ULL<<4),0});
  grant.grants={};auto bytes=encode(grant);
  for(unsigned start:{0u,2u,4u})for(unsigned g=0;g<2;++g)std::copy_n(bytes.begin()+5*g,5,bad.begin()+granule_offset(start+g));
  rejects([&]{u.accept(bad);});
  // Short-of-credit 30-granule message must remain queued; an independent
  // type still advances. No partial debit or partial wire message is allowed.
  auto small=config();small.capacity[0][2]=29;Endpoint x(small),y(small);boot(x,y);
  CHECK(x.send(data(Type::WriteData,128)));CHECK(x.send(request(Type::ReadReq)));pump(x,y);
  auto got=y.drain();CHECK(got.size()==1&&got[0].type==Type::ReadReq);CHECK(x.available(0,Type::WriteData)==29);
}
void transaction_fate_histories() {
  // Adapter-failure histories: a complete request can be lost at shutdown,
  // or its committed write response can be lost. Neither yields a B message
  // to the initiator. Actual UCIe replay/cancel behavior remains adapter scope.
  std::vector<unsigned> observations[2];unsigned effects[2]={0,0};
  for(unsigned committed=0;committed<2;++committed) {
    Endpoint a(config()),b(config());boot(a,b);
    CHECK(a.send(request()));CHECK(a.send(data(Type::WriteData)));
    auto outgoing=a.transmit();
    if(committed) {
      deliver(b,outgoing);auto delivered=b.drain();CHECK(delivered.size()==2);
      ++effects[committed];CHECK(b.send(request(Type::WriteResp)));
      auto lost_response=b.transmit();CHECK(!lost_response.empty()); // deliberately not delivered
    }
    a.fail("FDI link-down");b.fail("FDI link-down");
    observations[committed].push_back(unsigned(a.state()));
    observations[committed].push_back(unsigned(a.drain().size()));
    a.recover();b.recover();observations[committed].push_back(a.available(0,Type::WriteReq));boot(a,b);
    observations[committed].push_back(unsigned(a.state()));
    observations[committed].push_back(unsigned(a.drain().size()));
    observations[committed].push_back(a.available(0,Type::WriteReq));
  }
  CHECK(effects[0]==0&&effects[1]==1);CHECK(observations[0]==observations[1]);
}

void sustained_bidirectional_flow() {
  Config c=config(4,2);for(auto& rp:c.capacity)rp={257,257,257,257,257};
  Endpoint a(c),b(c);boot(a,b); // initial capacity requires repeated non-rounded grants
  std::array<std::array<std::deque<Bytes>,5>,4> expected_a,expected_b;
  std::mt19937 rng(0xA008);
  auto enqueue=[&](Endpoint& from, auto& expected) {
    auto t=Type(1+rng()%6);unsigned rp=rng()%4;
    Message m=(t==Type::WriteData||t==Type::ReadData||t==Type::WriteDataFull)?data(t,32u<<(rng()%3),rp):request(t,rp);
    m.user=rng()&65535;m.id=rng()&1023;m.address=(std::uint64_t(rng())<<32)|rng();
    if(!m.data.empty())for(auto& byte:m.data)byte=rng()&255;
    CHECK(from.send(m));expected[rp][pool(t)].push_back(encode(m));
  };
  auto consume=[&](Endpoint& to, auto& expected) {
    for(const auto& m:to.drain()) {
      auto& q=expected[m.rp][pool(m.type)];CHECK(!q.empty());
      if(!q.empty()){CHECK(q.front()==encode(m));q.pop_front();}
    }
  };
  for(unsigned cycle=0;cycle<200;++cycle) {
    for(unsigned n=0;n<8;++n){enqueue(a,expected_b);enqueue(b,expected_a);}
    deliver(b,a.transmit());deliver(a,b.transmit());
    if(cycle%3==0)consume(a,expected_a);
    if(cycle%5==0)consume(b,expected_b);
    CHECK(a.state()==State::Enabled&&b.state()==State::Enabled);
  }
  for(unsigned cycle=0;cycle<200;++cycle) {
    deliver(b,a.transmit());deliver(a,b.transmit());consume(a,expected_a);consume(b,expected_b);
  }
  pump(a,b);
  for(unsigned rp=0;rp<4;++rp)for(unsigned t=0;t<5;++t) {
    CHECK(expected_a[rp][t].empty()&&expected_b[rp][t].empty());
    CHECK(a.available(rp,Type(t+1))==257&&b.available(rp,Type(t+1))==257);
  }
}

}
// @test-ids: TEST_AOU08_PROTOCOL
int main() {
  try {fdi_boundary();codec_vectors();geometry_and_packing();credits();activation_and_errors();paired_flow();deactivation();retained_receive_credit();adversarial_and_recovery();transaction_fate_histories();sustained_bidirectional_flow();}
  catch(const std::exception& e){std::cerr<<"UNEXPECTED: "<<e.what()<<'\n';++failures;}
  std::cout<<"AoU 0.8 Basic Profile component checks: "<<checks<<", failures: "<<failures<<'\n';
  return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
