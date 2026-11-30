// SPDX-License-Identifier: MIT
#include "../app/src/main/cpp/npu_reference.h"
#include <cassert>
#include <iostream>
using namespace npu_lab;
int main() {
    assert(halfBits(1.0f)==0x3c00 && halfBits(-0.5f)==0xb800);
    size_t values=0;
    for (bool half: {false,true}) for(unsigned channels: {8u,12u}) {
        Shape s{7,5,channels,half};
        Guarded input(s.width*s.height*3*(half?2:4)), output(s.width*s.height*channels*(half?2:4));
        for(unsigned seed: {1u,2u,8u,101u}) {
            std::vector<float> x(s.width*s.height*3), weights(channels*27), ref(s.width*s.height*channels);
            for(size_t i=0;i<x.size();++i) { x[i]=float(inputInteger(i,seed))/16;store(input.data(),i,half,x[i]); }
            for(unsigned o=0;o<channels;++o)for(unsigned ky=0;ky<3;++ky)for(unsigned kx=0;kx<3;++kx)for(unsigned c=0;c<3;++c)
                weights[((o*3+ky)*3+kx)*3+c]=float(weightInteger(o,ky,kx,c))/8;
            uint64_t before=hash(input.data(),input.bytes());
            output.poison(half); assert(!validate(input,before,output,ref,half).pass());
            for(unsigned y=0;y<s.height;++y)for(unsigned z=0;z<s.width;++z)for(unsigned o=0;o<channels;++o) {
                double dense=(int(o%5)-2)/8.0;
                for(int ky=-1;ky<=1;++ky)for(int kx=-1;kx<=1;++kx) {
                    int iy=int(y)+ky,ix=int(z)+kx;
                    if(iy<0||ix<0||iy>=int(s.height)||ix>=int(s.width))continue;
                    for(unsigned c=0;c<3;++c)dense+=double(x[(iy*s.width+ix)*3+c])*weights[((o*3+ky+1)*3+kx+1)*3+c];
                }
                size_t i=(y*s.width+z)*channels+o;
                ref[i]=float(dense);assert(expected(s,y,z,o,seed)==ref[i]);
                assert(halfValue(halfBits(ref[i]))==ref[i]);
                store(output.data(),i,half,ref[i]);++values;
            }
            assert(validate(input,before,output,ref,half).pass());
            store(output.data(),1,half,ref[1]+1);assert(!validate(input,before,output,ref,half).pass());store(output.data(),1,half,ref[1]);
            store(input.data(),0,half,2);assert(!validate(input,before,output,ref,half).pass());store(input.data(),0,half,x[0]);
            assert(validate(input,before,output,ref,half).pass());
            auto* bytes=static_cast<uint8_t*>(output.data());bytes[-1]^=1;assert(!validate(input,before,output,ref,half).pass());bytes[-1]^=1;
            bytes[output.bytes()]^=1;assert(!validate(input,before,output,ref,half).pass());bytes[output.bytes()]^=1;
        }
    }
    assert(inputInteger(0,1)!=inputInteger(0,2));
    std::cout<<"PASS NPU dense convolution oracle: "<<values<<" values, FP16/FP32, 8/12 channels, borders, varying inputs; NaN/corruption/guards/input mutation rejected. Not NNAPI hardware validation.\n";
}
