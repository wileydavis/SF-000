// c++ -std=c++17 -O2 tests/rabbit-inputs.cpp -o /tmp/rh-inputs && /tmp/rh-inputs
#include "../Source/RabbitInputs.h"
#include <cassert>
#include <iostream>
using namespace rabbit;

static void exercise(int sr,int n){
    InputBus bus;bus.prepare(n,sr);
    std::vector<float> a(n,.25f),b(n,.5f),silent(n),left(n),right(n);
    const float *post[2*sources]{a.data(),silent.data(),silent.data(),b.data()};
    const float *pre[2*sources]{b.data(),silent.data(),silent.data(),a.data()};
    Routing routing;std::atomic<int> primary{-1};
    auto& d=bus.dst[2];
    auto patch=[&](Inputs m,bool reset=true,float beats=0){
        routing.set(primary,m,-1,beats);
        d.latch(routing,primary,sr,120,reset);
    };
    float offsets[5]{};
    auto render=[&](){bus.render(2,post,pre,left.data(),right.data(),n,sr,offsets);};
    auto settle=[&](){for(int i=0;i<sr/16;i+=n)render();};
    auto m=Inputs::single(0);m.row[1].v[Audio]=100;
    patch(m);render();
    assert(std::abs(left.back()-.25f/std::sqrt(2.f))<1e-5f);
    assert(std::abs(right.back()-2*left.back())<1e-5f);
    m.row[1].v[Pre]=1;patch(m);render();assert(left==right);
    assert(Row::unpack(m.row[1].pack()).v==m.row[1].v);
    bus.dst[1].primary=2;render();assert(left.back()==.25f&&right==silent);
    bus.dst[1].primary=-1;
    patch(Inputs::single(0));patch(Inputs::single(1),false,1);
    assert(d.remaining==sr/2);render();
    assert(left.front()>.249f&&right.front()<.001f);
    while(d.remaining)render();
    assert(left.back()==0&&right.back()==.5f);
    auto& det=bus.detector[1];det.strike(69,1,sr);
    for(int k=0;k<n;k++) bus.lane(1)[k]={0,.5f,det.tune};
    for(int role:{Rhythm,Pitch,Shape}){
        m=Inputs::single(0);m.row[1].v[role]=100;
        patch(m);settle();
        assert(right==silent);
        float want=role==Rhythm?0.f:role==Pitch?.05f:.125f;
        assert(std::abs(left.back()-want)<.001f);
        offsets[role]=-1;settle();assert(std::abs(left.back()-.25f)<.001f);
        offsets[role]=0;
        post[0]=silent.data();patch(m);settle();
        assert(left==silent&&right==silent);post[0]=a.data();
    }
    det.release(69);assert(det.tune==0);
    m=Inputs::single(0);m.row[1].v[Rhythm]=100;patch(m);settle();
    for(int k=n/2;k<n;k++)bus.lane(1)[k].pulse=1;
    render();assert(left[n/2-1]<.001f&&left.back()>.01f);
}
static void toneTest(int sr,int block){
    InputBus bus;bus.prepare(block,sr);
    Routing routes;std::atomic<int> src{-1};
    auto map=Inputs::single(0);
    map.row[1].v[Tone]=map.row[2].v[Tone]=50;
    routes.set(src,map);bus.dst[3].latch(routes,src,sr,132,true);
    auto old=Row::unpack((uint64_t(1)<<32)|100);
    assert(old.v[Pre] && !old.v[Tone] && old.v[Audio]==100);
    std::vector<float> carrier(block),guide(block),negative(block),zero(block),l(block),r(block);
    const float* post[2*sources]={carrier.data(),zero.data(),guide.data(),negative.data(),negative.data(),guide.data()};
    float offset[5]{};
    auto measure=[&](int frequency,bool silent=false){
        double lo=0,hi=0;
        for(int start=0;start<sr;start+=block){
            int n=std::min(block,sr-start);
            for(int k=0;k<n;k++){
                double t=6.283185307179586*(start+k)/sr;
                carrier[k]=silent?0.f:float(.1*(std::sin(t*160)+std::sin(t*2560)));
                guide[k]=float(.1*std::sin(t*frequency));negative[k]=-guide[k];
            }
            bus.render(3,post,post,l.data(),r.data(),n,sr,offset);
            for(int k=0;k<n;k++){
                assert(r[k]==0 && std::isfinite(l[k]));
                if(start+k<sr/2)continue;
                double t=6.283185307179586*(start+k)/sr;
                lo+=l[k]*std::sin(t*160);hi+=l[k]*std::sin(t*2560);
                if(silent)assert(std::abs(l[k])<1.e-6);
            }
        }
        return std::abs(lo/hi);
    };
    auto a=measure(160),b=measure(2560);
    std::cout<<sr<<" Hz, "<<block<<" frames, low/high ratio "<<a<<" -> "<<b<<std::endl;
    assert(a>3 && b<.33);
    offset[Tone]=-1;assert(std::abs(measure(160)-1)<.001);
    offset[Tone]=0;measure(2560,true);
}
int main(){
    for(int sr:{44100,48000,96000})for(int n:{64,257,1024})toneTest(sr,n);
    for(int sr:{44100,48000,96000})for(int n:{64,257,1024})exercise(sr,n);
    std::cout<<"Rabbit Hole routing, glide, isolation and guides OK\n";
}
