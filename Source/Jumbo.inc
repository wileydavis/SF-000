// Jumbo-J control legends. Keep the full names for tooltips, menus and data.
namespace gs {
// (R7) known: the short form a name is given by the table or its rules (false: it has none, and five letters of it
// would be a guess at a word). Wiley, Dec 21: "5 letter limit should only apply to the knob labels".
static bool known(String s,String& out){
    s=s.trim();out=s;
    if(s.length()<=5)return true;
    static const std::map<String,String> labels={
        {"POCKET DEPTH","DEPTH"},{"POCKET SHAPE","SHAPE"},{"AFTER FX","POST"},
        {"ATTACK","ATK"},{"CHARACTER","CHAR"},{"RESONANCE","RES"},{"RESONATOR","RESON"},
        {"IMPACT","HIT"},{"STUTTER","STUT"},{"TAPE STOP","TAPE"},{"CUTOFF","CUT"},
        {"RUMBLE","RUM"},{"OPEN HAT","OHH"},{"CLOSED HAT","CHH"},{"PERCUSSION","PERC"},
        {"MASTER","MSTR"},{"DRUM BUS","D-BUS"},{"CRUNCH","CRNCH"},{"GROUND","GND"},
        {"POSITION","POS"},{"DENSITY","DENS"},{"FILTER","FILT"},{"SEND B","SND B"},
        {"ENV AMT","E AMT"},{"ENV DECAY","E DEC"},{"ACCENT","ACC"},{"ENERGY","NRG"},
        {"COMPRESSOR","COMP"},{"DISTORTION","DIST"},{"CONVOLUTION","CONV"},{"GALAXY","GAL"},
        {"BYPASS","BYP"},{"SEQ GATE","GATE"},{"EVOLUTION","EVOL"},{"MODEL MORPH","MORPH"},
        {"CONFIG","CFG"},{"GROOVE","GRV"},{"BOTH","BOTH"},{"LIBRARY","LIB"},{"MODULES","MODS"},
        {"EXPAND","WIDE"},{"RESTORE","BACK"},{"ARRANGE","ARR"},{"RECORDING","REC"},
        {"EQ GRAPH","EQ"},{"SNAPSHOT","SNAP"},{"CAPTURE","SNAP"},{"CONTINUITY","CONT"},
        {"GRAVITY","GRAV"},{"SUSTAIN","SUST"},{"R4 VARIANT","R4 Y"},{"FREEZE","FRZ"},
        {"AUTO BPM","AUTO"},{"SF BPM","BPM"},{"AUTO 16","A16"},{"EXPORT","SAVE"},
        {"ORIGIN","ORIG"},{"BRANCH","BRNCH"},{"IMPORT","AUDIO"},{"BROKEN","BRKN"},
        {"MUTE SEQUENCE","MUTE"},{"NOTE REC","REC"},{"LIVE INPUT","INPUT"},{"<   NUDGE","< NUD"},
        {"NUDGE   >","NUD >"},{"< PAGE","< PG"},{"PAGE >","PG >"},{"<   BACK","BACK"},
        {"ALL EFFECTS","ALL"},{"SEARCH BY NAME","FIND"},{"RECENT","NEW"},{"FAVORITES","FAV"},
        {"ARCHIVE","ARCH"},{"RENAME","NAME"},{"CANCEL","CANC"},{"DELETE","DEL"},
        {"POCKETS","PKTS"},{"AUDIO, MIDI  +  CONTROLLER SETUP","SETUP"},{"FULL SCREEN","FULL"},
        {"NEXT CAMERA     /     V","CAM"},{"FOLLOW CONTROLS     /     M","TRACK"},
        {"VIEW LOCKED     /     K","LOCK"},{"FREE CAMERA     /     K","FREE"},
        {"EARLIER","<MOVE"},{"LATER","MOVE>"},{"TAKE OUT","DEL"},{"TO STACK","STACK"},{"AMP ATTACK","ATK"},
        {"COPY BEFORE","<COPY"},{"COPY AFTER","COPY>"},{"OPEN MODULE RACK","RACK"},{"FULL EDITOR","EDIT"},
        {"FULL ARRANGEMENT","SONG"},{"BACK TO DECK","BACK"},{"OPEN FULL LIBRARY","LIB"},
        {"EDIT THIS PART","EDIT"},{"SNAPSHOT BROWSER","LIB"},{"MODULE RACK","RACK"},{"ARRANGEMENT","ARR"},
        {"SAVE CONTROL","SAVE"},{"SAVE STACK","STORE"},{"PREPARE CUE","CUE"},{"UPDATE SAVED","UPD"},
        {"HOLD TO CLEAR","CLEAR"},{"NEXT STACK","STACK"},{"TAKE PENDING","WAIT"},{"TAKE CUE","TAKE"},
        {"FADERS  +  STACKS","LIVE"},{"SAVED CONTROLS","SAVED"},{"MARK FAVORITE","FAV"},{"FAVORITE","FAV"},
        {"COPY CURRENT","COPY"},{"OPEN SELECTION","OPEN"},{"LOAD SELECTION","LOAD"},{"TYPE A NAME   |","FIND|"},
        {"KEEP LEARN","KEEP"},{"CUE IN PHONES","CUE"},{"STOP CUE","STOP"},{"RECALL","LOAD"},
        {"< PREV","<PREV"},{"NEXT >","NEXT>"},{"<    PREV","<PREV"},{"NEXT    >","NEXT>"},
        {"3D OFF","3D -"},{"ORIGINAL BANKS","BANKS"},{"ORIGINAL LIBRARY  +  ONLINE","LIB"},
        {"ORIGINAL MODULES","MODS"},{"ORIGINAL POCKETS","PKTS"},{"ORIGINAL ARRANGEMENT","ARR"},
        {"RESET LOUDNESS","RESET"},{"MIX     /     OUTPUT","MIX"},{"FINISH","FIN"}
    };
    auto it=labels.find(s);if(it!=labels.end()){out=it->second;return true;}
    auto is=[&](String v){out=v;return true;};
    if(s.startsWith("+")){
        if(s.contains("SNAPSHOT"))return is("+SNAP");
        if(s.contains("BREAK"))return is("+BRK");
        if(s.contains("AFTER"))return is("+ >"+s.getLastCharacters(2));
        if(s.contains("STACK"))return is("+ S"+s.getLastCharacters(2));
        if(s.contains("ARRANGEMENT"))return is("+ ARR");
        if(s.contains("NEW"))return is("+ NEW");
    }
    if(s.startsWith("ARM "))return is("A "+s.fromLastOccurrenceOf(" ",false,false).substring(0,3));
    if(s.startsWith("STACK "))return is("S "+s.fromLastOccurrenceOf(" ",false,false));
    if(s.startsWith("MACRO "))return is("M "+s.fromLastOccurrenceOf(" ",false,false));
    return false;
}
static String legend(String s){
    String out;
    if(known(s,out))return out;
    return s.trim().substring(0,5).trimEnd();
}
static String pinParam(const juce::StringPairArray& pins,const String& key,int slot){
    static const char* forge[]={"fg_attack","fg_punch","fg_hold","#7"};
    return pins.getValue(key+String(slot),key.contains("_fg_tune_")?String(forge[slot]):"#"+String(slot));
}
static void lamp(juce::Graphics& g,float x,float y,Colour c){
    if(c==fire||c==ice||c==green||c==yellow||c==red){g.setColour(c.withAlpha(.13f));g.fillEllipse(x-10,y-10,20,20);}
    g.setColour(black);g.fillEllipse(x-7,y-7,14,14);
    g.setColour(c);g.fillEllipse(x-5,y-5,10,10);
    g.setColour(paper.withAlpha(.4f));g.fillEllipse(x-3,y-4,4,3);
}
}
void Screen::jumboDial(G& g,R r,float v,String name,Colour c,bool led){
    if(!vis(g,r))return;
    float x=r.getCentreX(),y=r.getCentreY()-10;
    if(recording){
        skin.recordKnob(x,y,40,knobCtl,Parts::kPointer,0,c,0,v,-1);return;
    }
    if(led)gs::lamp(g,x,y-38,dialMark.isTransparent()?c:dialMark);
    if(!three&&!printing){
        // (R8) A soft light from under the knob, as far round as the knob is turned, in its lane's colour (Wiley, Dec 21: "a
        // very subtle underglow that indicates the knob position... like a very soft light leaking out from underneath the
        // knob. For glides, indicate with a slow pulsing and a white dot for its end target."). Wide and faint, then narrower
        // and a little less faint: three strokes stand in for a blur.
        const bool gliding=knobCtl>=0&&knobCtl<cx::kCount&&eng.isGliding(knobCtl);
        const float from=-2.475f,to=4.95f*(juce::jlimit(0.f,1.f,v)-.5f);
        const float beat=gliding?.55f+.45f*std::sin(float(gs::now()%2000u)*.0031416f):1.f;
        if(to>from+.02f){
            // (R9.2) Wiley, Dec 22: "a little more subtle and a thinner line that doesn't extand as far outside the knob":
            // it stood 10 units past the cap's edge at its widest (31 out, 15 wide); now 6 (30 out, 8 wide), and fainter.
            juce::Path arc;arc.addCentredArc(x,y,30,30,0,from,to,true);
            const float wide[]={8,5,3},faint[]={.04f,.06f,.09f};
            for(int i=0;i<3;i++){
                g.setColour(c.withAlpha(faint[i]*beat));
                g.strokePath(arc,juce::PathStrokeType(wide[i],juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
            }
        }
        if(gliding){
            const float at=4.95f*(juce::jlimit(0.f,1.f,eng.target(knobCtl))-.5f);
            g.setColour(gs::paper);g.fillEllipse(x+std::sin(at)*34-3.5f,y-std::cos(at)*34-3.5f,7,7);
        }
        g.setColour(juce::Colours::black.withAlpha(.55f));g.fillEllipse(x-29,y-24,59,61);
        g.setGradientFill(juce::ColourGradient(Colour(0xff393939),x-14,y-28,Colour(0xff090a0c),x+10,y+25,false));
        g.fillEllipse(x-28,y-28,56,56);
        g.setColour(Colour(0xff545455));g.drawEllipse(x-28,y-28,56,56,1);
        float a=4.95f*(juce::jlimit(0.f,1.f,v)-.5f),dx=std::sin(a),dy=-std::cos(a);
        g.setColour(gs::paper);g.drawLine(x+dx*6,y+dy*6,x+dx*25,y+dy*25,5);
    }
    gridText(g,R(r.getX(),y+32,r.getWidth(),25),gridName(name,r.getWidth(),19,true),19,gs::paper);
}
void Screen::jumboRead(G& g,R r,const String& text){
    if(recording||!vis(g,r))return;
    auto font=face(BinaryData::B612MonoRegular_ttf,BinaryData::B612MonoRegular_ttfSize,25,0);
    textRaw(g,text,r,font,Colour(0xffffc03a),juce::Justification::centred);
}
void Screen::gridBar(G& g){
    using namespace gs;
    R bar(12,4,2192,78);
    if(off(g,bar))return;
    gridPad(g,bar,base);
    R badge(27,17,255,52);
    gridPad(g,badge,mid);
    // Single-stroke engraving in the style of a routed aircraft nameplate.
    if(!recording){
        juce::Path mark;
        auto stroke=[&](int i,std::initializer_list<int> pts){
            bool first=true;
            for(int p:pts){
                float x=65+27*i+7*(p%3),y=33+10*(p/3);
                if(first)mark.startNewSubPath(x,y);else mark.lineTo(x,y);
                first=false;
            }
        };
        if(mini::on){stroke(0,{6,0,4,2,8});stroke(1,{1,7});stroke(2,{6,0,8,2});stroke(3,{1,7});stroke(4,{3,5});stroke(5,{2,8,6,3});}
        else{
        stroke(0,{2,8,6,3});stroke(1,{0,6,8,2});stroke(2,{6,0,4,2,8});
        stroke(3,{6,0,1});stroke(3,{3,4});stroke(3,{6,7});
        for(float y:{33.f,43.f}){mark.startNewSubPath(153,y);mark.cubicTo(162,y,162,y+10,153,y+10);}
        stroke(4,{0,2,8,6,0});stroke(5,{3,5});stroke(6,{2,8,6,3});
        }
        juce::PathStrokeType bit(2.7f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded);
        const float in=mini::on?13.f:0.f;       // (one letter fewer)
        g.setColour(black);g.strokePath(mark,bit,juce::AffineTransform::translation(in,-2));
        g.setColour(paper);g.strokePath(mark,bit,juce::AffineTransform::translation(in,0));
    }
    if(!recording)for(float x:{43.f,266.f}){
        g.setColour(line);g.fillEllipse(x-9,34,18,18);
        g.setColour(black);g.drawLine(x-5,48,x+5,38,3);
    }
    gridKey(g,{301,17,75,52},"",sAppMenu);
    if(!recording){g.setColour(paper);for(int i=0;i<3;i++)g.fillRect(323,32+i*10,31,3);}
    if(ses.learning<0&&ses.arrEdit<0&&desk==dClosed)gridKey(g,{465,17,112,52},"NEW",aNewTrack,0,false,paper,hAct);
    else gridKey(g,{465,17,112,52},"GRID",sHome);
    gridKey(g,{600,17,140,52},"MODULES",sModules,0,studioMode==sModules);
    if(!mini::on)gridKey(g,{764,17,140,52},"ARRANGE",sArrange,0,studioMode==sArrange);
    gridKey(g,{mini::on?764.f:928.f,17,140,52},"LIBRARY",sLibrary,0,studioMode==sLibrary);
    if(mini::on)gridKey(g,{928,17,140,52},"NOTES",aNotes,0,ses.recallNotes,yellow,hAct);        // (the PBF4's own key, whose place the box has)
    gridKey(g,{1156,17,121,52},eng.isRunning()?"STOP":"PLAY",aRun,0,eng.isRunning(),green,hAct);
    bool rec=recorder&&recorder->recording();
    gridKey(g,{1300,17,122,52},rec?"HOLD":"REC",aRec,0,rec,red,hAct);
    if(rec&&mouseIsDown&&drag.kind==hAct&&drag.a==aRec){g.setColour(paper);g.fillRect(R(1300,67,122.f*std::min(1.f,(gs::now()-drag.t0)/700.f),3));}
    int beat=std::max(0,int(std::floor(eng.songPos()*4)));
    // (R7.1) The key beside the tempo (Wiley, Dec 21: "I would like to add the Key display in the top bar next to the
    // bpm."): read and dragged as the original bar's KEY is. The song's place and the tempo move left to make room.
    R time(1430,15,192,56),bpm(1632,15,200,56),key(1842,15,150,56);
    gridPad(g,time,black);gridPad(g,bpm,black);gridPad(g,key,black);
    jumboRead(g,time,String(beat/16+1).paddedLeft('0',3)+"."+String(beat/4%4+1)+"."+String(beat%4+1));
    jumboRead(g,bpm,String(eng.tempo(),1)+" BPM");
    jumboRead(g,key,"KEY "+eng.valueText(cx::kKey));
    if(seen(g,bpm))lastShown[cx::kTempo]=shownOf(cx::kTempo);
    if(seen(g,key))lastShown[cx::kKey]=shownOf(cx::kKey);
    hit(bpm,hKnob,cx::kTempo,0);
    hit(key,hRead,cx::kKey,0);
    gridKey(g,{2000,17,172,52},"SNAPSHOT",aSnapshot,0,false,paper,hAct);
}
void Screen::jumboFoot(G& g){
    using namespace gs;
    R foot(16,1301,2184,116);
    if(off(g,foot))return;
    gridPad(g,foot,base);
    gridKey(g,{34,1312,153,42},"MASTER",sOutput,0,masterVisible(),ice);
    gridKey(g,{34,1362,153,42},"FINISH",aFinish,0,eng.finish()>.5f,fire,hAct);
    for(int i=0;i<9;i++){
        int ctl=i<5?cx::kMaster+i:cx::kBus+i-5;
        float x=i<5?276+108*i:1052+108*(i-5);
        gridDial(g,{x-51,1307,102,102},ctl,eng.control(ctl).label,paper,0);
    }
    gridKey(g,{413,1311,35,32},"C",sTarget,2);
    gridKey(g,{815,1333,130,48},"DRUM BUS",sTarget,1);
    gridKey(g,{957,1333,41,48},"C",sTarget,1);
    R meter(1468,1312,577,92);
    gridPad(g,meter,black);
    float dbs=eng.lufs.load();
    jumboRead(g,meter.withHeight(58),gs::db(dbs)+" LUFS");
    if(!recording&&vis(g,meter))for(int i=0;i<54;i++){
        g.setColour(dbs>-54+i?(i>=50?red:i>=42?yellow:green):line);
        g.fillRect(1487+i*10,1376,7,15);
    }
    gridKey(g,{2080,1313,92,92},"KILL",sKill,0,true,killPressed?paper:Colour(0xffff433b));
    if(ses.faultLit())gridText(g,{1379,1331,87,48},"FAULT",18,red);
    if(ses.learning>=0||ses.arrEdit>=0||ses.printing()){
        gridPad(g,meter,base);
        if(ses.printing())gridKey(g,meter.reduced(12),"CANCEL",aArrPrint,0,false,red,hAct);
        else{
            bool learning=ses.learning>=0;
            gridText(g,meter.removeFromLeft(225),learning?"LEARN":"EDIT",22,yellow);
            gridKey(g,meter.removeFromLeft(170).reduced(7,18),"DROP",sExit,learning?aLearnDrop:aEditDrop,false,red);
            gridKey(g,meter.reduced(7,18),"KEEP",sExit,learning?aLearnKeep:aEditKeep,true,green);
        }
    }else if(gridNote.isNotEmpty() && gs::now()-gridNoteAt<3200){
        gridPad(g,meter,base);gridText(g,meter.reduced(8),gridNote,18,paper);
    }
}
void Screen::jumboMenu(){
    juce::PopupMenu m,views,out,session;
    views.addItem(1,"Grid    F1");views.addItem(2,"Both lanes    F2");
    views.addItem(3,"EQ");views.addItem(4,"Groove");views.addItem(5,"EQ + Groove");
    views.addItem(6,"Pockets");views.addItem(7,"Follow / pin analyzer bank");
    out.addItem(8,"Master");out.addItem(9,"Phones",true,eng.phones());
    out.addItem(10,"Reset loudness");out.addItem(11,"Full panic");
    session.addItem(12,"Setup");session.addItem(13,"Tools    B");session.addItem(14,"3D    3",true,wantThree);
    session.addItem(15,"Fullscreen");
    m.addSubMenu("View",views);m.addSubMenu("Audio",out);m.addSubMenu("Settings",session);
    m.addItem(16,"Key, glide and fill");
    juce::Component::SafePointer<Screen> safe(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),[safe](int n){
        if(!safe||!n)return;
        auto& s=*safe.getComponent();
        switch(n){
            case 1:s.gridAction(sPerform);break;case 2:s.gridAction(sDesign);break;
            case 3:case 4:case 5:s.gridAction(n==3?sEq:n==4?sGr:sBoth,s.eqSide);break;
            case 6:s.gridAction(sGo,pPockets);break;case 7:s.gridAction(sVisible,s.eqSide);break;
            case 8:s.gridAction(sOutput);break;case 9:s.act(aPhones);break;
            case 10:s.act(aLufsReset);break;case 11:s.act(aPanic);break;
            case 12:s.act(aAudio);break;case 13:case 16:s.gridAction(sTools);break;
            case 14:s.gridAction(sStage);break;case 15:s.act(aFull);break;
        }
    });
}
String Screen::pinKey(int l) const {
    const auto* id=eng.laneKnob(l,0).param;
    return "lane"+String(l)+"_"+String(id?id:"base").retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")+"_";
}
void Screen::jumboPinMenu(int l,int slot){
    const auto key=pinKey(l);
    juce::PopupMenu menu,bank,engine;
    menu.addItem(1,"Restore default");
    for(int k=0;k<kLaneKnobs;k++)bank.addItem(10+k,eng.control(cx::lane(l,k)).label);
    menu.addSubMenu("Lane",bank);
    auto options=eng.setupParamsAll({0,l,0});
    std::map<String,juce::PopupMenu> groups;
    for(size_t j=0;j<options.size();j++){
        auto& sp=options[j];
        if(!sp.away && (sp.kind==Kind::Knob||sp.kind==Kind::Bipolar||sp.kind==Kind::Toggle))
            groups[sp.group.isEmpty()?String("Engine"):sp.group].addItem(100+int(j),sp.name);
    }
    for(auto& pair:groups)menu.addSubMenu(pair.first,pair.second);
    juce::Component::SafePointer<Screen> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition(),[safe,key,options,l,slot](int n){
        if(!safe||!n||safe->pinKey(l)!=key)return;
        auto& pins=safe->ses.jumboPins;
        if(n==1)pins.remove(juce::StringRef(key+String(slot)));
        else pins.set(key+String(slot),n>=100?options[size_t(n-100)].id:"#"+String(n-10));
        safe->ses.touch();safe->repaint();
    });
}
void Screen::jumboPins(G& g,R row,int l){
    if(off(g,row))return;
    auto id=pinKey(l);
    Engine::SetupPage params;
    bool loaded=false;
    const auto w=row.getWidth()/(mini::on?5:4);
    if(mini::on){const int dry=cx::lane(l,cx::kDry);gridDial(g,row.withWidth(w).translated(w,0),dry,eng.control(dry).label,gs::hue(Session::bankOf(l)),52);}      // (beside the send: what of the lane goes straight to the mix)
    for(int i=0;i<4;i++){
        R rect=row.withWidth(w).translated((mini::on&&i>0?i+1:i)*w,0);
        String name=gs::pinParam(ses.jumboPins,id,i);
        if(mini::on&&i==0){        // (SEND A is on the mixers, which Mini-J has not: here it is the first of these)
            const int ctl=cx::lane(l,cx::kSendA);
            gridDial(g,rect,ctl,eng.control(ctl).label,gs::hue(Session::bankOf(l)),52);
            continue;
        }
        auto colour=gs::hue(Session::bankOf(l));
        if(name.startsWithChar('#')){
            int ctl=cx::lane(l,juce::jlimit(0,kLaneKnobs-1,name.substring(1).getIntValue()));
            gridDial(g,rect,ctl,eng.control(ctl).label,colour,52);
        }else{
            Engine::SetupParam sp;
            if(!loaded){params=eng.setupPage({0,l,0});loaded=true;}
            auto it=std::find_if(params.list.begin(),params.list.end(),[&](auto& item){return item.id==name;});
            if(it!=params.list.end())sp=*it;
            if(it!=params.list.end()||(name.startsWith("m")&&eng.setupParamOf({0,l,0},name,sp))){
                knobCtl=-1;jumboDial(g,rect,sp.value,sp.name,colour);
                hit(rect,hStudio,sPin,l*4+i);
            }else gridKey(g,rect.reduced(7,34),"PIN",sPinPick,l*4+i);
        }
    }
}
void Screen::jumboPanel(G& g,R r,int sd){
    using namespace gs;
    auto& bank=ses.banks[(size_t)sd];int l=bank.target;
    gridPad(g,r,base);r.reduce(9,6);
    auto header=r.removeFromTop(57);
    gridLaneLabel(g,sd,false);
    if(eng.rh[l].source.load()>=0)
        gridKey(g,header.removeFromRight(62).reduced(2,6),"RH",sRhTask,l*32+14,false,ice);

    r.removeFromTop(16);
    auto bottom=colRect[sd].reduced(7,6).withTrimmedTop(44);
    auto pins=bottom.withTop(bottom.getBottom()-bottom.getHeight()/4);
    pins.setX(r.getX());pins.setWidth(r.getWidth());
    jumboPins(g,pins,l);
    auto board=r.withBottom(pins.getY()-17);
    gridSteps(g,board,sd,false);
}

void Screen::gridLaneLabel(G& g,int sd,bool open){
    // Fixed in case coordinates even as the right inspector grows to the left.
    R a(sd?1845:26,96,171,40);
    gridText(g,a.reduced(8,0),gs::title(ses.banks[sd].target),21,gs::paper,-1);
    gridText(g,a.removeFromRight(38),open==bool(sd)?">":"<",24,gs::hue(sd));
    hit(R(sd?1845:26,96,171,40),hStudio,open?sHome:sExpand,sd);
}

void Screen::stepLamp(G& g,R cell,const Pattern& pat,int sd,int i,bool hot){
    if(recording||!vis(g,cell))return;
    const auto& bank=ses.banks[sd];
    int lane=bank.target;
    auto& st=pat.steps[(size_t)i];
    float vel=juce::jlimit(0.f,1.f,(st.on?st.vel:0.f)+ses.stepVelPush(lane,i));
    const bool on=st.on||vel>=.005f;
    int tie=on?-1:seqx::tieOver(pat,i);
    if(tie>=0)vel=pat.steps[(size_t)tie].vel;
    bool selected=bank.seq&&bank.seqChosen==i;
    Colour c=on?hueColour(seqx::hueOf(st,ses.keyRoot(),eng.laneFollowsKey(lane),eng.lanePlaysNotes(lane))):
        tie>=0?gs::paper:hot||selected?gs::red:gs::line;
    if(!hot&&(on||tie>=0))c=c.withMultipliedBrightness(selected?.90f:.30f+.40f*vel);
    float x=cell.getCentreX(),y=cell.getCentreY();
    if(hot){
        g.setGradientFill(juce::ColourGradient(c.withAlpha(.92f),x,y,c.withAlpha(0.f),x+15,y,true));
        g.fillEllipse(x-15,y-15,30,30);
        g.setColour(c);g.fillEllipse(x-7,y-7,14,14);
        g.setColour(c.interpolatedWith(gs::paper,.78f));g.fillEllipse(x-4,y-4,8,8);
    }else gs::lamp(g,x,y,c);
}

void Screen::gridSteps(G& g,R board,int sd,bool compact){
    using namespace gs;
    gridPad(g,board,black);
    if(off(g,board))return;
    keepColour(board);
    auto& bank=ses.banks[sd];
    const int l=bank.target;
    auto pat=ses.pattern(l);
    int len=std::clamp(pat.length,1,kMaxSteps);
    int rows=compact?4:16;
    if(collect){
        ledArea[sd]=board;
        if(ledLane[sd]!=l||ledPage[sd]!=bank.seqPage){
            ledLane[sd]=l;ledPage[sd]=bank.seqPage;
            ledFirst[sd]=bank.seqPage/rows*rows;
        }
        ledFirst[sd]=std::clamp(ledFirst[sd],0,std::max(0,(len+15)/16-rows));
    }
    int first=compact?ledFirst[sd]*16:0;
    // Read the transport at paint time. The invalidation timer can lag playback.
    const int playing=eng.isRunning()?int(juce::int64(std::floor(eng.songPos()/kStepBeats))%len):-1;
    board.reduce(12,18);
    const float w=board.getWidth()/17.5f,h=board.getHeight()/(rows+(rows/4-1)*.5f);
    for(int i=0;i<rows*16;i++){
        int col=i%16,row=i/16;
        R cell(board.getX()+(col+col/4*.5f)*w,board.getY()+(row+row/4*.5f)*h,w,h);
        if(collect)ledCells[sd][first+i]=cell;
        int step=(first+i)%len;
        if(compact && first+i<len && step/16==bank.seqPage && !recording && vis(g,cell)){
            g.setColour(hue(sd).withAlpha(.12f));g.fillRoundedRectangle(cell.withSizeKeepingCentre(w,24),3);
        }
        if(first+i>=len){
            if(!recording&&vis(g,cell)){
                auto& s=pat.steps[(size_t)step];
                gs::lamp(g,cell.getCentreX(),cell.getCentreY(),s.on?hue(sd).withMultipliedBrightness(.42f):line);
            }
        }else stepLamp(g,cell,pat,sd,step,playing==step);
        hit(cell,hStudio,sLamp,sd*256+first+i);
    }
}

void Screen::gridEncoders(G& g,R body,int sd){
    auto& bank=ses.banks[sd];
    int l=bank.target;
    auto pat=ses.pattern(l);
    int len=std::clamp(pat.length,1,kMaxSteps);
    int pg=std::clamp(bank.seqPage,0,(len-1)/16);
    const int playing=eng.isRunning()?int(juce::int64(std::floor(eng.songPos()/kStepBeats))%len):-1;
    seqLast[sd]=playing;
    const float w=body.getWidth()/4,h=body.getHeight()/4;
    for(int e=0;e<16;e++){
        int i=pg*16+e;
        R cell(body.getX()+w*(e%4),body.getY()+h*(e/4),w,h);
        if(collect)encCells[sd][e]=cell;
        if(i>=len){gridText(g,cell,"-",18,gs::line);continue;}
        hit(cell,hBankCell,sd,e);
        if(!vis(g,cell))continue;
        const auto& st=pat.steps[(size_t)i];
        float v=juce::jlimit(0.f,1.f,(st.on?st.vel:0.f)+ses.stepVelPush(l,i));
        const bool chosen=i==bank.seqChosen;
        if(chosen)gridPad(g,cell.reduced(3,1),gs::hue(sd).withAlpha(.18f));
        // (R7) The step playing is shown by its lamp alone, as on the EN16 (Wiley, Dec 21: "the step sweep on the screen
        // e16s have a weird colored square that sweeps... it should just be the LEDs that show this."). A tinted cell and a
        // filled name plate swept with it.
        const auto accent=gs::hue(sd);
        float y=cell.getCentreY()-7;
        R dot=cell.withSizeKeepingCentre(24,24).withCentre({cell.getCentreX(),y-36});
        stepLamp(g,dot,pat,sd,i,i==playing);
        knobCtl=-1;
        jumboDial(g,cell.translated(0,3),v,{},gs::hue(sd),false);
        String label=gs::two(i+1);
        if(st.on && eng.lanePlaysNotes(l))label+=" "+Session::noteSays(st,ses.keyMoves(l));
        else if(st.on)label+=" "+String(juce::roundToInt(100*v));
        if(st.ratchet>1)label+=" x"+String(st.ratchet);
        R name(cell.getX()+6,y+29,w-12,20);
        gridText(g,name,label,17,chosen?accent:gs::paper);
    }
}
