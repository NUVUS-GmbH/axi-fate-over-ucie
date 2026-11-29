#include "oca/reference_profile.hpp"
#include <fstream>
#include <iostream>
// @need-ids: SYSTEMC_SIM_001
int sc_main(int argc,char** argv) {
 if(argc!=2) {std::cerr << "usage: oca_profile_sim stimulus.txt\n"; return 2;}
 std::ifstream in(argv[1]); if(!in) return 2;
 try {oca::ReferenceProfile profile("oca_reference",in,std::cout); sc_core::sc_start();}
 catch(const std::exception& e) {std::cerr << e.what() << '\n'; return 1;}
 return 0;
}
