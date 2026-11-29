#pragma once
#include <cstdint>
#include <ostream>
namespace integer_lane {
constexpr int FIRST=207, END=225;
constexpr bool dot(int id){return id>=207&&id<=210;}
constexpr bool narrow16(int id){return id==209||id==210||id==224;}
constexpr bool narrow8(int id){return id==223;}
constexpr bool shuffle(int id){return id==216||id==219||id==221;}
constexpr bool relative(int id){return id==215;}
constexpr bool ballot(int id){return id==218;}
constexpr uint32_t aPattern(unsigned i){
 constexpr uint32_t a[]={0x807fff01u,0x7fff8000u,0x00ff01feu,0xffffffffu,0x80008000u,0x1234fedcu,0x01020304u,0x00000000u};
 return a[i%8]^(i/8*0x01010101u);
}
constexpr uint32_t bPattern(unsigned i){
 constexpr uint32_t b[]={0x7f8001ffu,0x80007fffu,0xff0100feu,0xffffffffu,0x80008000u,0x21abcdefu,0x04030201u,0x10203040u};
 return b[i%8]^(i/8*0x00010001u);
}
constexpr int64_t component(uint32_t a,unsigned bits,unsigned j,bool sign){
 uint32_t v=(a>>(bits*j))&((1u<<bits)-1u);
 return sign&&(v&(1u<<(bits-1)))?int64_t(v)-(1ll<<bits):int64_t(v);
}
constexpr uint32_t dotRef(uint32_t a,uint32_t b,unsigned bits,bool sign){
 int64_t sum=0;
 for(unsigned j=0;j<32/bits;j++)sum+=component(a,bits,j,sign)*component(b,bits,j,sign);
 return uint32_t(sum);
}
constexpr uint32_t packedRef(uint32_t a,uint32_t b,unsigned bits){
 uint32_t out=0,mask=(1u<<bits)-1u;
 for(unsigned j=0;j<32/bits;j++){
  uint32_t x=(a>>(j*bits))&mask,y=(b>>(j*bits))&mask;
  out|=((x*y+x)&mask)<<(j*bits);
 }
 return out;
}
inline void initialize(uint32_t* d,int id){
 for(unsigned i=0;i<64;i++){
  d[128+i]=aPattern(i);d[192+i]=bPattern(i);
  if(id>=219&&id<=221){d[128+i]=1+(i*3+1)%13;d[192+i]=1+(i*7+2)%11;}
 }
}
inline uint32_t expected(const uint32_t* d,int id,unsigned i,unsigned wave){
 uint32_t a=d[128+i],b=d[192+i];
 unsigned lane=i%wave,base=i-lane;
 if(id<=214){unsigned k=(id-207)%4;return dotRef(a,b,k>=2?16:8,k%2==0);}
 if(id==215)return d[128+base+(lane^7u)];
 if(id==216)return d[128+base+(lane*5+3)%wave];
 if(id==217)return d[128+(63-i)];
 if(id==218)return d[128+base];
 if(id==219){unsigned cell=lane%16,row=cell/4,col=cell%4;uint32_t acc=0;for(unsigned k=0;k<4;k++)acc+=d[128+base+row*4+k]*d[192+base+k*4+col];return acc;}
 if(id==220){unsigned row=i/8,col=i%8;uint32_t acc=0;for(unsigned k=0;k<8;k++)acc+=d[128+row*8+k]*d[192+k*8+col];return acc;}
 if(id==221){unsigned row=i/8,col=i%8;uint32_t acc=0;for(unsigned k=0;k<4;k++)acc+=d[128+row*4+k]*d[192+k*8+col];return acc;}
 if(id==222)return (d[128]*7u+3u)^a;
 if(id==223||id==224)return packedRef(a,b,id==223?8:16);
 return 0;
}
inline void results(std::ostream& o,const uint32_t* d,int id,unsigned wave){
 unsigned mismatch=0,wbad=0;
 o<<"IL_ROWS|lane|input_a|input_b|gpu|expected|wave\n";
 for(unsigned i=0;i<64;i++){
  uint32_t e=expected(d,id,i,wave);
  mismatch+=d[i]!=e;wbad+=d[64+i]!=wave;
  o<<"IL_ROW|"<<i<<std::hex<<"|"<<d[128+i]<<"|"<<d[192+i]<<"|"<<d[i]<<"|"<<e<<std::dec<<"|"<<d[64+i]<<"\n";
 }
 o<<"IL_SUMMARY|id="<<id<<"|mismatch="<<mismatch<<"|wave_mismatch="<<wbad<<"|checked=64\n";
 o<<((mismatch||wbad)?"FAIL":"PASS")<<" integer/lane exact result\n";
}
}
