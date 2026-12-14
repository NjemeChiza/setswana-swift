#pragma once
// A41 PCM frontend extended to the full 30 s selected-review range.
// Requires IEC 559 binary32/binary64, little-endian, no fast math or FP contraction.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace a41 {
class Frontend {
    static_assert(std::numeric_limits<float>::is_iec559 && sizeof(float)==4,"binary32");
    static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double)==8,"binary64");
    struct Complex { double r, i; };
    struct Weight { unsigned bin; float factor; };
    std::vector<Complex> twiddle;
    std::vector<float> hann, scratch;
    std::vector<uint16_t> q16;
    std::array<std::vector<Weight>,128> filters;
    bool ready=false;

    template<typename T> static bool read(FILE* f, T* data, size_t n) {
        return std::fread(data,sizeof(T),n,f)==n;
    }
    static float sample(float x){ return x; }
    static float sample(int16_t x){ return x*(1.f/32768.f); }
    // DIT Cooley-Tukey, radix 4/5. Float window products match the host path.
    template<int N> void fft(Complex* out, const float *x) const {
        constexpr int stride=400/N;
        constexpr int R=N%4==0?4:5;
        constexpr int M=N/R;
        if constexpr(N==1){
            out[0]={x[0],0};
        }else{
            for(int j=0;j<R;++j)fft<M>(out+j*M,x+j*stride);
            for(int k=0;k<M;++k){
                Complex buf[R];
                for(int a=0;a<R;++a){
                    Complex sum=out[k];
                    for(int j=1;j<R;++j){
                        const Complex z=out[k+j*M];
                        const Complex w=twiddle[(j*(k+M*a)*stride)%400];
                        sum.r+=z.r*w.r-z.i*w.i;
                        sum.i+=z.r*w.i+z.i*w.r;
                    }
                    buf[a]=sum;
                }
                for(int j=0;j<R;++j)out[k+j*M]=buf[j];
            }
        }
    }
    bool load_data(FILE* f){
        uint32_t h[6]={};
        if(!read(f,h,6) || h[0]!=0x314d3141u || h[1]!=16000 || h[2]!=400 ||
            h[3]!=160 || h[4]!=128 || h[5]!=3000)return false;
        hann.resize(400);
        twiddle.resize(400);
        q16.resize(65536);
        scratch.resize(elements);
        if(!read(f,hann.data(),400) || !read(f,twiddle.data(),400) ||
           !read(f,q16.data(),65536))return false;
        for(auto& row:filters){
            row.clear();
            float weights[201];
            if(!read(f,weights,201))return false;
            for(int j=0;j<201;++j){
                if(!std::isfinite(weights[j]) || weights[j]<0.f)return false;
                if(weights[j]>0.f) row.push_back({unsigned(j),weights[j]});
            }
            if(row.empty())return false;
        }
        return std::fgetc(f)==EOF && !std::ferror(f);
    }
    template<typename T> bool process(const T* pcm,size_t n,uint16_t* out,float* fft_debug,
                                    float* mag_debug,float* mel_debug,float* norm_debug) {
        if(!ready || !out || !pcm || n==0 || n>max_samples)return false;
        if constexpr(sizeof(T)==sizeof(float)){
            for(size_t j=0;j<n;++j)if(!std::isfinite(pcm[j]))return false;
        }
        // The host pads the causal slice to 480000 samples BEFORE reflection.
        // The encoder consumes bins 0..2999. Discard the extra centered STFT
        // frame and reflect the final 40 samples only at the padded right edge.
        const unsigned frames=std::min(3000u,unsigned((n+200+159)/160));
        float top=-10.f;
        for(unsigned t=0;t<frames;++t){
            float x[400],mag[201];
            for(int j=0;j<400;++j){
                int p=160*int(t)+j-200;
                size_t idx=size_t(p<0?-p:p);
                if(idx>=max_samples)idx=2*max_samples-2-idx;
                x[j]=idx<n?sample(pcm[idx])*hann[j]:0.f;
            }
            Complex z[400];
            fft<400>(z,x);
            for(unsigned j=0;j<=200;++j){
                // Match complex64 -> abs -> square, with rounding at each step.
                float a=static_cast<float>(z[j].r);
                float b=static_cast<float>(z[j].i);
                float amplitude=static_cast<float>(std::sqrt(double(a)*a+double(b)*b));
                mag[j]=amplitude*amplitude;
                if(fft_debug){
                    fft_debug[(t*201+j)*2]=a;
                    fft_debug[(t*201+j)*2+1]=b;
                }
                if(mag_debug)mag_debug[t*201+j]=mag[j];
            }
            for(unsigned m=0;m<128;++m){
                float energy=0;
                for(auto w:filters[m])energy=std::fma(mag[w.bin],w.factor,energy);
                if(mel_debug)mel_debug[t*128+m]=energy;
                float value=static_cast<float>(std::log10(std::max(1e-10,double(energy))));
                if(!std::isfinite(value))return false;
                scratch[m*3000+t]=value;
                top=std::max(top,value);
            }
        }
        float floor=top-8.f;
        float silence=(std::max(floor,-10.f)+4.f)*0.25f;
        uint16_t silent_code=q16[half_bits(silence)];
        for(size_t m=0;m<128;++m){
            size_t base=m*3000;
            for(size_t t=0;t<frames;++t){
                float value=(std::max(scratch[base+t],floor)+4.f)*0.25f;
                if(norm_debug)norm_debug[base+t]=value;
                out[base+t]=q16[half_bits(value)];
            }
            std::fill(out+base+frames,out+base+3000,silent_code);
            if(norm_debug)std::fill(norm_debug+base+frames,norm_debug+base+3000,silence);
        }
        return true;
    }

public:
    static constexpr size_t elements=128*3000;
    static constexpr size_t max_samples=480000;
    static uint16_t half_bits(float x){
        uint32_t word;
        std::memcpy(&word,&x,sizeof(word));
        unsigned sign=(word>>16)&32768u;
        int e=int((word>>23)&255u);
        unsigned frac=word&8388607u;
        if(e<102)return uint16_t(sign);
        if(e>142)return uint16_t(sign|0x7c00u|((e==255 && frac)?0x0200u:0u));
        unsigned mag=(e<113)?(frac|8388608u):((unsigned(e-112)<<23)|frac);
        unsigned shift=(e<113)?unsigned(126-e):13u;
        unsigned rounded=(mag+((1u<<(shift-1))-1u)+((mag>>shift)&1u))>>shift;
        return uint16_t(sign|rounded);
    }
    bool load(const char *path){
        ready=false;
        if(!path)return false;
        FILE* f=std::fopen(path,"rb");
        if(!f)return false;
        ready=load_data(f);
        std::fclose(f);
        return ready;
    }
    bool encode(const float* pcm,size_t n,uint16_t* out){
        return process(pcm,n,out,nullptr,nullptr,nullptr,nullptr);
    }
    bool encode(const int16_t* pcm,size_t n,uint16_t* out){
        return process(pcm,n,out,nullptr,nullptr,nullptr,nullptr);
    }
    // Debug arrays are caller-owned. Only filled for active frames, except norm
    // [128,3000]. The remaining arrays are [frames,201,2], [frames,201], [frames,128].
    bool debug(const float* pcm,size_t n,uint16_t* out,float* fft_out,float* mag,float* mel,float* norm){
        return process(pcm,n,out,fft_out,mag,mel,norm);
    }
};
} // namespace a41
