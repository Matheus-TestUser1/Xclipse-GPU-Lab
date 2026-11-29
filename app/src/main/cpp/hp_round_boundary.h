#pragma once
#include <cstdint>
#include <ostream>
#include <iomanip>
namespace hp_boundary {
constexpr unsigned FIRST=189, END=207;
constexpr unsigned offsets[]={0,1,0xfff,0x1000,0x1001,0x1fff,0x2000,0x2001};
constexpr uint32_t input(unsigned i){
 return (i>=32?0x80000000u:0u) | (0x3e000000u+((i/8)%4)*0x2000u+offsets[i%8]);
}
// All corpus values are finite normal FP16-range values; convert via exact integer bits.
constexpr uint32_t trunc(uint32_t b){return b&~0x1fffu;}
constexpr uint32_t nearest(uint32_t b){
 auto lo=trunc(b),rem=b&0x1fffu;
 return lo+((rem>0x1000u||(rem==0x1000u&&(lo&0x2000u)))?0x2000u:0u);
}
constexpr unsigned mode(int id){return unsigned(id-FIRST)/6;}
constexpr unsigned position(int id){return unsigned((id-FIRST)%6/2);}
constexpr bool promoted(int id){return (id-FIRST)%2!=0;}
inline void initialize(uint32_t* d){
 for(unsigned i=0;i<64;i++){
  d[128+i]=input(i);
  // Vary exact coefficients and avoid compile-time constants.
  d[192+i]=0x3f800000u+((i%8)<<13);
  d[256+i]=0x3a800000u+((i%4)<<13);
  d[512+i]=0xffffffffu;
 }
}
inline void results(std::ostream& o,const uint32_t* d,int id,unsigned expectedWave){
 unsigned rte=0,rtz=0,distinct=0,neither=0,badWave=0,selected=0;
 o<<"HPRB_ROWS|lane|input32|coeff32|add32|converted32|fma32|expected_rte32|expected_rtz32|wave\n";
 for(unsigned i=0;i<64;i++){
  auto b=d[128+i],r=nearest(b),t=trunc(b),got=d[512+i];
  rte+=got==r;rtz+=got==t;distinct+=r!=t;neither+=got!=r&&got!=t;
  if(mode(id))selected+=got!=(mode(id)==1?r:t);
  badWave+=d[64+i]!=expectedWave;
  o<<"HPRB_ROW|"<<i<<std::hex<<"|"<<b<<"|"<<d[192+i]<<"|"<<d[256+i]<<"|"<<got<<"|"<<d[i]<<"|"<<r<<"|"<<t<<std::dec<<"|"<<d[64+i]<<"\n";
 }
 o<<"HPRB_SUMMARY|rte_matches="<<rte<<"|rtz_matches="<<rtz<<"|distinguishing_inputs="<<distinct<<"|neither="<<neither<<"|wave_mismatches="<<badWave<<"|explicit_mode_mismatches=";
 if(mode(id))o<<selected;else o<<"NA";
 o<<"\nHPRB_LIMIT|conversion oracle covers finite normal FP16-range corpus only; FMA output is observational. Separate conversion store can affect allocation and opcode selection.\n";
}
}
