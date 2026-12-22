#pragma once
#include <algorithm>
#include <cmath>

namespace rabbit {
// Half-octave constant-Q filters. Measure each donor independently so opposite
// polarities or stereo panning never cancel a timbre. Share gains across ears.
struct TonePlan {
    static constexpr int bands=18;
    struct Coeff {float alpha,b1,b2;};
    Coeff coeff[bands]{};
    float rise=0,fall=0,smooth=0;
    void prepare(double sr){
        for(int k=0;k<bands;k++){
            double hz=std::min(40.*std::exp2(.5*k),.44*sr);
            double w=6.283185307179586*hz/sr,a=std::sin(w)/6.;
            coeff[k]={float(a/(1+a)),float(2*std::cos(w)/(1+a)),float((a-1)/(1+a))};
        }
        rise=float(1-std::exp(-1/(sr*.009)));
        fall=float(1-std::exp(-1/(sr*.075)));
        smooth=float(1-std::exp(-1/(sr*.005)));
    }
};
struct ToneFilter {
    float u=0,v=0;
    float tick(float x,const TonePlan::Coeff& c){
        float y=c.alpha*x+u;
        u=c.b1*y+v;
        v=c.b2*y-c.alpha*x;
        return y;
    }
};
struct ToneSource {
    ToneFilter filter[TonePlan::bands][2]{};
    bool active=false;
    void measure(const TonePlan& p,const float* in,float weight,float* power){
        active=true;
        for(int k=0;k<TonePlan::bands;k++){
            float l=filter[k][0].tick(in[0],p.coeff[k]);
            float r=filter[k][1].tick(in[1],p.coeff[k]);
            power[k]+=weight*(l*l+r*r);
        }
    }
};
struct ToneTransfer {
    struct Band {
        ToneFilter carrier[2];
        float energy=0,goal=0,gain=0;
    } band[TonePlan::bands]{};
    float amount=0;
    int phase=0;
    void tick(const TonePlan& p,float* audio,const float* power,float depth){
        float total=0;
        for(int k=0;k<TonePlan::bands;k++){
            auto& b=band[k];
            b.energy+=(power[k]-b.energy)*(power[k]>b.energy?p.rise:p.fall);
            total+=b.energy;
        }
        // Normalize colour separately from level. Ease back to neutral on silence.
        if((phase++ & 31)==0){
            for(auto& b:band)b.goal=std::min(1.85f,1.3f*std::sqrt(18*b.energy/(total+1.e-12f)));
        }
        phase&=31;
        amount+=p.smooth*(std::clamp(depth,0.f,1.f)*total/(total+1.e-7f)-amount);
        float colour[2]{};
        for(int k=0;k<TonePlan::bands;k++){
            auto& b=band[k];
            b.gain+=p.smooth*(b.goal-b.gain);
            for(int ch=0;ch<2;ch++)colour[ch]+=b.gain*b.carrier[ch].tick(audio[ch],p.coeff[k]);
        }
        for(int ch=0;ch<2;ch++)audio[ch]+=amount*(.59f*colour[ch]-.86f*audio[ch]);
    }
};
}
