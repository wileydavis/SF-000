#pragma once
#include "Rabbit.h"
#include <stdexcept>
#include <cstring>
#if defined(__APPLE__) || defined(__linux__)
#include <dlfcn.h>
#endif

namespace rabbit {
// Trusted v0.5 signal analysis, only on a worker. Model files enter as JSON data.
class Offline {
    using P=void*;
    P ctx=nullptr;
    template<class F> static F symbol(const char* name){
        #if defined(__APPLE__) || defined(__linux__)
        #ifdef __APPLE__
        static auto lib=dlopen("/System/Library/Frameworks/JavaScriptCore.framework/JavaScriptCore",RTLD_NOW|RTLD_LOCAL);
        #else
        static auto lib=dlopen("libjavascriptcoregtk-4.1.so.0",RTLD_NOW|RTLD_LOCAL);
        #endif
        if(lib)if(auto sym=dlsym(lib,name))return reinterpret_cast<F>(sym);
        #endif
        throw std::runtime_error("JavaScriptCore unavailable");
    }
    P (*make)(const char*)=symbol<P(*)(const char*)>("JSStringCreateWithUTF8CString");
    void (*drop)(P)=symbol<void(*)(P)>("JSStringRelease");
    void (*closeCtx)(P)=symbol<void(*)(P)>("JSGlobalContextRelease");
    P (*run)(P,P,P,P,int,P*)=symbol<P(*)(P,P,P,P,int,P*)>("JSEvaluateScript");
    P (*stringOf)(P,P,P*)=symbol<P(*)(P,P,P*)>("JSValueToStringCopy");
    size_t (*sizeOf)(P)=symbol<size_t(*)(P)>("JSStringGetMaximumUTF8CStringSize");
    size_t (*copy)(P,char*,size_t)=symbol<size_t(*)(P,char*,size_t)>("JSStringGetUTF8CString");
    P (*bytes)(P,P,P*)=symbol<P(*)(P,P,P*)>("JSObjectGetTypedArrayBytesPtr");
    size_t (*len)(P,P,P*)=symbol<size_t(*)(P,P,P*)>("JSObjectGetTypedArrayByteLength");
    std::string text(P value){
        auto s=stringOf(ctx,value,nullptr);
        if(!s)return "Analysis error";
        std::string ret(sizeOf(s),0);
        auto n=copy(s,ret.data(),ret.size());drop(s);ret.resize(n?n-1:0);return ret;
    }
    void* array(const std::string& cmd,size_t n){
        auto data=eval(cmd);
        if(len(ctx,data,nullptr)!=n)throw std::runtime_error("Unexpected bank size");
        auto ptr=bytes(ctx,data,nullptr);if(!ptr)throw std::runtime_error("Missing audio");return ptr;
    }
public:
    P eval(const std::string& code){
        P error=nullptr;auto s=make(code.c_str());
        auto value=run(ctx,s,nullptr,nullptr,1,&error);drop(s);
        if(error||!value)throw std::runtime_error(error?text(error):"Analysis failed");
        return value;
    }
    Offline(){
        ctx=symbol<P(*)(P)>("JSGlobalContextCreate")(nullptr);
        try{
            eval(
#include "RabbitCore.inc"
            );
            eval("rh.tracks=[];rh.model=rh.atmosphere");
        }catch(...){closeCtx(ctx);throw;}
    }
    Offline(const Offline&)=delete;
    ~Offline(){closeCtx(ctx);}
    void model(const std::string& json){
        if(json.empty())return;
        std::memcpy(array("rh.buf=new Uint8Array("+std::to_string(json.size())+")",json.size()),json.data(),json.size());
        eval("rh.model=JSON.parse(decodeURIComponent(Array.from(rh.buf,x=>'%'+x.toString(16).padStart(2,'0')).join('')));if(!rh.validModel(rh.model))throw Error('Invalid model')");
    }
    void track(const float* l,const float* r,int n,int mode,double bpm){
        for(int j=0;j<2;j++){
            std::string a=j?"rh.R":"rh.L";
            std::memcpy(array(a+"=new Float32Array("+std::to_string(n)+")",4*n),j?r:l,4*n);
        }
        eval("rh.tracks.push(rh.analyzeTrack(rh.L,rh.R,['auto','bpm','free']["+std::to_string(mode)+"],"+std::to_string(bpm)+"));rh.L=rh.R=null");
    }
    std::string fit(){
        return text(eval("rh.model={...rh.fresh(),ref:rh.fitReferences(rh.tracks)};JSON.stringify(rh.model)"));
    }
    void input(const std::vector<int16_t>& pcm){
        std::memcpy(array("rh.pcm=new Int16Array("+std::to_string(pcm.size())+")",2*pcm.size()),pcm.data(),2*pcm.size());
    }
    std::string vote(const std::vector<int16_t>& post,int sign){
        eval("rh.raw=rh.pcm");input(post);
        return text(eval("JSON.stringify(rh.train(rh.model,rh.describe(rh.pcm,rh.raw),rh.describe(rh.raw,rh.raw),"+std::to_string(sign)+"))"));
    }
    std::shared_ptr<Bank> grow(int seed){
        eval("rh.bank=[rh.pcm];rh.grow(rh.pcm,"+std::to_string(seed)+",(i,a)=>rh.bank[i]=a,rh.model,(i,a)=>rh.bank[i]=a);rh.cv=Float32Array.from(rh.measure(rh.bank).cov)");
        auto b=std::make_shared<Bank>();
        int n=int(len(ctx,eval("rh.pcm"),nullptr)/2);
        b->pcm.resize(57*n);
        for(int i=0;i<57;i++)std::memcpy(b->pcm.data()+n*i,array("rh.bank["+std::to_string(i)+"]",n*2),n*2);
        std::memcpy(b->cov,array("rh.cv",sizeof(b->cov)),sizeof(b->cov));
        return b;
    }
};
}
