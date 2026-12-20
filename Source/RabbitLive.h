#pragma once
#include <vector>
#include <string>
#include <atomic>
#include <array>
#include <cmath>
#include <algorithm>
#include <memory>
#include <complex>
namespace rabbit {
#include "RabbitMap.inc"
using Stereo=std::complex<float>;
using Grid=std::array<float,57>;
inline float limit(float a){return std::abs(a)<=.95f?a:std::copysign(.95f+.048f*std::tanh((std::abs(a)-.95f)/.048f),a);}
inline Grid point(float x,float y,float hold,float mix){
    Grid g{};
    x*=8;y*=4;
    for(int i=0;i<2;i++)for(int j=0;j<2;j++){
        float w=(i?x-int(x):1-(x-int(x)))*(j?y-int(y):1-(y-int(y)))*mix;
        if(w<=0)continue;
        int gen=int(x)+i,row=int(y)+j,id=gen?1+5*(gen-1)+row:0;
        if(gen && row<2){g[41+2*(gen-1)+row]+=hold*w;w*=1-hold;}
        g[id]+=w;
    }
    g[0]+=1-mix;return g;
}
struct Bank {
    std::vector<int16_t> pcm;
    float cov[57*57]{};
    int frames()const{return int(pcm.size()/114);}
    void normalize(Grid& g,float lo,float hi)const{
        double energy=0,total=0,sum=0;
        for(int i=0;i<57;i++)if(g[i]){
            total+=g[i]*cov[i*57+i];sum+=g[i];
            for(int j=0;j<57;j++)if(g[j])energy+=g[i]*g[j]*cov[i*57+j];
        }
        float scale=std::clamp(float(std::sqrt((total/std::max(.001,sum)+.001)/(std::max(0.,energy)+.001))),lo,hi);
        for(auto& a:g)a*=scale;
    }
    Grid weights(float x,float y,float hold,float mix,float travel)const{
        auto w=point(x,y,hold,1);normalize(w,0,1.52f);
        for(auto& a:w)a*=mix;
        w[0]+=1-mix;
        if(travel<=0)return w;
        float s=std::min(1.f,x*8);
        auto haze=point((3+(std::max(1.f,x*8)-3)*s)/8,(1-(1-std::min(1.f,y*4))*s)/4,1,1);
        normalize(haze,0,1.52f);
        float angle=1.570796327f*std::min(1.f,travel);
        for(int i=0;i<57;i++)w[i]=w[i]*std::cos(angle)+haze[i]*std::sin(angle);
        normalize(w,.64f,1.25f);return w;
    }
};
// Four-bar audio history. UI reads atomic stereo samples behind the write head.
struct History {
    static constexpr int cap=1536000;
    std::unique_ptr<std::atomic<uint32_t>[]> data;
    std::atomic<int> count{0};
    int head=0;
    void prepare(){if(!data)data.reset(new std::atomic<uint32_t>[cap*2]);}
    void put(Stereo x,Stereo y){
        auto pack=[](Stereo z){auto q=[](float v){return uint32_t(int(std::clamp(v,-1.f,.99996f)*32768))&65535;};return q(z.real())|(q(z.imag())<<16);};
        int idx=2*(head%cap);
        data[idx].store(pack(x),std::memory_order_relaxed);
        data[idx+1].store(pack(y),std::memory_order_relaxed);
        if(++head>=cap*1000)head=cap;
    }
    std::vector<int16_t> take(bool post,int frames)const{
        int end=count.load();if(frames<=0||end<frames||frames>=cap)return {};
        std::vector<int16_t> out(2*frames);
        for(int k=0;k<frames;k++){
            auto z=data[((end-frames+k)%cap)*2+int(post)].load(std::memory_order_relaxed);
            out[k*2]=int16_t(z);out[k*2+1]=int16_t(z>>16);
        }
        if(count.load()<end || count.load()-end>=cap-frames)return {};
        return out;
    }
};
struct Score {
    float env[4][16384][4]{};
    Score(){
        const char* lines[4][4]={
        {"F00900D000A00C00","0000C0000000E000","0009000E0900000B","30A0407B50F0408A"},
        {"F0000000D0000000","00000000F0000000","000C00A0000D0090","004000C000700090"},
        {"F000D000E000C000","0000D0000000F000","00D900B500C700AE","50F040D640F050D8"},
        {"F00B00D00A00E000","00000D00000E000C","00D00A00C00E00D0","A00C00A00C00A00C"}};
        for(int p=0;p<4;p++)for(int b=0;b<4;b++)for(int t=0;t<64;t++){
            int i=p==3&&b?int(t%3!=0):t%16;
            char a=lines[p][b][b==2&&t/16==1?(i+2)%16:i];
            float amp=(a<='9'?a-'0':a-'A'+10)/15.f;
            if(p==3&&b&&!(b==2&&t/16==1))amp=i?0.f:1.f;
            if(t>=48&&i>=13&&b==3)amp=i==13?.62f:i==14?.79f:1;
            if(t==63&&!b&&p!=2)amp=.6f;
            if(!amp)continue;
            for(int j=0;j<1800;j++){
                float x=j/256.f,attack=b==0?.03f:b==1?.012f:b==2?.062f:.009f;
                float d=b==0?.72f:b==1?.34f:b==2?(p==1?1.25f:.47f):.16f;
                auto& e=env[p][(t*256+j)&16383][b];
                e=std::max(e,amp*(1-std::exp(-x/attack))*std::exp(-x/d));
            }
        }
    }
};
struct Stream {
    std::unique_ptr<float[]> ring;
    History tape;
    Stereo poles[8]{},low[4096]{};
    float coef[8]{},pat[5]{1,0,0,0,0};
    int capacity=0,ptr=0,filled=0,lp=0,remaining=0;
    Grid gains{},goal{},delta{};
    int ids[57]{},num=0;
    const Bank* bank=nullptr;
    void prepare(double rate){
        capacity=int(std::ceil(rate*8))+16;
        ring.reset(new float[capacity*18]);
        tape.prepare();
        const int hz[]={70,133,264,500,975,2050,4300,9050};
        for(int i=0;i<8;i++)coef[i]=float(1-std::exp(-6.283185*hz[i]/rate));
    }
    void reset(){
        ptr=filled=lp=remaining=num=tape.head=0;tape.count=0;bank=nullptr;
        std::fill_n(poles,8,Stereo{});std::fill_n(low,4096,Stereo{});
        gains={};goal={};gains[0]=1;
        std::fill_n(pat,5,0.f);pat[0]=1;
    }
    void target(Grid next,const Bank* loop,double rate){
        if(loop!=bank){bank=loop;gains={};goal={};}
        if(goal==next)return;
        goal=next;num=0;remaining=std::max(1,int(.013*rate+.5));
        for(int i=0;i<57;i++){
            delta[i]=(goal[i]-gains[i])/remaining;
            if(goal[i]||std::abs(gains[i])>1e-7f)ids[num++]=i;
        }
    }
    Stereo tick(Stereo in,double phase,int frames){
        auto* write=ring.get()+ptr*18;
        Stereo prev{};
        for(int b=0;b<9;b++){
            Stereo q=in;
            if(b<8)q=poles[b]+=coef[b]*(in-poles[b]);
            write[b*2]=(q-prev).real();write[b*2+1]=(q-prev).imag();prev=q;
        }
        filled=std::min(capacity,filled+1);
        double pos=phase*64;
        float f=std::min(1.,(pos-int(pos))*4.5);f=f*f*(3-2*f);
        Stereo z{};
        for(int a=0;a<num;a++){
            int id=ids[a];
            if(remaining)gains[id]+=delta[id];
            float w=gains[id];if(std::abs(w)<1.e-7f)continue;
            if(bank){
                int n=bank->frames();
                auto* s=bank->pcm.data()+2*(id*n+std::min(n-1,int(phase*n)));
                z+=Stereo(s[0],s[1])*(w/32768.f);continue;
            }
            if(!id){z+=in*w;continue;}
            for(int h=0;h<2;h++){
                float gain=w*(h?1-f:f);if(gain<1.e-7f)continue;
                for(int b=0;b<9;b++){
                    int k=((int(pos)+64-h)%64)*9+b;
                    int delay=int((int64_t(offsets[id][k])*frames+128)/256);
                    if(delay>=filled)continue;
                    int r=ptr-delay;if(r<0)r+=capacity;
                    auto* q=ring.get()+r*18+2*b;
                    z+=Stereo(q[0],q[1])*(gain*levels[id][k]);
                }
            }
        }
        if(remaining&&!--remaining){gains=goal;num=0;for(int i=0;i<57;i++)if(goal[i])ids[num++]=i;}
        if(++ptr==capacity)ptr=0;
        return {limit(z.real()),limit(z.imag())};
    }
};
}
