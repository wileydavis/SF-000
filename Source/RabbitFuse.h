#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <array>

// Additional live stage before Passage and the four-bar capture. All storage
// belongs to the destination. No FFT planning, locks or allocations in render.
namespace rabbit {
struct FusePlan {
    using Z=std::complex<float>;
    static constexpr int size=2048,hop=size/2;
    static constexpr float pi2=6.28318530718f;
    Z roots[size/2];
    float window[size];
    int reverse[size]{};
    FusePlan(){
        for(int i=0;i<size;i++){
            if(i<size/2)roots[i]=std::polar(1.f,-pi2*i/size);
            window[i]=.5f-.5f*std::cos(pi2*i/size);
            reverse[i]=(reverse[i/2]>>1)|((i&1)*size/2);
        }
    }
    void analyse(const Z* ring,int write,Z* frame)const{
        for(int i=0;i<size;i++)frame[reverse[i]]=ring[(i+write)&(size-1)]*window[i];
        for(int h=1;h<size;h*=2)for(int i=0;i<size;i+=2*h)for(int j=0;j<h;j++){
            auto t=roots[j*(size/(2*h))]*frame[i+j+h];
            frame[i+j+h]=frame[i+j]-t;frame[i+j]+=t;
        }
    }
};

struct Fuse {
    using Z=FusePlan::Z;
    static constexpr int N=FusePlan::size,H=FusePlan::hop,voices=24,lanes=11;
    struct Guide {
        const float *left=nullptr,*right=nullptr;
        float weight=0;
    };
    struct Params {
        float amount=0,swap=0,scatter=0,hold=0,next=0;
        float x=0,y=.5f,memory=0,mix=1;
        uint32_t seed=1;
        Guide guide[lanes];
        // Positions of the next four nominal sequencer steps, by frequency band.
        float ahead[4][4]{};
    };
    struct Peak { float logHz=0,power=0; Z left{},right{}; };
    struct Spectrum {
        Peak peaks[voices]{};
        int count=0;
        float total=0;
        void add(Peak p){
            if(count==voices&&p.power<=peaks[voices-1].power)return;
            int k=std::min(voices-1,count);
            while(k>0&&peaks[k-1].power<p.power){peaks[k]=peaks[k-1];--k;}
            peaks[k]=p;
            count=std::min(count+1,voices);
        }
    };
    struct Track {
        Z phase{1,0},rot{1,0},l{},r{},goalL{},goalR{};
        float source=0,hz=0,goalHz=0;
        bool used=false;
    };
    struct Window {
        Z data[N]{};
        int filled=0;
        Spectrum spectrum;
        void clear(){filled=0;spectrum.count=0;spectrum.total=0;}
    };
    Window carrier,donors[lanes];
    Track track[voices];
    Z frame[N]{};
    float power[H+1]{};
    int write=0;
    float wet=0;
    bool running=false,ready=false;
    static float travel(float x){
        float v=std::clamp(x*8,0.f,1.f);
        return v*v*(3-2*v);
    }
    // Estimate which registers tend to follow each other in this performance.
    // A quiet passage contributes no observations and cannot generate sound.
    float transitions[4][4]{},previous[4]{};
    void clear(int lane){
        carrier.clear();
        for(auto& a:donors)a.clear();
        for(auto& t:track)t={};
        for(auto& row:transitions)for(auto& v:row)v=0;
        for(auto& v:previous)v=0;
        write=(lane*313)&(N-1);wet=0;running=ready=false;
    }
    static float hash(uint32_t a){
        a^=a>>16;a*=0x7feb352du;a^=a>>15;a*=0x846ca68bu;a^=a>>16;
        return float(a>>8)/16777216.f;
    }
    static int band(float logHz){return logHz<7.5f?0:logHz<9.5f?1:logHz<11.5f?2:3;}
    // Recover the two real spectra from a single packed transform. This also
    // preserves hard-panned and opposite-polarity partials.
    void analyse(const FusePlan& plan,Window& w,float rate){
        auto& s=w.spectrum;
        s.count=0;s.total=0;
        plan.analyse(w.data,write,frame);
        for(int k=0;k<=H;k++)power[k]=std::norm(frame[k])+std::norm(frame[(N-k)&(N-1)]);
        float maxPower=0;
        for(int k=1;k<H;k++)maxPower=std::max(maxPower,power[k]);
        const float floor=std::max(1.e-10f,maxPower*1.e-5f);
        for(int k=1;k<H-1;k++){
            float a=power[k-1],b=power[k],c=power[k+1];
            if(b<floor||b<a||b<=c||(s.count==voices && b*8.f/(N*N)<=s.peaks[voices-1].power))continue;
            float l=std::sqrt(a),m=std::sqrt(b),r=std::sqrt(c);
            float delta=std::clamp(2*(r-l)/(l+2*m+r),-.5f,.5f);
            float hz=(k+delta)*rate/N;
            if(hz<32||hz>std::min(16000.f,.44f*rate))continue;
            const Z u=frame[k],v=std::conj(frame[N-k]);
            Z left=(u+v)*(2.f/N),right=(u-v)*Z(0,-2.f/N);
            Z base=std::norm(left)>=std::norm(right)?left:right;
            Z align=std::conj(base)/std::max(1.e-12f,std::abs(base));
            s.add({std::log2(hz),std::norm(left)+std::norm(right),left*align,right*align});
        }
        for(int k=0;k<s.count;k++)s.total+=s.peaks[k].power;
    }

    void schedule(const Params& p,float rate,double step){
        auto& src=carrier.spectrum;
        Spectrum targets;
        float guideWeight=0;
        for(int i=0;i<lanes;i++){
            auto& s=donors[i].spectrum;
            if(p.guide[i].weight<=0||s.total<1.e-10f)continue;
            float w=p.guide[i].weight;
            guideWeight+=w;
            for(int j=0;j<s.count;j++){
                Peak t=s.peaks[j];t.power*=w/(s.total+1.e-7f);targets.add(t);
            }
        }
        if(!targets.count)targets=src;
        else for(int i=0;i<targets.count;i++)targets.total+=targets.peaks[i].power;
        float now[4]{},prediction[4]{};
        for(int i=0;i<src.count;i++)now[band(src.peaks[i].logHz)]+=src.peaks[i].power/(src.total+1.e-10f);
        const float learn=1-std::exp(-H/(rate*2.5f));
        for(int a=0;a<4;a++){
            float total=0;
            for(int b=0;b<4;b++){
                float& f=transitions[a][b];
                f+=learn*(previous[a]*now[b]-f);total+=f;
            }
            for(int b=0;b<4;b++)prediction[b]+=now[a]*transitions[a][b]/(.002f+total);
            previous[a]=now[a];
        }
        for(auto& t:track){t.used=false;t.goalL=t.goalR={};}
        const float upper=std::log2(std::min(16000.f,.44f*rate));
        float total=0;
        for(int i=0;i<src.count;i++){
            auto& s=src.peaks[i];
            int index=-1;float best=100;
            for(int j=0;j<voices;j++){
                auto& t=track[j];if(t.used)continue;
                float cost=t.hz==0?.18f:std::abs(t.source-s.logHz);
                if(cost<best){index=j;best=cost;}
            }
            auto& t=track[index];t.used=true;t.source=s.logHz;
            int near=0;float dist=100;
            for(int j=0;j<targets.count;j++){
                float d=std::abs(s.logHz-targets.peaks[j].logHz)+.018f*j;
                if(d<dist){dist=d;near=j;}
            }
            const uint32_t key=p.seed+uint32_t(i)*139u;
            int rank=i%targets.count;
            int pick=int(hash(key)*targets.count);
            int choice[5]={pick,(rank+1)%targets.count,rank,near,near};
            float path[5],weight[5];
            for(int j=0;j<5;j++){
                auto& target=targets.peaks[choice[j]];
                float h=target.logHz;
                if(j==0)h+=hash(key+7)>.5f?1.f:0.f;
                if(j==1)h+=std::round(s.logHz-h);
                if(j==3)h+=.07f*std::sin(float(step)*1.5707963f+hash(key)*6.28f);
                if(j==4)h+=std::round(s.logHz-h);
                path[j]=h;weight[j]=target.power/(targets.total+1.e-10f);
            }
            float pos=4*p.y;int a=std::min(3,int(pos));float f=pos-a;
            f=f*f*(3-2*f);
            float target=path[a]+(path[a+1]-path[a])*f;
            float shape=weight[a]+(weight[a+1]-weight[a])*f;
            // Continuous travel in octaves. The centre line pairs peaks by
            // strength. Other paths exchange harmonics, fold octaves or orbit.
            float pull=p.x*(guideWeight>0?std::min(1.f,guideWeight):1.f);
            float hz=s.logHz+(target-s.logHz)*pull;
            float wander=std::sin(float(step)*.39269908f+hash(key+1)*6.2831853f);
            hz+=p.scatter*p.x*(.26f*(hash(key+2)-.5f)+.053f*wander);
            t.goalHz=std::exp2(std::clamp(hz,5.f,upper));
            if(t.hz==0){t.hz=t.goalHz;t.phase=std::polar(1.f,hash(key+5)*6.2831853f);}
            float exchange=p.swap*pull;
            float gain=std::sqrt(std::max(0.f,(1-exchange)+exchange*shape*src.total/(s.power+1.e-12f)));
            int b=band(hz);
            float future=0;
            for(int j=0;j<4;j++)future=std::max(future,p.ahead[j][b]*(1.f-.2f*j));
            gain*=1+p.next*(.95f*future+.65f*prediction[b]-.45f);
            t.goalL=s.left*gain;t.goalR=s.right*gain;
            total+=std::norm(t.goalL)+std::norm(t.goalR);
        }
        float scale=std::min(1.f,std::sqrt(src.total/(total+1.e-12f)));
        for(auto& t:track){t.goalL*=scale;t.goalR*=scale;}
    }
    // Render in place or to another pair. Read a full fresh window before
    // enabling the wet path. Spread the transforms across the hop.
    void process(const FusePlan& plan,const Params& p,const float* L,const float* R,
                 float* outL,float* outR,int n,float rate,double ppq,double beats,int lane){
        const float want=p.amount*p.mix*travel(p.x);
        if(want<=0 && wet<.00001f){
            if(running)clear(lane);
            if(L!=outL)std::copy_n(L,n,outL);
            if(R!=outR)std::copy_n(R,n,outR);
            return;
        }
        if(!running){clear(lane);running=true;}
        int ids[lanes],count=0;
        for(int i=0;i<lanes;i++){
            auto& g=p.guide[i];
            if(g.left&&g.right&&g.weight>0)ids[count++]=i;
            else if(donors[i].filled)donors[i].clear();
        }
        const float rise=1-std::exp(-1/(rate*.009f));
        const float fall=1-std::exp(-1/(rate*(.022f+p.hold*p.hold*(.4f+1.4f*p.memory))));
        const float glide=1-std::exp(-16/(rate*(.018f+.066f*p.hold)));
        auto safe=[](float x){return std::isfinite(x)?std::clamp(x,-8.f,8.f):0.f;};
        for(int k=0;k<n;k++){
            Z dry(safe(L[k]),safe(R[k]));
            carrier.data[write]=dry;
            carrier.filled=std::min(N,carrier.filled+1);
            for(int i=0;i<count;i++){
                int j=ids[i];auto& w=donors[j];auto& g=p.guide[j];
                w.data[write]={safe(g.left[k]),safe(g.right[k])};
                w.filled=std::min(N,w.filled+1);
            }
            write=(write+1)&(N-1);
            for(int i=0;i<count;i++){
                int j=ids[i];auto& w=donors[j];
                if((write&(H-1))==(j+1)*H/(lanes+1)&&w.filled==N)analyse(plan,w,rate);
            }
            if((write&(H-1))==0&&carrier.filled==N){
                analyse(plan,carrier,rate);
                double step=4*(ppq+beats*k/n);
                schedule(p,rate,step-64*std::floor(step/64));ready=true;
            }
            float l=0,r=0;
            for(auto& t:track){
                if(t.hz==0)continue;
                if(!(write&15)){
                    t.hz+=(t.goalHz-t.hz)*glide;
                    t.rot=std::polar(1.f,FusePlan::pi2*t.hz/rate);
                    if(!(write&511)){
                        t.phase/=std::max(.00001f,std::abs(t.phase));
                        if(!t.used&&std::norm(t.l)+std::norm(t.r)<1.e-14f){t={};continue;}
                    }
                }
                float speed=std::norm(t.goalL)+std::norm(t.goalR)>std::norm(t.l)+std::norm(t.r)?rise:fall;
                t.l+=(t.goalL-t.l)*speed;t.r+=(t.goalR-t.r)*speed;
                t.phase*=t.rot;
                l+=(t.l*t.phase).real();r+=(t.r*t.phase).real();
            }
            if(ready)wet+=(want-wet)*rise;
            outL[k]=dry.real()+(l-dry.real())*wet;
            outR[k]=dry.imag()+(r-dry.imag())*wet;
        }
    }
};
}
