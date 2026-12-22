#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>
#include "RabbitLive.h"
#include "RabbitFuse.h"

// Native live Cloud and Passage from Rabbit Hole 0.5. One FFT packs both
// channels. Conjugate phase rotations keep the stereo image linked.
namespace rabbit {
using C = std::complex<float>;
constexpr int N=4096, mask=N-1, hop=N/4;
constexpr float tau=6.28318530718f;
struct Plan {
    FusePlan fuse;
    std::unique_ptr<Score> score=std::make_unique<Score>();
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
    std::atomic<int> boost{0}; // dB
    // travel, variation, model east, model north, gravity, trim
    std::atomic<float> val[15]{{0.f},{.5f},{0.f},{1.f},{1.f},{1.f},{.375f},{.25f},{1.f},{1.f}};
    std::atomic<float> shown[15]{};
    std::atomic<int> path{0};
    std::atomic<int> pattern{0};
    std::atomic<const Bank*> frozen{nullptr};
    std::string asset;
    std::atomic<float> phase{0};
    std::atomic<float> scope[64]{};
    // Packed frequency and amplitude pairs for the optional partial display.
    std::atomic<uint32_t> partial[Fuse::voices]{};
    std::atomic<bool> tour{false};
    std::atomic<double> start{-1};
};
struct Voice {
    Stream stream;
    Fuse fusion;
    float travel=0,trim=0,makeup=1,goalGain=1,gainStep=0;
    int rampLeft=0;
    void setBoost(int db,double rate,bool fresh){
        float target=std::pow(10.f,.05f*std::clamp(db,0,42));
        if(fresh){makeup=goalGain=target;rampLeft=0;return;}
        if(target==goalGain)return;
        goalGain=target;
        rampLeft=std::max(1,int(.03*rate));
        gainStep=(goalGain-makeup)/rampLeft;
    }
    // Only the lane output gets makeup. Branching must not compound the boost.
    float outputSample(float x)const{
        if(makeup==1)return x;
        return x+(limit(x*makeup)-x)*std::min(1.f,(makeup-1.f)*10.f);
    }
    void rampBoost(){
        if(rampLeft>0)makeup=--rampLeft?makeup+gainStep:goalGain;
    }
    bool legacy=false;
    C input[N]{},output[N]{},frame[N]{};
    float energy[N/2]{},v[6]{},filters[2][6]{},env[4]{};
    int ptr=0,age=0,last=-1;
    float fade=0;
    uint32_t seed=95;
    // (R7) One sample that is no number stayed in the smoothed energies for good: the lane was silent until its source
    // was picked again. Nothing but a finite, sensible sample is let in.
    static float sane(float x){return std::abs(x)<64.f?x:0.f;}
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
            auto rot=(legacy?plan.roots[seed>>20]:std::conj(plan.roots[seed>>20]))*std::min(50.f,std::sqrt(energy[i]/(power+1.e-12f)));
            // Different spectral openings on either side of the centre line.
            rot*=1.f+(variant-.5f)*1.3f*plan.roots[(i*31)&mask].real();
            frame[i]*=rot;frame[j]*=std::conj(rot);
        }
        plan.transform(frame,true);
        for(int i=0;i<N;i++)output[(ptr+i)&mask]+=frame[i]*(plan.window[i]*(1.24f/N));
        if(age<5)++age;
    }
    // Live and frozen paths share SF transport and the standalone Passage stage.
    void play(const Plan& plan,const Profile* profiles,Control& ctl,int lane,int src,
              const float* left,const float* right,float* L,float* R,int n,double rate,double beat,double beats,
              double bpm,const float* mod){
        float t[10];
        for(int j=0;j<10;j++)t[j]=std::clamp(ctl.val[j].load()+mod[j],0.f,1.f);
        int pattern=ctl.pattern.load();
        bool old=pattern==5;
        if(old!=legacy){last=-1;legacy=old;}
        if(old){process(plan,profiles,ctl,lane,src,left,right,L,R,n,rate,beat,beats);return;}
        setBoost(ctl.boost.load(),rate,last!=src);
        if(last!=src){
            // (R7) Each lane's frames fall on their own samples, as the first process had them: three live lanes then
            // never do their two 4096-point transforms in the same block. The seed stays the one R5 gave every lane.
            reset(src,0);ptr=(lane*251)%hop;stream.reset();travel=trim=0;ctl.start=-1;
        }
        if(ctl.tour.load()){
            if(ctl.start.load()<0 || beat<ctl.start.load())ctl.start=std::max(beat,0.);
            float bar=float((beat-ctl.start.load())/4);
            auto ramp=[](float a){a=std::clamp(a,0.f,1.f);return a*a*(3-2*a);};
            t[0]=.5f*(ramp((bar-2)/4)+ramp((bar-8)/4));
            if(bar>=16){ctl.val[0]=1;ctl.tour=false;}
        }
        for(int j=0;j<10;j++)ctl.shown[j]=t[j];
        auto* bank=ctl.frozen.load();
        stream.target(bank?bank->weights(t[6],t[7],t[8],t[9],t[0]*2):point(t[6],t[7],0,t[9]*(1.f-fusion.wet)),bank,rate);
        int frames=int(std::round(rate*960/std::max(1.,bpm)));
        float c[3];for(int j=0;j<3;j++)c[j]=1.f-std::pow(1.f-(j==0?.019f:j==1?.079f:.322f),48000.f/float(rate));
        float wt[4],mem=0;
        for(int p=0;p<4;p++){
            wt[p]=(p&1?t[2]:1-t[2])*(p&2?1-t[3]:t[3]);
            mem+=wt[p]*profiles[p].memory.load();
        }
        float peak=0;
        for(int i=0;i<n;i++){
            double phase=(beat+beats*i/n)/16;phase-=std::floor(phase);
            Stereo raw(sane(left[i]),sane(right[i])),z=stream.tick(raw,phase,frames);
            travel+=(2*t[0]-travel)*(.003f*48000.f/float(rate));
            if(!bank){
                auto air=output[ptr];input[ptr]=z;output[ptr]={};ptr=(ptr+1)&mask;
                if(!(ptr&(hop-1)))cloud(plan,pattern==4?mem:1.f,.5f);
                float angle=std::min(1.f,travel)*tau*.25f;
                z=z*std::cos(angle)+air*std::sin(angle);
            }
            float m=std::clamp(travel-1,0.f,1.f)*t[4];
            float levelsNow[4]{};
            if(m>0){
                int k=int(phase*16384);float f=float(phase*16384-k);
                for(int p=0;p<5;p++){
                    float w=stream.pat[p]+=.0015f*((pattern==p?1.f:0.f)-stream.pat[p]);
                    if(w<1e-6f)continue;
                    for(int b=0;b<4;b++){
                        if(p<4)levelsNow[b]+=w*((1-f)*plan.score->env[p][k][b]+f*plan.score->env[p][(k+1)&16383][b]);
                        else{
                            float a=0;
                            if(!(i&15)){
                                for(int d=0;d<7;d++){
                                    float amp=0;
                                    for(int j=0;j<4;j++)amp+=wt[j]*profiles[j].steps[b*64+((k/256+64-d)&63)].load();
                                    float x=float(phase*64-k/256+d);
                                    a=std::max(a,amp*(1-std::exp(-x/(b==0?.03f:b==1?.012f:b==2?.062f:.009f)))*std::exp(-x/(b==0?.72f:b==1?.34f:b==2?.47f:.16f)));
                                }
                                env[b]=a;
                            }
                            levelsNow[b]+=w*env[b];
                        }
                    }
                }
            }else for(int p=0;p<5;p++)stream.pat[p]=float(p==pattern);
            float bass=levelsNow[0],snap=levelsNow[1],mid=levelsNow[2],top=levelsNow[3],hi=m*(2-m);
            float gainsNow[]={1+m*m*(bass*2.8f-.985f),1+m*(mid*2.05f+snap*1.2f-.97f),
                1+hi*(snap*2.28f+mid*.78f-.985f),1+hi*(top*3.1f+snap*.41f-.99f)};
            Stereo out{};
            for(int ch=0;ch<2;ch++){
                float y=ch?z.imag():z.real(),prev=0,sum=0;
                auto& f=filters[ch];
                for(int b=0;b<4;b++){
                    float low=y;
                    if(b<3){f[b]+=c[b]*(y-f[b]);f[b+3]+=c[b]*(f[b]-f[b+3]);low=f[b+3];}
                    sum+=(low-prev)*gainsNow[b];prev=low;
                }
                if(ch)out.imag(sum);else out.real(sum);
            }
            stream.low[stream.lp]={filters[0][3],filters[1][3]};
            float frac=float(phase*64-int(phase*64)),fall=1/(1+frac*10);
            float delay=490*fall*float(rate/48000.);
            int at=(stream.lp-int(delay))&4095;
            out+=(stream.low[at]+(stream.low[(at-1)&4095]-stream.low[at])*(delay-int(delay)))*
                (m*m*bass*fall*1.65f*std::min({1.f,frac*48,(1-frac)*10}));
            stream.lp=(stream.lp+1)&4095;
            trim+=.003f*(t[5]-trim);
            out*=1+.73f*m;
            out={limit(out.real()),limit(out.imag())};
            if(bank && beats<=0)out={};
            rampBoost();
            L[i]=outputSample(out.real()*trim);R[i]=outputSample(out.imag()*trim);
            peak=std::max(peak,std::abs(L[i]));
            if(beats>0)stream.tape.put(raw,out);
        }
        stream.tape.count.store(stream.tape.head);
        double ph=beat/16-std::floor(beat/16);
        ctl.phase=float(ph);
        auto& meter=ctl.scope[int(ph*64)&63];meter=std::max(peak,meter.load()*.97f);
    }
    void process(const Plan& plan,const Profile* profiles,const Control& ctl,int lane,int src,
                 const float* left,const float* right,float* L,float* R,int n,double rate,double beat,double beats){
        float goal[6];
        for(int i=0;i<6;i++)goal[i]=ctl.val[i].load(std::memory_order_relaxed);
        setBoost(ctl.boost.load(),rate,src!=last);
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
            rampBoost();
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
            C dry(sane(left[i]),sane(right[i])),air=output[ptr];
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
                (ch?R:L)[i]=outputSample(std::clamp(sample,-1.f,1.f));
            }
        }
    }
    float gain[2][4]{};
};
}
