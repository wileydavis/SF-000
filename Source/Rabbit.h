#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>

// Native live Cloud and Passage from Rabbit Hole 0.5. One FFT packs both
// channels. Conjugate phase rotations keep the stereo image linked.
namespace rabbit {
using C = std::complex<float>;
constexpr int N=4096, mask=N-1, hop=N/4;
constexpr float tau=6.28318530718f;
struct Plan {
    std::array<C,N> roots;
    std::array<int,N> reverse{};
    float window[N];
    Plan(){
        for(int i=0;i<N;++i){
            roots[i]=std::polar(1.f,-tau*i/N);
            window[i]=.5f-.5f*roots[i].real();
            reverse[i]=(reverse[i/2]>>1)|((i&1)*(N/2));
        }
    }
    void transform(C* a,bool inverse) const {
        for(int i=0;i<N;i++) if(reverse[i]>i) std::swap(a[i],a[reverse[i]]);
        for(int h=1;h<N;h*=2)
            for(int i=0;i<N;i+=2*h)
                for(int j=0;j<h;j++){
                    auto w=roots[j*(N/(2*h))];
                    C t=a[i+j+h]*(inverse?std::conj(w):w);
                    a[i+j+h]=a[i+j]-t;
                    a[i+j]+=t;
                }
    }
};
struct Profile {
    std::atomic<float> steps[256], memory{1};
    Profile(){
        for(auto& v:steps)v.store(0);
    }
    void preset(int p){
        memory=p==0?1.f:p==1?.35f:p==2?.65f:.12f;
        for(int b=0;b<4;b++)for(int i=0;i<64;i++){
            int k=i%16;
            bool on=b==0?k%4==0:b==1?k%8==4:b==2?k%4==2:k%2==1;
            if(p==1)on=((i*5+b*3)%16)<(2+b);
            if(p==2)on=(i+3*b)%7==0;
            if(p==3)on=i%(b==3?2:4)==(b%2);
            steps[64*b+i]=on?.86f:0.f;
        }
    }
};
struct Control {
    std::atomic<int> source{-1};
    std::atomic<bool> gate{false};
    // travel, variation, model east, model north, gravity, trim
    std::atomic<float> val[6]{{.50f},{.5f},{0.f},{1.f},{1.f},{.65f}};
};
struct Voice {
    C input[N]{},output[N]{},frame[N]{};
    float energy[N/2]{},v[6]{},filters[2][6]{},env[4]{};
    int ptr=0,age=0,last=-1;
    float fade=0;
    uint32_t seed=95;
    void reset(int src,int lane){
        std::fill_n(input,N,C{}); std::fill_n(output,N,C{});
        std::fill_n(energy,N/2,0.f);
        for(auto& row:filters)std::fill_n(row,6,0.f);
        for(auto& row:gain)std::fill_n(row,4,0.f);
        std::fill_n(env,4,0.f);
        ptr=(lane*251)%hop;age=0;last=src;fade=0;seed=95+lane;
    }
    void cloud(const Plan& plan,float memory,float variant){
        for(int i=0;i<N;i++)frame[i]=input[(ptr+i)&mask]*plan.window[i];
        plan.transform(frame,false);
        frame[0]=frame[N/2]=C{};
        for(int i=1;i<N/2;i++){
            int j=N-i;
            float power=std::norm(frame[i])+std::norm(frame[j]);
            energy[i]+=(power-energy[i])*(age<5?.28f:.24f-.169f*memory);
            seed=seed*1664525u+1013904223u;
            auto rot=plan.roots[seed>>20]*std::min(50.f,std::sqrt(energy[i]/(power+1.e-12f)));
            // Different spectral openings on either side of the centre line.
            rot*=1.f+(variant-.5f)*1.3f*plan.roots[(i*31)&mask].real();
            frame[i]*=rot;frame[j]*=std::conj(rot);
        }
        plan.transform(frame,true);
        for(int i=0;i<N;i++)output[(ptr+i)&mask]+=frame[i]*(plan.window[i]*(1.24f/N));
        if(age<5)++age;
    }
    void process(const Plan& plan,const Profile* profiles,const Control& ctl,int lane,int src,
                 const float* left,const float* right,float* L,float* R,int n,double rate,double beat,double beats){
        float goal[6];
        for(int i=0;i<6;i++)goal[i]=ctl.val[i].load(std::memory_order_relaxed);
        if(src!=last){
            reset(src,lane);
            std::copy_n(goal,6,v);
        }
        float speed=1.f-std::exp(-70.f/float(rate));
        float c[3];
        for(int j=0;j<3;j++)c[j]=1.f-std::pow(1.f-(j==0?.019f:j==1?.079f:.322f),48000.f/float(rate));
        float weights[4]{},memory=0;
        for(int i=0;i<n;i++){
            for(int j=0;j<6;j++)v[j]+=speed*(goal[j]-v[j]);
            if(!(i&31)){
                memory=0;
                for(int p=0;p<4;p++){
                    weights[p]=(p&1?v[2]:1-v[2])*(p&2?1-v[3]:v[3]);
                    memory+=weights[p]*profiles[p].memory.load(std::memory_order_relaxed);
                }
                // Four bars in SF's own PPQ domain. Blend the profiles before
                // synthesis, with an independent rhythm per frequency band.
                double step=(beat+beats*i/n)*4.;
                step-=64.*std::floor(step/64.);
                int k=int(step);
                float frac=float(step-k);
                for(int b=0;b<4;b++){
                    float target=0;
                    int shift=int(std::round((v[1]-.5f)*float(2*b+2)));
                    for(int t=0;t<6;t++){
                        float a=0;
                        for(int p=0;p<4;p++)
                            a+=weights[p]*profiles[p].steps[b*64+((k+64+shift-t)&63)].load(std::memory_order_relaxed);
                        float x=t+frac,decay=b==0?.72f:b==1?.34f:b==2?.47f:.16f;
                        target=std::max(target,a*(1-std::exp(-x/.025f))*std::exp(-x/decay));
                    }
                    env[b]=target;
                }
            }
            C dry(left[i],right[i]),air=output[ptr];
            input[ptr]=dry;output[ptr]={};ptr=(ptr+1)&mask;
            if(!(ptr&(hop-1)))cloud(plan,memory,v[1]);
            float x=std::min(1.f,2*v[0]),m=std::max(0.f,2*v[0]-1)*v[4];
            C z=dry*std::cos(x*tau*.25f)+air*std::sin(x*tau*.25f);
            fade=std::min(1.f,fade+100.f/float(rate));
            for(int ch=0;ch<2;ch++){
                float y=ch?z.imag():z.real(),prev=0,sum=0;
                auto& f=filters[ch];
                for(int b=0;b<4;b++){
                    float low=y;
                    if(b<3){
                        f[b]+=c[b]*(y-f[b]);f[b+3]+=c[b]*(f[b]-f[b+3]);low=f[b+3];
                    }
                    gain[ch][b]+=(env[b]-gain[ch][b])*.016f;
                    float mix=b==0?m*m:b==3?m*(2-m):m;
                    sum+=(low-prev)*(1+mix*(2.8f*gain[ch][b]-.98f));
                    prev=low;
                }
                float sample=sum*fade*v[5]*(1+.45f*m);
                (ch?R:L)[i]=std::clamp(sample,-1.f,1.f);
            }
        }
    }
    float gain[2][4]{};
};
}
