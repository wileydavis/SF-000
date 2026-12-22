#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include "RabbitTone.h"

namespace rabbit {
constexpr int sources=11;
enum Role { Audio, Rhythm, Pitch, Shape, Tone, Pre, Width };
struct Row {
    // Percent per role, plus a pre-insert selector. Silent rows carry no send.
    std::array<unsigned char,Width> v{};
    bool active() const {return v[Audio]||v[Rhythm]||v[Pitch]||v[Shape]||v[Tone];}
    uint64_t pack() const {
        uint64_t x=0;
        // Original TAP byte stays at bit 32.
        for(int j=0;j<Tone;j++)x|=uint64_t(v[j])<<(8*j);
        x|=uint64_t(v[Pre])<<32;
        x|=uint64_t(v[Tone])<<40;
        return x;
    }
    static Row unpack(uint64_t x){
        Row r;
        for(int j=0;j<Tone;j++)r.v[j]=std::min(100,int((x>>(8*j))&255));
        r.v[Pre]=(x>>32)&1;
        r.v[Tone]=std::min(100,int((x>>40)&255));
        return r;
    }
};
struct Inputs {
    Row row[sources]{};
    int first(int prefer=-1)const{
        if(prefer>=0 && prefer<sources && row[prefer].v[Audio])return prefer;
        for(int i=0;i<sources;i++)if(row[i].v[Audio])return i;
        return -1;
    }
    int count()const{int n=0;for(auto& r:row)n+=r.active();return n;}
    static Inputs single(int src){
        Inputs m;if(src>=0&&src<sources)m.row[src].v[Audio]=100;return m;
    }
    bool operator==(const Inputs& b)const{
        for(int i=0;i<sources;i++)if(row[i].v!=b.row[i].v)return false;
        return true;
    }
};
// Message thread publishes one destination. The audio callback never waits:
// if interrupted by an edit it keeps the preceding coherent routing for a block.
struct Routing {
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::atomic<uint64_t> rows[sources]{};
    std::atomic<unsigned> revision{0};
    std::atomic<float> fade{0};
    void set(std::atomic<int>& src,const Inputs& m,int preferred=-1,float beats=0){
        ++revision;
        for(int i=0;i<sources;i++)rows[i]=m.row[i].pack();
        fade=beats;src=m.first(preferred);
        ++revision;
    }
    Inputs read(int src)const{
        Inputs m;if(src<0||src>=sources)return m;
        for(int i=0;i<sources;i++)m.row[i]=Row::unpack(rows[i]);
        return m.row[src].v[Audio]?m:Inputs::single(src);
    }
};
struct Cue {
    float pulse=0,shape=0,tune=0;
};
struct Detector {
    float env=0,peak=0,hit=0,tune=0;
    int note=-1;
    void strike(int key,float velocity,double rate){
        hit=velocity;
        note=key;
        const double hz=440.*std::exp2((key-69)/12.);
        tune=float(2*std::sin(3.14159265359*std::min(.14,hz/rate)));
    }
    void release(int key){if(key==note||key<0){note=-1;tune=0;}}
    float follow(float a,float b,float attack,float fall){
        float x=std::max(std::abs(a),std::abs(b));
        env+=(x-env)*(x>env?attack:fall);
        peak=std::max({.025f,env,peak*(1-.025f*fall)});
        return env/peak;
    }
};
struct Router {
    ToneSource guide[sources]{};
    ToneTransfer colour;
    Inputs map;
    unsigned revision=0;
    int primary=-1;
    float level[sources][Width]{}, goal[sources][Width]{};
    int remaining=0;
    float low[2]{},band[2]{},freq=0,mix=0,env=1,trim=1;
    bool fading(int i)const{
        for(int j=0;j<Pre;j++)if(level[i][j]>0)return true;
        return false;
    }
    void latch(const Routing& routing,const std::atomic<int>& src,double rate,double bpm,bool reset){
        unsigned rev=routing.revision.load();
        if(rev&1)return;
        int next=src.load();
        if(!reset && next==primary && rev==revision)return;
        Inputs m=routing.read(next);float beats=routing.fade.load();
        if(rev!=routing.revision.load())return;
        bool first=reset||primary<0||next<0;
        if(first)*this=Router{};
        bool change=!(m==map);
        map=m;primary=next;revision=rev;
        if(!first&&!change)return;
        remaining=first?0:int(rate*std::max(.012,60.*std::clamp(double(beats),0.,1024.)/bpm));
        for(int i=0;i<sources;i++)for(int j=0;j<Width;j++){
            goal[i][j]=m.row[i].v[j]*(j==Pre?1.f:.01f);
            if(first)level[i][j]=goal[i][j];
        }
    }
};
struct InputBus {
    TonePlan plan;
    Router dst[sources];
    Detector detector[sources];
    std::vector<Cue> cues;
    int stride=0;
    void prepare(int n,double rate=48000){
        plan.prepare(rate);
        stride=n;cues.resize(sources*n);
        for(auto& d:detector)d={};
        for(auto& d:dst)d={};
    }
    Cue* lane(int i){return cues.data()+i*stride;}
    // Rhythm and shape act on the input's articulation. Pitch excites a
    // damped band-pass from the material itself. No guide audio is injected.
    void render(int dest,const float* const* post,const float* const* pre,
                float* L,float* R,int n,double sr,const float* offsets){
        auto& d=dst[dest];
        int active[sources],count=0;
        for(int i=0;i<sources;i++){
            // A donor may itself become RH during a scene change. Discard
            // its outgoing fade so it cannot come back on a later recall.
            if(dst[i].primary>=0){
                for(auto& w:d.level[i])w=0;
            }else if(d.map.row[i].active()||d.fading(i))active[count++]=i;
        }
        bool spectral=d.colour.amount>.00001f;
        for(int i=0;i<sources;i++){
            if(dst[i].primary<0&&(d.level[i][Tone]>0||d.goal[i][Tone]>0))spectral=true;
            else if(d.guide[i].active)d.guide[i]={};
        }
        const float slew=float(1-std::exp(-1/(.003*sr)));
        for(int k=0;k<n;k++){
            float bands[TonePlan::bands]{},tone=0;
            float x[2]{},sum=0,r=0,p=0,s=0,pulse=0,tune=0,shape=0;
            for(int ix=0;ix<count;ix++){
                int i=active[ix];auto& w=d.level[i];
                if(d.remaining)for(int j=0;j<Width;j++)w[j]+=(d.goal[i][j]-w[j])/d.remaining;
                float a=w[Audio],in[2]{};
                for(int ch=0;ch<2;ch++){
                    float v=post[2*i+ch][k];
                    if(w[Pre]>0)v+=(pre[2*i+ch][k]-v)*w[Pre];
                    if(std::isfinite(v))in[ch]=std::clamp(v,-8.f,8.f);
                    x[ch]+=a*in[ch];
                }
                if(w[Tone]>0){
                    d.guide[i].measure(plan,in,w[Tone],bands);
                    tone+=w[Tone];
                }
                sum+=a*a;
                auto& c=lane(i)[k];
                r+=w[Rhythm];pulse+=c.pulse*w[Rhythm];
                s+=w[Shape];shape+=c.shape*w[Shape];
                if(c.tune>0){p+=w[Pitch];tune+=c.tune*w[Pitch];}
            }
            if(spectral)d.colour.tick(plan,x,bands,tone*(1.f+offsets[Tone]));
            if(d.remaining)--d.remaining;
            auto depth=[&](float w,int j){return std::clamp(w*(1.f+offsets[j]),0.f,1.f);};
            float amp=(1-depth(r,Rhythm)*(1-std::min(1.f,pulse/std::max(r,.001f))))*
                      (1-depth(s,Shape)*(1-std::min(1.f,shape/std::max(s,.001f))));
            d.env+=(amp-d.env)*slew;
            if(p>0)d.freq+=(tune/p-d.freq)*slew;
            d.mix+=(depth(p,Pitch)-d.mix)*slew;
            d.trim+=(std::clamp(1.f+offsets[Audio],0.f,1.5f)-d.trim)*slew;
            float gain=d.trim/std::sqrt(std::max(1.f,sum));
            for(int ch=0;ch<2;ch++){
                float y=x[ch]*gain;
                if(d.freq>0){
                    d.low[ch]+=d.freq*d.band[ch];
                    d.band[ch]+=d.freq*(y-d.low[ch]-.25f*d.band[ch]);
                    y+=d.mix*(.55f*d.band[ch]-.8f*y);
                }
                (ch?R:L)[k]=y*d.env;
            }
        }
        if(spectral && !d.remaining && d.colour.amount<=.00001f){
            bool off=true;for(auto& row:d.map.row)off&=!row.v[Tone];
            if(off)d.colour={};
        }
        if(d.mix<.00001f){
            d.freq=d.mix=0;
            for(int ch=0;ch<2;ch++)d.low[ch]=d.band[ch]=0;
        }
    }
};
}
