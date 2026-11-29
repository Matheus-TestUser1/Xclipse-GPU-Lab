#pragma once
#include <cstdint>
#include <cstring>
#include <ostream>
#include "integer_lane_reference.h"
namespace dot_research {
constexpr int FIRST=225,END=241;
constexpr unsigned OUT=640,WAVE=2688,WORDS=4736;
constexpr bool bench(int id){return id>=235&&id<=238;}
constexpr bool native(int id){return (id>=225&&id<=230)||id==231||id==233||id==235||id==237;}
constexpr bool fp(int id){return id==239||id==240;}
constexpr unsigned groups(int id){return id>=237&&id<=238?32:1;}
constexpr unsigned kind(int id){return id<=230?unsigned((id-225)/2):unsigned(id==233||id==234);}
constexpr uint32_t seed(unsigned i){
 constexpr uint32_t a[]={0x7fffffffu,0x80000000u,0xffffffffu,0u,0x7fffff00u,0x80000100u,0xffffff00u,0x13579bdfu};
 return a[i%8];
}
constexpr int64_t signed32(uint32_t x){return x&0x80000000u?int64_t(x)-0x100000000ll:x;}
constexpr int64_t sum(uint32_t a,uint32_t b,unsigned k){
 int64_t x=0;
 for(unsigned j=0;j<4;j++)x+=integer_lane::component(a,8,j,k!=1)*integer_lane::component(b,8,j,k==0);
 return x;
}
constexpr uint32_t accum(uint32_t a,uint32_t b,uint32_t c,unsigned k,bool sat){
 int64_t r=sum(a,b,k)+(k==1?int64_t(c):signed32(c));
 if(sat){
  const int64_t lo=k==1?0:-2147483648ll,hi=k==1?4294967295ll:2147483647ll;
  r=r<lo?lo:r>hi?hi:r;
 }
 return uint32_t(r);
}
constexpr int halfVal(unsigned i){return int(i%7)-3;}
constexpr uint16_t halfBits(int v){return v==0?0:v==1?0x3c00:v==2?0x4000:v==3?0x4200:v==-1?0xbc00:v==-2?0xc000:0xc200;}
inline uint32_t floatBits(int v){float x=float(v);uint32_t b;std::memcpy(&b,&x,4);return b;}
inline void initialize(uint32_t* d,int id){
 for(unsigned i=0;i<64;i++){
  d[128+i]=integer_lane::aPattern(i);d[192+i]=integer_lane::bPattern(i);
  if(id<=230){
   if(i%8==0||i%8==4){d[128+i]=0x7f7f7f7fu;d[192+i]=0x7f7f7f7fu;}
   if(i%8==1||i%8==5){d[128+i]=0x80808080u;d[192+i]=0x7f7f7f7fu;}
   if(i%8==2||i%8==6){d[128+i]=0xffffffffu;d[192+i]=0xffffffffu;}
  }
  d[256+i]=seed(i);d[320+i]=128u;
  if(fp(id)){
   d[128+i]=uint32_t(halfBits(halfVal(i)))|(uint32_t(halfBits(halfVal(i*3+1)))<<16);
   d[192+i]=uint32_t(halfBits(halfVal(i*5+2)))|(uint32_t(halfBits(halfVal(i*2+3)))<<16);
  }
 }
}
inline uint32_t expected(const uint32_t* d,int id,unsigned i){
 if(id<=230)return accum(d[128+i],d[192+i],d[256+i],kind(id),id%2==0);
 if(id<=234){uint32_t r=0;for(unsigned k=0;k<4;k++)r+=uint32_t(sum(d[128+(i/8)*4+k],d[192+(i%8)*4+k],kind(id)));return r;}
 if(bench(id)){uint32_t r=d[256+i];for(unsigned j=0;j<d[320+i]&&j<128;j++)r+=uint32_t(sum(d[128+i]^j,d[192+i],0));return r;}
 return floatBits(halfVal(i)*halfVal(i*5+2)+halfVal(i*3+1)*halfVal(i*2+3));
}
inline bool same(uint32_t a,uint32_t b,int id){return a==b||(fp(id)&&(a&0x7fffffffu)==0&&(b&0x7fffffffu)==0);}
inline unsigned check(const uint32_t* d,int id,unsigned wave){
 unsigned bad=0;
 if(bench(id)){for(unsigned i=0;i<groups(id)*64;i++)bad+=!same(d[OUT+i],expected(d,id,i%64),id)||d[WAVE+i]!=wave;}
 else for(unsigned i=0;i<64;i++)bad+=!same(d[i],expected(d,id,i),id)||d[64+i]!=wave;
 return bad;
}
inline void report(std::ostream& o,const uint32_t* d,int id,unsigned wave){
 o<<"DOT_ROWS|lane|a|b|seed|gpu|expected|wave\n";
 for(unsigned i=0;i<64;i++)o<<"DOT_ROW|"<<i<<std::hex<<"|"<<d[128+i]<<"|"<<d[192+i]<<"|"<<d[256+i]<<"|"<<d[(bench(id)?OUT:0)+i]<<"|"<<expected(d,id,i)<<std::dec<<"|"<<d[(bench(id)?WAVE:64)+i]<<"\n";
 o<<"DOT_SUMMARY|id="<<id<<"|groups="<<groups(id)<<"|checked="<<groups(id)*64<<"|mismatch="<<check(d,id,wave)<<"\n";
}
}
