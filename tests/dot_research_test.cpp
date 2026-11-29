#include "../app/src/main/cpp/dot_research.h"
#include <cassert>
#include <sstream>
int main(){
 using namespace dot_research;
 assert(accum(0x7f7f7f7f,0x7f7f7f7f,0x7fffffff,0,true)==0x7fffffff);
 assert(accum(0x80808080,0x7f7f7f7f,0x80000000,0,true)==0x80000000);
 assert(accum(0xffffffff,0xffffffff,0xffffffff,1,true)==0xffffffff);
 assert(accum(0xffffffff,0xffffffff,0,2,false)==uint32_t(-1020));
 assert(accum(0x80808080,0xffffffff,0x80000000,2,true)==0x80000000);
 for(int id=225;id<241;id++){
  uint32_t d[WORDS]={};initialize(d,id);
  for(unsigned k=0;k<groups(id)*64;k++){d[(bench(id)?OUT:0)+k]=expected(d,id,k%64);d[(bench(id)?WAVE:64)+k]=32;}
  assert(check(d,id,32)==0);
  d[bench(id)?OUT:0]^=1;assert(check(d,id,32)==1);
 }
}
