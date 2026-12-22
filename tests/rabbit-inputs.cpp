// c++ -std=c++17 -O2 tests/rabbit-inputs.cpp -o /tmp/rh-inputs && /tmp/rh-inputs
#include "../Source/RabbitInputs.h"
#include <cassert>
#include <iostream>
using namespace rabbit;

static void exercise(int sr,int n){
    InputBus bus;bus.prepare(n);
    std::vector<float> a(n,.25f),b(n,.5f),silent(n),left(n),right(n);
    const float *post[2*sources]{a.data(),silent.data(),silent.data(),b.data()};
    const float *pre[2*sources]{b.data(),silent.data(),silent.data(),a.data()};
    Routing routing;std::atomic<int> primary{-1};
    auto& d=bus.dst[2];
    auto patch=[&](Inputs m,bool reset=true,float beats=0){
        routing.set(primary,m,-1,beats);
        d.latch(routing,primary,sr,120,reset);
    };
    float offsets[4]{};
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
int main(){
    for(int sr:{44100,48000,96000})for(int n:{64,257,1024})exercise(sr,n);
    std::cout<<"Rabbit Hole routing, glide, isolation and guides OK\n";
}
