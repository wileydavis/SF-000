// c++ -O3 -std=c++17 tests/rabbit-fuse.cpp -o /tmp/rh-fuse && /tmp/rh-fuse
#include "../Source/RabbitFuse.h"
#include <cassert>
#include <iostream>
#include <memory>
#include <vector>
using namespace rabbit;
static const FusePlan plan;

static float magnitude(const std::vector<float>& signal,double hz){
    double x=0,y=0;
    int n=int(signal.size());
    for(int i=n/2;i<n;i++){
        double angle=i*6.283185307179586*hz/n;
        x+=signal[i]*std::cos(angle);y+=signal[i]*std::sin(angle);
    }
    return float(4*std::hypot(x,y)/n);
}
static std::vector<float> render(int rate,int block,Fuse::Params p,bool silent=false,bool stop=false,bool chord=false,bool two=false){
    std::vector<float> src(rate),right(rate),donor(rate),second(rate),out(rate),other(rate);
    auto processor=std::make_unique<Fuse>();
    for(int k=0;k<rate;k++){
        double t=k*6.283185307179586/rate;
        src[k]=silent||(stop&&k>rate/3)?0.f:float(.16*std::sin(440*t)+(chord?.068*std::sin(1100*t):0));
        right[k]=-src[k];
        second[k]=float(.22*std::sin(1710*t));
        donor[k]=float(.11*std::sin(880*t)+(chord?.084*std::sin(1440*t):0));
    }
    for(int k=0;k<rate;k+=block){
        int n=std::min(rate-k,block);
        p.guide[1]={donor.data()+k,donor.data()+k,1};
        if(two)p.guide[9]={second.data()+k,second.data()+k,.8f};
        processor->process(plan,p,src.data()+k,right.data()+k,out.data()+k,other.data()+k,n,rate,
                           k*2./rate,n*2./rate,3);
    }
    for(int k=0;k<rate;k++){
        assert(std::isfinite(out[k])&&std::abs(out[k])<1);
        assert(std::abs(out[k]+other[k])<.0001f);
        if(!p.amount)assert(out[k]==src[k]);
        if(silent)assert(out[k]==0);
    }
    return out;
}
int main(){
    for(int rate:{44100,48000,96000}){
        Fuse::Params p;
        render(rate,512,p);
        p.amount=1;p.x=1;
        auto z=render(rate,128,p);
        std::cout<<rate<<" Hz, migrated 440 to 880, amplitudes "<<magnitude(z,440)<<" "<<magnitude(z,880)<<std::endl;
        assert(magnitude(z,440)<.003 && magnitude(z,880)>.09);
        assert(z==render(rate,513,p));
        render(rate,64,p,true);
        p.x=.5f;
        assert(magnitude(render(rate,64,p),std::sqrt(440*880.))>.09f);
        p.x=1;p.y=1;
        assert(magnitude(render(rate,256,p),440)>.09f);
        p.y=.5f;p.memory=1;
        assert(magnitude(render(rate,128,p,false,true),880)<.001f);
        p.hold=1;
        assert(magnitude(render(rate,128,p,false,true),880)>.06f);
        p.hold=0;
        auto dry=render(rate,257,p,false,false,true);
        p.swap=1;
        auto exchanged=render(rate,257,p,false,false,true);
        assert(magnitude(exchanged,1440)>magnitude(dry,1440)*1.15);
        auto multi=render(rate,257,p,false,false,true,true);
        assert(magnitude(multi,1710)>.04 && magnitude(multi,880)>.04);
        p.next=1;p.ahead[0][2]=1;
        assert(render(rate,257,p,false,false,true)!=exchanged);
        p.scatter=.8f;
        auto a=render(rate,257,p);
        assert(a==render(rate,257,p));
        p.seed=12;assert(a!=render(rate,257,p));
    }
    std::cout<<"FUSE stereo, bypass, isolation, travel, variants, hold, swap, anticipation and paths OK\n";
}
