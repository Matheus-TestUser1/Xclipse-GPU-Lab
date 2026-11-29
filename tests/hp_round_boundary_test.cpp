#include "../app/src/main/cpp/hp_round_boundary.h"
#include <cassert>
#include <sstream>
int main(){
 using namespace hp_boundary;
 assert(nearest(0x3e001000)==0x3e000000);
 assert(nearest(0x3e003000)==0x3e004000);
 assert(nearest(0xbe001001)==0xbe002000);
 assert(trunc(0xbe001001)==0xbe000000);
 uint32_t d[640]={};initialize(d);
 unsigned distinct=0;
 for(unsigned i=0;i<64;i++){distinct+=nearest(input(i))!=trunc(input(i));assert(d[128+i]==input(i));d[512+i]=nearest(input(i));d[64+i]=64;}
 assert(distinct==20);
 std::ostringstream o;results(o,d,195,64);assert(o.str().find("explicit_mode_mismatches=0")!=std::string::npos);
 for(int id=189;id<207;id++)assert(mode(id)<3&&position(id)<3);
}
