#include "sim/world.hpp"
#include <iostream>
#include <stdexcept>
// @test-ids: TEST_AOU08_BINDING_API
int sc_main(int,char**) {
  try {
    ucie::Config c;c.aou08_basic=true;c.single_inflight_slot=false;c.aou08_rps=4;
    ucie::RunSpec run;ucie::World w(c,run);
    auto check=[](bool b){if(!b)throw std::runtime_error("register check failed");};
    auto rejects=[&](auto action){bool threw=false;try{action();}catch(const std::invalid_argument&){threw=true;}check(threw);};
    for(unsigned side=0;side<2;++side) {
      check(w.aou08.read_register(side,0)==0);check(w.aou08.read_register(side,4)==4);
      check(w.aou08.read_register(side,8)==0x106);
      for(unsigned rp=0;rp<4;++rp) {
        w.aou08.write_register(side,0x100+rp*8,0);
        check(w.aou08.read_register(side,0x100+rp*8)==0);
        check(w.aou08.read_register(side,0x104+rp*8)==0);
      }
      rejects([&]{w.aou08.write_register(side,0x100,1);});
      rejects([&]{w.aou08.write_register(side,0x104,0);});
      w.aou08.endpoints[side].transport_ready(6,true);w.aou08.endpoints[side].activate();
      w.aou08.endpoints[side].transmit();
      rejects([&]{w.aou08.write_register(side,0x100,0);});
    }
    rejects([&]{w.aou08.read_register(2,0);});
    std::cout<<"AoU firmware register API passed\n";
  } catch(const std::exception&e) {std::cerr<<e.what()<<'\n';return 1;}
  return 0;
}
