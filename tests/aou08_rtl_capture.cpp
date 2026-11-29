#include "aou08/protocol.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace aou08;
int main(int argc,char**argv) {
  if(argc!=2) return 2;
  try {
    std::ifstream file(argv[1]); if(!file) throw std::runtime_error("capture missing");
    Unpacker unpacker[2];CreditBank credit[2];bool req[2]{},ack[2]{};
    unsigned frames=0,messages=0,data=0; int side;std::string hex;
    while(file>>side>>hex) {
      if(side<0||side>1||hex.size()!=512) throw std::runtime_error("capture format");
      Wire wire{};for(unsigned n=0;n<256;++n)wire[n]=std::stoul(hex.substr(n*2,2),nullptr,16);
      auto h=header(wire);credit[1-side].apply_header(h.credit);++frames;
      for(const auto& m:unpacker[side].accept(wire)) {
        ++messages;
        if(m.type==Type::Misc) {
          if(m.misc==4) {if(!ack[side])throw std::runtime_error("RTL grant before own ACK");credit[1-side].apply(m.grants);}
          else if(m.op==Op::ActivateReq) {req[side]=true;for(const auto& p:m.profiles)if(!(p==Profile{}))throw std::runtime_error("non-Basic RTL profile");}
          else if(m.op==Op::ActivateAck) {if(!req[1-side])throw std::runtime_error("RTL ACK before peer Req");ack[side]=true;}
        } else {
          if(!ack[0]||!ack[1])throw std::runtime_error("RTL data before bilateral activation");
          if(!credit[side].consume(m.rp,m.type,granules(m))) throw std::runtime_error("RTL granule credit underflow");
          const auto encoded=encode(m);const auto round=decode(encoded);
          if(round.data!=m.data || round.address!=m.address || round.user!=m.user)throw std::runtime_error("codec mismatch");
          ++data;
        }
      }
    }
    if(!data||unpacker[0].partial()||unpacker[1].partial())throw std::runtime_error("empty or truncated capture");
    std::cout<<"RTL capture accepted: "<<frames<<" flits, "<<messages<<" messages, "<<data<<" AXI messages\n";
  }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
