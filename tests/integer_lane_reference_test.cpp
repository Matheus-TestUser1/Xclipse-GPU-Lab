#include "../app/src/main/cpp/integer_lane_reference.h"
#include <cassert>
#include <sstream>
int main(){
 using namespace integer_lane;
 static_assert(shuffle(215)&&shuffle(216)&&!shuffle(217));
 assert(dotRef(0xffffffffu,0x01010101u,8,true)==0xfffffffcu);
 assert(dotRef(0xffffffffu,0x01010101u,8,false)==1020);
 assert(dotRef(0x80008000u,0x80008000u,16,true)==0x80000000u);
 assert(dotRef(0xffffffffu,0xffffffffu,16,false)==0xfffc0002u);
 assert(packedRef(0xffffffffu,0x01010101u,8)==0xfefefefeu);
 for(int id=207;id<225;id++)for(unsigned w:{32u,64u}){
  uint32_t d[640]={};initialize(d,id);
  for(unsigned i=0;i<64;i++){d[i]=expected(d,id,i,w);d[64+i]=w;}
  std::ostringstream o;results(o,d,id,w);assert(o.str().find("mismatch=0|wave_mismatch=0")!=std::string::npos);
  if(id<=210)for(unsigned i=0;i<64;i++)assert(expected(d,id,i,w)==expected(d,id+4,i,w));
  if(id==217)assert(d[0]==d[191]);
 }
}
