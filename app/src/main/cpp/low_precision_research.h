#pragma once
#include <cstdint>
#include <ostream>
#include "dot_research.h"
namespace low_precision {
constexpr int FIRST=241,END=261;
constexpr bool explicitDot(int id){return (id>=244&&id<=246)||id==259||id==260;}
constexpr bool shuffle(int id){return id>=253&&id<=256;}
constexpr bool quad(int id){return id==257||id==258;}
constexpr bool lane(int id){return shuffle(id)||quad(id);}
constexpr unsigned kind(int id){return id<=246?unsigned((id-241)%3):unsigned(id==260);}
constexpr int64_t dot8(uint32_t a,uint32_t b,unsigned k){
 int64_t r=0;
 for(unsigned j=0;j<8;j++)r+=integer_lane::component(a,4,j,k!=1)*integer_lane::component(b,4,j,k==0);
 return r;
}
constexpr uint32_t bfInput(unsigned i){
 constexpr uint32_t offsets[]={0,1,0x7fff,0x8000,0x8001,0xffff,0x10000,0x10001};
 return (i>=32?0x80000000u:0u)|(0x3f800000u+((i/8)%4)*0x10000u+offsets[i%8]);
}
constexpr uint32_t bfRne(uint32_t x){return (x+0x7fffu+((x>>16)&1u))>>16;}
constexpr uint32_t bfRtz(uint32_t x){return x>>16;}
inline uint32_t bfPair(int a,int b){return (dot_research::floatBits(a)>>16)|(dot_research::floatBits(b)&0xffff0000u);}
inline void initialize(uint32_t* d,int id){
 for(unsigned i=0;i<64;i++){
  d[128+i]=integer_lane::aPattern(i);
  d[192+i]=integer_lane::bPattern(i);
  d[256+i]=dot_research::seed(i);
  if(id==247||id==248)d[128+i]=bfInput(i);
  if(id==249||id==250){
   using dot_research::halfVal;
   d[128+i]=bfPair(halfVal(i),halfVal(i*3+1));
   d[192+i]=bfPair(halfVal(i*5+2),halfVal(i*2+3));
   d[256+i]=dot_research::floatBits(halfVal(i*4+5));
  }
  d[320+i]=d[384+i]=0xffffffffu;
 }
}
inline uint32_t expected(const uint32_t* d,int id,unsigned i){
 if(id<=246)return uint32_t(dot8(d[128+i],d[192+i],kind(id)))+d[256+i];
 if(id==247)return bfRne(d[128+i]);
 if(id==248)return bfRtz(d[128+i]);
 if(id==249||id==250){
  using dot_research::halfVal;
  return dot_research::floatBits(halfVal(i)*halfVal(i*5+2)+halfVal(i*3+1)*halfVal(i*2+3)+halfVal(i*4+5));
 }
 if(id==251||id==252||id>=259){
  uint32_t r=0;for(unsigned k=0;k<4;k++)r+=uint32_t(dot8(d[128+(i/8)*4+k],d[192+(i%8)*4+k],kind(id)));
  return r;
 }
 unsigned l=d[320+i],s=d[384+i],target=l;
 if(id>=253&&id<=256)target=l^(1u<<((id==253)?0u:(id==254)?3u:(id==255)?4u:5u));
 if(id==257)target=(l&~3u)|2u;
 if(id==258)target=l^3u;
 for(unsigned j=0;j<64;j++)if(d[320+j]==target&&d[384+j]==s)return d[128+j];
 return 0xffffffffu;
}
inline unsigned mapErrors(const uint32_t* d,unsigned wave){
 if(wave!=32&&wave!=64)return 64;
 bool seen[64]={};unsigned bad=0;
 for(unsigned i=0;i<64;i++){
  unsigned l=d[320+i],s=d[384+i];
  if(l>=wave||s>=64/wave){bad++;continue;}
  unsigned idx=s*wave+l;if(seen[idx])bad++;seen[idx]=true;
 }
 return bad;
}
inline void report(std::ostream& o,const uint32_t* d,int id,unsigned wave){
 unsigned bad=0,wbad=0,distinct=0;
 o<<"LP_ROWS|lane_local|a|b|acc|gpu|expected|wave|subgroup_lane|subgroup_id\n";
 for(unsigned i=0;i<64;i++){
  auto e=expected(d,id,i),v=d[i];
  bad+=v!=e&&!((id==249||id==250)&&(v&0x7fffffffu)==0&&(e&0x7fffffffu)==0);
  wbad+=d[64+i]!=wave;
  if(id==247||id==248)distinct+=bfRne(d[128+i])!=bfRtz(d[128+i]);
  o<<"LP_ROW|"<<i<<std::hex<<"|"<<d[128+i]<<"|"<<d[192+i]<<"|"<<d[256+i]<<"|"<<v<<"|"<<e<<std::dec<<"|"<<d[64+i]<<"|"<<d[320+i]<<"|"<<d[384+i]<<"\n";
 }
 unsigned mbad=lane(id)?mapErrors(d,wave):0;
 o<<"LP_SUMMARY|id="<<id<<"|checked=64|mismatch="<<bad<<"|wave_mismatch="<<wbad<<"|mapping_errors="<<mbad<<"|bf_round_distinct="<<distinct<<"\n";
 o<<((bad||wbad||mbad)?"FAIL":"PASS")<<" low-precision exact reference\n";
}
}
