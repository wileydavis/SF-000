#include "../Source/RabbitWorker.h"
#include <iostream>
#include <cassert>
int main(){
    rabbit::Offline js;
    std::vector<float> in(96000);
    std::vector<int16_t> pcm;
    for(int k=0;k<96000;k++){
        in[k]=.15f*std::sin(k*.05f)*(k%6000<3000?1:.05f);
        pcm.push_back(in[k]*32767);pcm.push_back(in[k]*32767);
    }
    js.track(in.data(),in.data(),in.size(),2,132);
    auto s=js.fit();js.model(s);js.input(pcm);
    auto bank=js.grow(1681);assert(bank->frames()==96000);
    auto vote=js.vote(pcm,1);js.model(vote);
    std::cout<<"Training, model, 57 voices and voting OK\n";
}
