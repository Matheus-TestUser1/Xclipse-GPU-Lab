#include "../app/src/main/cpp/low_precision_research.h"
#include <cassert>
#include <sstream>
int main(){
 using namespace low_precision;
 static_assert(dot8(0xffffffffu,0x11111111u,0)==-8);
 static_assert(dot8(0xffffffffu,0xffffffffu,1)==1800);
 static_assert(dot8(0x88888888u,0xffffffffu,2)==-960);
 static_assert(bfRne(0x3f808000u)==0x3f80u);
 static_assert(bfRne(0x3f818000u)==0x3f82u);
 static_assert(bfRne(0xbf808001u)==0xbf81u);
 static_assert(bfRtz(0xbf808001u)==0xbf80u);
 for(int id=241;id<261;id++)for(unsigned wave:{32u,64u}){
  if(id==256&&wave==32)continue;
  uint32_t d[640]={};initialize(d,id);
  // Deliberately reverse lane assignment to validate reported mapping.
  for(unsigned i=0;i<64;i++){d[64+i]=wave;d[320+i]=wave-1-i%wave;d[384+i]=i/wave;}
  for(unsigned i=0;i<64;i++)d[i]=expected(d,id,i);
  std::ostringstream o;report(o,d,id,wave);assert(o.str().find("mismatch=0|wave_mismatch=0|mapping_errors=0")!=std::string::npos);
  if(id<=243)for(unsigned i=0;i<64;i++)assert(expected(d,id,i)==expected(d,id+3,i));
  if(id==251)for(unsigned i=0;i<64;i++)assert(expected(d,id,i)==expected(d,252,i)&&expected(d,id,i)==expected(d,259,i));
  if(lane(id)){d[320]=d[321];assert(mapErrors(d,wave)>0);}
 }
}
