void Screen::rabbitTask(int l,int action)
{
    auto& c=eng.rh[l];
    if(action==0){c.val[6]=0;c.val[7]=.5f;c.val[0]=0;c.tour=false;}
    if(action==1)c.val[6]=std::min(1.f,c.val[6].load()+.125f);
    if(action==2){c.start=-1;c.tour=!c.tour.load();}
    if(action==3){eng.openRh(l,"");rhStatus="LIVE";c.pattern=0;}
    if(action==4||action==5||action==7||action==8||action==9){
        rabbitWork(l,action,{});return;
    }
    if(action==6||action==10){
        if(rhBusy)return;
        rhPicker=std::make_unique<juce::FileChooser>(action==6?"Train on reference tracks":"Import a four-bar source",
            juce::File(),"*.wav;*.aif;*.aiff;*.mp3;*.flac;*.m4a");
        juce::Component::SafePointer<Screen> safe(this);
        int flags=juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles;
        if(action==6)flags|=juce::FileBrowserComponent::canSelectMultipleItems;
        rhPicker->launchAsync(flags,[safe,l,action](const juce::FileChooser& f){
            if(safe && f.getResults().size())safe->rabbitWork(l,action,f.getResults());
        });return;
    }
    if(action==11){
        auto model=eng.rhModels[rhCorner];
        if(!model.isObject()){rhStatus="TRAIN OR LOAD A MODEL FIRST";return;}
        rhPicker=std::make_unique<juce::FileChooser>("Export RH model",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Rabbit-Model.json"),"*.json");
        rhPicker->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting,
            [model](const juce::FileChooser& f){if(f.getResult()!=juce::File())f.getResult().replaceWithText(juce::JSON::toString(model));});
        return;
    }
    if(action==12)rhTiming=(rhTiming+1)%3;
    if(action==13){if(!rhPast[l].empty()){
        auto id=rhPast[l].back();if(eng.openRh(l,id))rhPast[l].pop_back();
    }}
    if(action==14){rhPanelOff[l]=!rhPanelOff[l];}
    if(action==20){rhFuse[l]=!rhFuse[l];repaint();return;}
    if(action==21)c.path=(c.path.load()+1)%16;
    if(action==22)c.path=(c.path.load()+15)%16;
    if(action==15){rhStore=!rhStore;}
    if(action>=16 && action<20){
        auto& pin=rhPins[l][action-16];
        if(rhStore){pin=ses.capture().rabbitLanes[l];rhStore=false;}
        else if(pin.from==c.source.load() && pin.from>=0 && eng.openRh(l,pin.asset)){
            auto map=pin.inputs;
            for(int i=0;i<kLanes;i++)if(i==l||eng.rh[i].source.load()>=0)map.row[i]={};
            eng.routeRh(l,map,pin.from);
            for(int j=0;j<10;j++)c.val[j]=pin.xy[j];
            c.path=pin.path;for(int j=0;j<5;j++)c.val[10+j]=pin.fusion[j];
            c.boost=pin.boost;c.pattern=pin.pattern;c.gate=pin.gate;c.tour=false;
        }
    }
    ses.touch();
}

void Screen::rabbitWork(int l,int action,juce::Array<juce::File> files)
{
    if(rhBusy)return;
    const int from=eng.rh[l].source.load(),corner=rhCorner,timing=rhTiming;
    auto old=eng.rh[l].asset;auto inputs=eng.inputsOf(l);
    const double bpm=juce::jlimit(70.,190.,eng.tempo()),rate=eng.sampleRate();
    int n=juce::roundToInt(rate*960/bpm);
    std::vector<int16_t> raw,post;
    auto* bank=eng.rh[l].frozen.load();
    bool apply=action==7 && bank;
    if(action!=6 && action!=10){
        if(from<0){rhStatus="PICK A SOURCE FIRST";return;}
        if(apply)raw.assign(bank->pcm.begin(),bank->pcm.begin()+bank->frames()*2);
        else {
            auto& tape=eng.rhHistory(l);
            if(action!=5)raw=tape.take(false,n);
            if(action==5||action==8||action==9)post=tape.take(true,n);
            if(action==5)raw.swap(post);
            if(raw.empty() || ((action==8||action==9) && post.empty())){
                rhStatus="PLAY FOUR BARS FIRST";return;
            }
        }
    }
    juce::String json=eng.rhModels[corner].isObject()?juce::JSON::toString(eng.rhModels[corner]):juce::String();
    rhStatus=action==6?"TRAINING REFERENCES ...":"ANALYSING ...";rhBusy=true;
    juce::Component::SafePointer<Screen> safe(this);
    // A branch is repeatable for the same capture, profile and path.
    auto seed=action==5?1681+eng.rh[l].path.load()*6151:1681;
    // (R7) A thread of the screen's own: it was let go (Thread::launch) and could still be inside the script engine while
    // the application was being taken down at quit.
    if(rhThread.joinable())rhThread.join();
    rhThread=std::thread([safe,l,from,inputs,action,files,corner,timing,bpm,old,seed,apply,json,
            raw=std::move(raw),post=std::move(post)]()mutable{
        std::shared_ptr<rabbit::Bank> result;
        juce::String error,name;
        juce::var model;
        try{
            rabbit::Offline js;
            if(action!=6 && json.isNotEmpty())js.model(json.toStdString());
            int frames=juce::roundToInt(48000.*960/bpm);
            if(action==6||action==10){
                juce::AudioFormatManager fm;fm.registerBasicFormats();
                for(const auto& file:files){
                    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));
                    if(!reader||reader->sampleRate<8000||reader->sampleRate>384000||reader->lengthInSamples<480)
                        throw std::runtime_error("Cannot decode track");
                    int size=int(std::min<double>(reader->lengthInSamples,reader->sampleRate*(action==10?960/bpm:480.)));
                    double ratio=reader->sampleRate/48000.;
                    int count=std::min(int(size/ratio),action==10?frames:48000*480);
                    juce::AudioBuffer<float> source(2,size),clip(2,count);
                    if(!reader->read(&source,0,size,0,true,true))throw std::runtime_error("Audio read failed");
                    for(int ch=0;ch<2;ch++)for(int j=0;j<count;j++){
                        double x=j*ratio;int k=int(x);auto* s=source.getReadPointer(reader->numChannels==1?0:ch);
                        float v=s[k]+(s[std::min(k+1,size-1)]-s[k])*float(x-k);
                        if(!std::isfinite(v))throw std::runtime_error("Invalid samples");
                        clip.setSample(ch,j,v);
                    }
                    if(action==6)js.track(clip.getReadPointer(0),clip.getReadPointer(1),count,timing,bpm);
                    else{
                        raw.resize(frames*2);
                        for(int i=0;i<frames*2;i++)raw[i]=int16_t(32767*std::clamp(clip.getSample(i%2,(i/2)%count),-1.f,1.f));
                    }
                }
            }
            if(action==6){
                model=juce::JSON::parse(juce::String(js.fit()));
                name=files.getFirst().getFileNameWithoutExtension().substring(0,20);
                model.getDynamicObject()->setProperty("title",name);
            }else{
                auto resample=[frames](std::vector<int16_t>& v){
                    int size=int(v.size()/2);if(size==frames)return;
                    std::vector<int16_t> out(2*frames);
                    for(int i=0;i<frames;i++){
                        double x=double(i)*size/frames;int k=int(x);
                        for(int c=0;c<2;c++)out[2*i+c]=int16_t(v[2*k+c]+(v[2*((k+1)%size)+c]-v[2*k+c])*(x-k));
                    }
                    v.swap(out);
                };
                if(!apply)resample(raw);
                js.input(raw);
                if(action==8||action==9){
                    resample(post);model=juce::JSON::parse(juce::String(js.vote(post,action==8?1:-1)));
                    if(!model.hasProperty("title"))model.getDynamicObject()->setProperty("title","Votes");
                }else result=js.grow(seed);
            }
        }catch(const std::exception& e){error=juce::String::fromUTF8(e.what());}
        catch(...){error="ANALYSIS FAILED";}
        juce::MessageManager::callAsync([safe,l,from,inputs,old,corner,model,result,error,action]{
            if(!safe)return;
            auto& s=*safe.getComponent();auto& c=s.eng.rh[l];
            s.rhBusy=false;
            if(error.isNotEmpty())s.rhStatus=error;
            else if(result){
                if(c.source.load()!=from||!(s.eng.inputsOf(l)==inputs)||c.asset!=old)s.rhStatus="SOURCE CHANGED - TRY AGAIN";
                else if(s.eng.saveRh(l,result)){
                    s.rhPast[l].push_back(old);c.val[0]=0;c.tour=false;
                    if(action==5){c.val[6]=0;c.val[7]=.5f;}
                    if(c.pattern.load()==5)c.pattern=0;
                    s.rhStatus="FROZEN   /   57 VOICES";s.ses.touch();
                }else s.rhStatus="COULD NOT SAVE BANK";
            }else if(s.eng.loadRhProfile(corner,model)){
                s.rhStatus="PROFILE READY   /   APPLY TO REBUILD";s.ses.touch();
                if(action==6 && c.source.load()>=0){
                    c.val[2]=float(corner&1);c.val[3]=float(corner<2);c.pattern=4;
                }
            }else s.rhStatus="INVALID PROFILE";
            s.repaint();
        });
    });
}
