// c++ -O3 -std=c++17 tests/rabbit-dsp.cpp -o /tmp/rh-test && /tmp/rh-test
#include "../Source/Rabbit.h"
#include <cassert>
#include <iostream>
#include <vector>
int main(){
    rabbit::Plan plan;
    rabbit::Profile profiles[4];
    for(int i=0;i<4;i++)profiles[i].preset(i);
    auto render=[&](int rate,int block,float morph,double beat,float travel){
        rabbit::Control ctl;
        ctl.val[0]=travel;ctl.val[2]=morph;
        auto voice=std::make_unique<rabbit::Voice>();
        std::vector<float> input(rate),out(rate),right(rate);
        for(int i=0;i<rate;i++)input[i]=.16f*std::sin(440.f*rabbit::tau*i/rate);
        double step=132./60/rate;
        for(int i=0;i<rate;i+=block){
            int n=std::min(block,rate-i);
            voice->process(plan,profiles,ctl,3,7,input.data()+i,input.data()+i,out.data()+i,right.data()+i,n,rate,beat+i*step,n*step);
        }
        double power=0;
        for(int i=0;i<rate;i++){
            assert(std::isfinite(out[i])&&std::abs(out[i])<=1);
            assert(std::abs(out[i]-right[i])<.0002);
            power+=out[i]*out[i];
        }
        assert(power>.01);
        return out;
    };
    auto diff=[](auto a,auto b){
        double d=0;for(size_t i=0;i<a.size();i++)d+=std::abs(a[i]-b[i]);return d/a.size();
    };
    for(int rate:{44100,48000,96000}){
        for(int pattern:{0,5}){
            auto v=std::make_unique<rabbit::Voice>();
            v->stream.prepare(rate);
            rabbit::Control ctl;
            ctl.pattern=pattern;ctl.val[6]=0;
            std::vector<float> in(256,.1f),left(256),right(256);
            float mod[10]{};
            auto play=[&](int boost){
                ctl.boost=boost;
                for(int j=0;j<40;j++){
                    v->play(plan,profiles,ctl,3,7,in.data(),in.data(),left.data(),right.data(),
                            256,rate,0,0,132,mod);
                    for(int k=0;k<256;k++)assert(std::abs(left[k])<=1 && left[k]==right[k]);
                }
                return left.back();
            };
            float normal=play(0);
            assert(normal>.09f && std::abs(play(6)/normal-1.9952623f)<.001f);
            assert(std::abs(play(0)-normal)<.0001f);
            std::fill(in.begin(),in.end(),.003f);
            float quiet=play(0);
            for(int db=3;db<=42;db+=3){
                float measured=play(db);
                assert(std::abs(20*std::log10(measured/quiet)-db)<.01f);
            }
            std::fill(in.begin(),in.end(),.9f);
            assert(play(42)>.95f);
            assert(play(6)>.95f);
        }
        auto a=render(rate,128,0,0,1);
        assert(diff(a,render(rate,512,0,16,1))<.00001);
        assert(diff(a,render(rate,128,0,.25,1))>.001);
        assert(diff(a,render(rate,128,1,0,1))>.001);
        assert(diff(a,render(rate,128,.5,0,1))>.001);
        assert(diff(render(rate,128,0,0,.5),render(rate,128,0,.25,.5))<.00001);
        std::cout<<rate<<" Hz stereo, phase, cloud and morph OK\n";
    }
}
