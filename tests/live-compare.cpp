#include "../Source/Rabbit.h"
#include <fstream>
#include <iostream>
int main(){
    const int n=349091;
    std::vector<int16_t> input(2*n);
    if(!std::ifstream("demo.raw",std::ios::binary).read((char*)input.data(),4*n))return 2;
    rabbit::Plan plan; rabbit::Control ctl;rabbit::Profile p[4];float mod[10]{};
    for(int j=0;j<4;j++)p[j].preset(j);
    for(int step=0;step<3;step++){
        std::vector<float> ref(2*n);
        if(!std::ifstream("live"+std::to_string(step)+".raw",std::ios::binary).read((char*)ref.data(),8*n))return 3;
        ctl.val[0]=step*.5f;
        auto voice=std::make_unique<rabbit::Voice>();voice->stream.prepare(48000);
        double e=0,r=0,a=0,d=0;
        for(int i=0;i<n;i+=128){
            float l[128],z[128],u[128],v[128];
            int k=std::min(n-i,128);
            for(int t=0;t<k;t++){l[t]=input[2*(i+t)]/32768.f;z[t]=input[2*(i+t)+1]/32768.f;}
            voice->play(plan,p,ctl,0,1,l,z,u,v,k,48000,16.*i/n,16.*k/n,132,mod);
            for(int t=0;t<k&&i>24000;t++)for(int ch=0;ch<2;ch++){
                double x=ref[2*(i+t)+ch],y=ch?v[t]:u[t];r+=x*x;a+=y*y;d+=x*y;e+=(x-y)*(x-y);
            }
        }
        std::cout<<step<<" correlation "<<d/std::sqrt(r*a)<<" RMS ratio "<<std::sqrt(a/r)<<" rel error "<<std::sqrt(e/r)<<"\n";
        if(!(r>0&&a>0&&e/r<.01))return 4;
    }
}
