// Grid Studio. The surface and editors share JUCE Screen's picking, gesture handlers,
// message timer and Skin / Parts recording path. The layout has no sound model.
namespace gs
{
    const Colour black (0xff0a0c0f), base (0xff101b21), mid (0xff19242b), line (0xff3d4349),
                 paper (0xfff0eee7), dim (0xffa5adb5), fire (0xffff921b), ice (0xff2ae4e9),
                 red (0xffff575b), green (0xff99e69c), yellow (0xffffd84a);
    const Colour slots[4] = {red,fire,yellow,green};
    static Colour hue(int b) { return b == 0 ? fire : ice; }
    static String two(int n) { return String(n).paddedLeft('0',2); }
    static String title(int l) { return l>=0 && l<kLanes ? two(laneNumber(l)) + "   " + lanes()[(size_t)l].name : String("12   MSTR"); }
    static juce::uint32 now() { return juce::Time::getMillisecondCounter(); }
    static String db(float v) { return v < -80.0f ? String("-") : String(v,1); }
}
#include "Jumbo.inc"
void Screen::gridText(G& g,R r,const String& s,float ht,Colour c,int pos)
{
    if (recording || !vis(g,r) || s.isEmpty()) return;
    auto f=face(BinaryData::B612Regular_ttf,BinaryData::B612Regular_ttfSize,ht*.84f,.025f);
    const auto just=pos<0?juce::Justification::centredLeft:pos>0?juce::Justification::centredRight:juce::Justification::centred;
    String t=s;
    // (R7) its width is measured once and kept (gridTw): every name on the deck was shaped twice on every paint to
    // learn that it fitted, which it nearly always does.
    const float w0=gridTw(ht,t);
    if (w0>r.getWidth()) f=f.withHeight(std::max(ht*.77f,ht*r.getWidth()/w0));
    if (w0>r.getWidth() && tw(f,t)>r.getWidth()) {
        int n=(int)(r.getWidth()/tw(f,t)*t.length());
        while(n>0 && tw(f,t.substring(0,n)+"...")>r.getWidth())--n;
        t=t.substring(0,n)+"...";
    }
    textRaw(g,t,r,f,c,just);
}
// (R7) The name a place shows (Wiley, Dec 21: "5 letter limit should only apply to the knob labels"). A knob: its short
// legend where it has one of its own; a name with none (a control of CONFIG's, a macro he named) in full if that fits, and
// cut to five letters only where nothing else will go in. Anything else (a key, a tab, an insert's name, a slider): its
// whole name where it fits, the short one where it does not.
String Screen::gridName(const String& label,float width,float ht,bool knob) const
{
    String brief;
    const bool has=gs::known(label,brief);
    const bool fits=gridTw(ht,label)<=width/.80f;        // (gridText narrows a name by up to a fifth before it cuts it)
    if(knob)return has?brief:fits?label:gs::legend(label);
    return fits?label:gs::legend(label);
}
float Screen::gridTw(float ht,const String& s) const
{
    std::string key=std::to_string(juce::roundToInt(ht*100))+':'+s.toStdString();
    if(const auto it=gridWidths.find(key);it!=gridWidths.end())return it->second;
    if(gridWidths.size()>6000)gridWidths.clear();
    const float w=juce::GlyphArrangement::getStringWidth(face(BinaryData::B612Regular_ttf,BinaryData::B612Regular_ttfSize,ht*.84f,.025f),s);
    gridWidths[key]=w;
    return w;
}
void Screen::gridPad(G& g,R r,Colour c)
{
    if(recording||!vis(g,r))return;
    g.setGradientFill(juce::ColourGradient(c.brighter(.032f),r.getX(),r.getY(),c.darker(.20f),r.getX(),r.getBottom(),false));g.fillRoundedRectangle(r,6);
    g.setColour(gs::line.withAlpha(.58f));g.drawRoundedRectangle(r.reduced(.5f),6,1);
}
// (R7) A pad on a plate. The stage is given the plate; the flat screen is given the pad alone, which covers it: the
// plate's picture was drawn, scaled, under every pad and never seen.
void Screen::gridPlate(G& g,R r,Colour c)
{
    if(recording){panel(g,r,col::putty);return;}
    gridPad(g,r,c);
}
void Screen::gridKey(G& g,R r,const String& label,int a,int b,bool on,Colour colr,int kind)
{
    if (!recording && vis(g,r)) {
        auto bg=on?colr:Colour(0xff222322);
        g.setColour(gs::black.withAlpha(.7f));g.fillRoundedRectangle(r.translated(0,3),6);
        g.setGradientFill(juce::ColourGradient(bg.brighter(.13f),r.getX(),r.getY(),bg.darker(.24f),r.getX(),r.getBottom(),false));
        g.fillRoundedRectangle(r,5);
        g.setColour(on?colr:Colour(0xff53504b));g.drawRoundedRectangle(r.reduced(.75f),5,1);
        // Preserve user names, entered search terms and live values.
        const bool data=kind==hArrTrans||kind==hArrPart||kind==hArrMorph||kind==hArrBars||kind==hArrFill||kind==hTieEd||
            (kind==hStudio&&(a==sSlot||a==sKnob||a==sStopPick||a==sSelectChip||(a==sSearch&&query.isNotEmpty())))||
            (kind==hAct&&a>=aTransBars&&a<=aTransBars+5);
        gridText(g,r.reduced(4,0),data?label:gridName(label,r.getWidth()-8,r.getHeight()>36?20:17,false),r.getHeight()>36?20:17,on?gs::black:colr);
    }
    if(kind==hAct&&(a==aClearKnob||a==aNewTrack)&&holdFill(a)>0){
        g.setColour(gs::red);g.fillRect(r.withTop(r.getBottom()-5).withWidth(r.getWidth()*holdFill(a)));
    }
    if(kind>0)hit(r,kind,a,b);
}
void Screen::gridLevel(G& g,R r,float db,Colour c)
{
    if(!vis(g,r))return;
    g.setColour(gs::black);g.fillRoundedRectangle(r,2);
    auto h=juce::jlimit(0.f,1.f,(db+60)/66)*r.getHeight();
    g.setColour(db>0?gs::red:c);g.fillRoundedRectangle(r.withTop(r.getBottom()-h),2);
}
void Screen::gridFader(G& g,R r,float v,Colour colr)
{
    float mx=r.getCentreX(),y=r.getY()+14,b=r.getBottom()-14,cy=b-(b-y)*v;
    if(!vis(g,r))return;
    for(int k=0;k<=20;k++){
        float p=y+(b-y)*k/20.f;
        g.setColour(gs::dim.withAlpha(k%5==0?.64f:.25f));
        g.fillRect(R(mx-(k%5==0?22.f:15.f),p, k%5==0?44.f:30.f,1.5f));
    }
    g.setColour(gs::black);g.fillRoundedRectangle(R(mx-5,y-4,10,b-y+8),4);
    R capR(mx-23,cy-13,46,26);
    key(g,capR,col::white,2.f);
    g.setColour(gs::black);g.fillRect(R(mx-19,cy-1,38,2));
}
void Screen::gridDial(G& g,R r,int ctl,const String& label,Colour c,int size)
{
    const auto& param=eng.control(ctl);
    float v=shownOf(ctl);
    if(seen(g,r))lastShown[(size_t)ctl]=v;
    knobCtl=ctl;knobLight=c;
    jumboDial(g,r,v,label,c,size!=0);       // (R8: a glide is said by the underglow's pulse and a white dot at its end, not by a green knob)
    knobCtl=-1;
    hit(r.reduced(3,2),param.kind==Kind::Toggle?hToggle:param.kind==Kind::Hold?hHold:hKnob,ctl,0);
}
void Screen::gridNotice(const String& t){gridNote=t;gridNoteAt=gs::now();say(t);}
void Screen::setStudio(bool on,String workspace)
{
    if(desk!=dClosed)gridOpen(dClosed);
    studio=on;gridVisited|=on;
    faderWatch.enable(on);
    if(on) {
        if(page!=pMain)setPage(pMain);
        if(!banksOn)setBanksView(true);
        setDark(true);setLit(true);
        if(workspace.isNotEmpty()){
            studioMode=workspace=="modules"?sModules:workspace=="arrange"?sArrange:workspace=="library"?sLibrary:
              workspace=="design"||workspace=="groove"||workspace=="wide"||workspace=="both"?sDesign:sPerform;
            lowView=workspace=="groove";dualMeter=workspace=="both";
            wideSide=workspace=="wide"?0:-1;spread=wideSide==0?1.f:0.f;
            if(workspace=="master")gridMaster(true);

            if(workspace=="seq"){ses.seqSet(0,true);ses.seqSet(1,true);}
            if(workspace=="output"){gridMaster(true);studioMode=sDesign;}
            if(workspace=="rabbit" || workspace=="motion" || workspace=="shape" || workspace=="attack" || workspace=="source"){
                studioMode=sDesign;
                wideSide=0;spread=1.f;syncBanks();sideTo(0);
                if(workspace=="rabbit"){int dest=ses.banks[0].target;if(dest>=0 && dest<kLanes)rhOpen[dest]=true;}
                cfgView=workspace=="motion"?3:workspace=="source"?1:2;
                if(workspace=="attack") ses.setupByHand(cfg,"fg_attack",eng.plainPlace(cfg,"fg_attack",65.f));
                cfgSeek=-1;
            }
            if(workspace=="browser"||workspace=="library")gridOpen(dBrowser);
            if(workspace=="rack"||workspace=="stacks"||workspace=="modules"){gridOpen(dRack);if(workspace=="stacks")selKnob=4;}
            if(workspace=="timeline"||workspace=="arrange")gridOpen(dSong);
            if(workspace=="pockets")gridOpen(dSpace);
            if(workspace=="tools")gridOpen(dTools);
            slideNow=slideEnd=pairedColumns()?1.f:0.f;
        }
    }
    hits.clear(); cfgStale=stash.stale=true;
    repaint();
}
void Screen::gridChoose(int mode)
{
    if(desk!=dClosed)gridOpen(dClosed);
    if(mode==sLibrary && studioMode!=sLibrary)previousWorkspace=sPerform;
    if(studioMode==sDesign && mode!=sDesign)insPick=-1;
    if(studioMode==sLibrary && mode!=sLibrary && ses.cueing()!=0)ses.cue(0);
    flySide=-1;flyingOut=false;studioMode=mode;wideSide=-1;spread=0;masterInspector=false;moveAsk=true;
    slideStart=slideNow;slideEnd=pairedColumns()?1.f:0.f;slideBegan=gs::now();
    if(mode==sArrange && selPart<0 && !ses.arrangement.empty())selPart=0;
    if(mode==sDesign && ses.banks[1].target==kLanes)eqSide=1;
}
void Screen::gridMaster(bool open)
{
    auto& right=ses.banks[1];
    masterInspector=open;
    if(open){
        pinnedBank=0;
        if(right.target!=kLanes){formerRight=right.target;prevFocus=eqSide;ses.selectTarget(1,kLanes);}
        eqSide=1; ses.eqBank=eqBankSeen=1;wideSide=-1;
    }else if(right.target==kLanes){
        ses.selectTarget(1, formerRight>=0 && formerRight<kLanes?formerRight:laneAtNumber(7));
        eqSide=prevFocus;ses.eqBank=eqBankSeen=eqSide;
    }
}
void Screen::testStudioKey(int which,int side){gridAction(which==0?sExpand:sHome,side);}
void Screen::testFrame(){if(onGridFaders)onGridFaders();gridWatchFaders();gridFrame();timerCallback();}
bool Screen::testSliding() const{return moveAsk||isUpdatePending();}
void Screen::gridFrame()
{
    if(!studioOn()||desk!=dClosed)return;
    const auto tick=juce::int64(std::floor(eng.songPos()/kStepBeats));
    for(int sd=0;sd<2;++sd){
        const auto& bank=ses.banks[sd];
        if(bank.target<0||bank.target>=kLanes)continue;
        if(!bank.seq && (studioMode!=sPerform || ledArea[sd].isEmpty()))continue;
        int len=std::clamp(ses.pattern(bank.target).length,1,kMaxSteps);
        int next=eng.isRunning()?int(tick%len):-1;
        if(next==gridHead[sd])continue;
        for(int step:{gridHead[sd],next})if(step>=0){
            if(studioMode==sPerform && !ledArea[sd].isEmpty() && !ledCells[sd][step].isEmpty())
                dirty(ledCells[sd][step].withSizeKeepingCentre(34,34));
            if(bank.seq&&step/16==std::clamp(bank.seqPage,0,(len-1)/16)){
                auto cell=encCells[sd][step%16];
                if(!cell.isEmpty())dirty(cell.expanded(0,10));
            }
        }
        gridHead[sd]=next;
    }
    gridSettle();
}
// (Grid R9) A panel opened or shut is laid out at once, as it will stand. The way there is the stage's to draw (one
// picture sliding over another: Screen::refreshStage), not a layout for every frame of it; on the flat screen there is
// no way, the panel is simply there.
void Screen::gridSettle()
{
    if(flyingOut){gridChoose(sPerform);repaint();return;}
    const float goal=wideSide==0?1.f:wideSide==1?-1.f:0.f;
    if(goal!=spread){spread=goal;moveAsk=true;hits.clear();repaint();}
    slideNow=slideEnd;
}
void Screen::gridTickUI()
{
    if(const auto gone=eng.rhMissing.exchange(0)){
        String lanesSaid;
        for(int l=0;l<kLanes;l++)if(gone&(1u<<l))lanesSaid+=(lanesSaid.isEmpty()?"":", ")+gs::two(laneNumber(l));
        gridNotice("RH BANK MISSING   /   LANE "+lanesSaid);
    }
    if(desk==dSong && followPart && ses.arrPart()>=0 && deskPage!=arrPageOf(ses.arrPart()) && !mouseIsDown){
        deskPage=arrPageOf(ses.arrPart());hits.clear();repaint();
    }
    if(pageStale && !mouseIsDown){pageStale=false;hits.clear();kbStale=true;repaint();}
    // (R8) MODULES: the chosen stack's travel follows its knob
    if(desk==dRack && Session::isStack(selKnob) && !travelRect.isEmpty()){
        const float v=eng.shown(cx::kSnap+selKnob);
        if(v!=travelWas){travelWas=v;dirty(travelRect);}
    }
    // (R8) a knob on its way somewhere pulses: its patch is painted again while it travels. And GLIDE taken on a bank's
    // first encoder (the hardware's press of it) is shown on that bank's EN16.
    if(!three)for(const auto& h:hits)if(h.kind==hKnob&&h.a>=0&&h.a<cx::kCount&&eng.isGliding(h.a))dirty(h.r.expanded(12));      // (on the stage the knobs are the stage's own, and it pulses them)
    for(int sd=0;sd<2;sd++){
        const bool on=gridGlideOn&&gridGlideOn(sd);
        if(on!=glideShown[sd]){glideShown[sd]=on;dirty(colRect[(size_t)sd]);if(three)triggerAsyncUpdate();}
    }
    if(eng.isRunning()!=wasRunning)dirty(R(1156,17,121,55));
    if(recorder&&recorder->recording()!=recWas)dirty(R(1300,17,122,55));
    if(++gridTick%2==0){
        const int beat=int(std::floor(eng.songPos()/kStepBeats));
        if(beat!=lastGridBeat){lastGridBeat=beat;dirty(R(1430,15,192,56));}
        if(recorder&&recorder->recording())dirty(R(1300,17,122,55));
        dirty(R(1376,1312,671,92));
        if(desk==dClosed && (studioMode==sPerform||studioMode==sDesign))
            for(int i=0;i<2;i++){
                int l=ses.banks[i].target;
                if(l>=0&&l<kLanes && (studioMode==sPerform?eng.rh[l].source.load()>=0&&!rhPanelOff[l]:rhOpen[l]))
                    dirty(studioSidebar[i]);
            }
        // Part changes already notify Screen through Session::onChange.
        // Between boundaries only the narrow stripe travels on the ruler.
        if(desk==dSong && ses.arrPlaying() && !songTrack.isEmpty()){
            float x=songTrack.getX()+songTrack.getWidth()*juce::jlimit(0.f,1.f,float(ses.arrPos())/(4*std::max(1,ses.arrBars())));
            if(songCursor!=x){
                for(float at:{songCursor,x})if(at>=0)
                    dirty(R(at-4,songTrack.getY()-7,8,songTrack.getHeight()+14));
                songCursor=x;
            }
        }
        if(desk==dTools && gridTick%6==0)dirty(R(755,174,728,850));
        if(desk!=dClosed){if(gridTick%10==0)dirty(R(16,1366,2184,46));return;}
        if(studioMode==sPerform)
            for(int sd=0;sd<2;++sd)if(!ledArea[sd].isEmpty()){
                auto sr=studioSidebar[sd];
                if(ses.banks[sd].seq)dirty(sr.withY(sr.getY()+55).withHeight(52));
                else if(gridTick%4==0){
                    // Engine-bound pins move in the renderer. Only setup pins need a poll.
                    for(auto& h:hits)if(h.kind==hStudio&&h.a==sPin&&sr.contains(h.r.getCentre()))dirty(h.r);
                }
            }
        if(ses.banks[1].target==kLanes && studioMode!=sDesign)dirty(studioSidebar[1].withTrimmedTop(120).withHeight(130));
        if(gridTick%10==0)dirty(R(16,1366,2184,46));
    }
}
void Screen::gridMix(G& g,R r)
{
    using namespace gs;
    if(off(g,r))return;
    const auto w=(r.getWidth()-24)/3;
    const float compact=juce::jlimit(0.f,1.f,(555-r.getHeight())/237.f);
    for(int j=0;j<3;++j) {
        R p(r.getX()+j*(w+12),r.getY(),w,r.getHeight());
        if(off(g,p))continue;
        gridPlate(g,p,gs::mid);
        auto h=p.reduced(11,5).withHeight(23);
        gridText(g,h,"EF44    /    MIX   "+two(j+1),16,dim,-1);
        gridText(g,h,"DUB",16,j==0?fire:j==2?ice:paper,1);
        float cw=(w-14)/4;
        for(int i=0;i<4;i++){
            int ix=j*4+i;
            bool master=ix==11;
            int l=master?kLanes:Session::surfaceOrder()[(size_t)ix],b=Session::bankOf(l);
            const bool sel=b>=0 && ses.banks[(size_t)b].target==l;
            auto c=hue(b);
            R a(p.getX()+7+cw*i,p.getY()+32,cw,p.getHeight()-40);
            if(sel){g.setColour(c.withAlpha(.078f));g.fillRoundedRectangle(a,4);}
            R dial=a.withHeight(104-22*compact);
            if(!master)gridDial(g,dial,cx::lane(l,cx::kSendA),"",c,52);        // (R8: every lane's knob glows in its side's colour, chosen or not)
            else{
                knobCtl=-1;knobLight=c;
                jumboDial(g,dial,eng.mixFader(Engine::kMixDub),"",line);

                hit(dial,hMixFader,Engine::kMixDub,1);
            }
            R nameR=a.withY(dial.getBottom()).withHeight(42-10*compact).reduced(3,0);
            gridKey(g,nameR,master?String("MASTER"):eng.rh[l].source.load()>=0?String("RH ")+two(laneNumber(eng.rh[l].source.load())):String(lanes()[(size_t)l].name),l,0,sel,c,hMixSel);
            const float bh=38-9*compact;
            R tr=a.withTop(nameR.getBottom()+5).withBottom(a.getBottom()-bh-5);
            const int index=master?Engine::kMixFaders:l;
            auto v=gridMixValue(index);
            if(collect)gridTracks[(size_t)index]=tr.translated(-5,0);
            if(collect&&(!recording||sheetAll))gridMixWas[(size_t)index]=v;
            gridFader(g,tr.translated(-5,0),v,sel?c:dim);
            hit(tr,hMixFader,master?Engine::kMixFaders:l,0);
            R mr(tr.getRight()-14,tr.getY()+14,6,tr.getHeight()-28);
            auto dbs=master?std::max(eng.peakL.load(),eng.peakR.load()):eng.mixDb[(size_t)l].load();
            if(collect)mixMeterRect[(size_t)ix]=mr.expanded(1);
            if(vis(g,mr))mixMeterPx[(size_t)ix]=(int)std::round(juce::jlimit(0.f,1.f,(dbs+60.f)/66.f)*mr.getHeight());
            gridLevel(g,mr,dbs,dbs>-9?yellow:green);
            auto bottom=a.withTop(a.getBottom()-bh).reduced(3,0);
            if(master) gridKey(g,bottom,"OUT",sOutput,0,sel,ice);
            else for(int z=0;z<2;z++){
                int ctl=cx::lane(l,z?cx::kSolo:cx::kMute);
                if(seen(g,bottom))lastShown[(size_t)ctl]=shownOf(ctl);
                gridKey(g,bottom.withWidth(bottom.getWidth()*.5f).translated(z*bottom.getWidth()*.5f,0).reduced(2,0),z?"S":"M",ctl,0,eng.target(ctl)>.5f,z?yellow:red,hToggle);
            }
        }
    }
}
void Screen::gridBank(G& g,R r,int sd)
{
    using namespace gs;
    if(off(g,r))return;
    const auto& bk=ses.banks[(size_t)sd];
    int l=bk.target;
    bool master=l==kLanes,seq=ses.seqLane(sd)>=0;
    auto c=hue(sd);
    gridPlate(g,r,gs::mid);
    auto h=r.reduced(8,8).withHeight(32);
    gridKey(g,h.removeFromRight(35),">",sd,1,false,c,hBankStep);h.removeFromRight(4);
    gridKey(g,h.removeFromRight(35),"<",sd,-1,false,c,hBankStep);h.removeFromRight(6);
    if(!master)gridKey(g,h.removeFromRight(67),seq?"PLAY":"SEQ",sd,seq?0:2,seq,c,hBankMode);
    gridText(g,h.reduced(6,0),"EN16    /    "+gs::title(l),20,c,-1);
    auto body=r.reduced(7,6).withTrimmedTop(44);
    const auto oldClip=rowsClip;rowsClip=body;skin.setClip(&rowsClip);
    if(seq){
        auto nav=body.removeFromBottom(38);
        gridEncoders(g,body.withTrimmedBottom(24),sd);
        const auto pat=ses.pattern(l);
        const float colw=nav.getWidth()/4;
        for(int i=0;i<4;i++){
            String label=i==0?"< PAGE":i==1?"PAGE >":i==2?"LEN -":"LEN +";
            gridKey(g,nav.withWidth(colw).translated(i*colw,0).reduced(2,1),label,sd,i,false,c,hBankNav);
        }
        gridText(g,body.withTop(body.getBottom()-26),"PAGE  "+String(bk.seqPage+1)+"     /     LENGTH  "+String(pat.length),16,dim);
    }
    else if(master)drawBankPerform(g,sd,body);
    else {
        static constexpr int row4[]={cx::kSendB,cx::kEqLow,cx::kEqMid,cx::kEqHigh};
        float cw=body.getWidth()/4,rh=body.getHeight()/4;
        for(int e=0;e<16;e++){
            int ctl=cx::lane(l,e<kLaneKnobs?e:row4[e-kLaneKnobs]);
            R a(body.getX()+cw*(e%4),body.getY()+rh*(e/4),cw,rh);
            // (R8) GLIDE taken on the hardware's first encoder: the screen's first encoder is GLIDE too, in amber, until it
            // is let go (Wiley, Dec 21: "when i have the glide knob selected (encoder 1) indicate that on the screen en16s").
            if(e==0&&gridGlideOn&&gridGlideOn(sd)){
                if(!recording&&vis(g,a)){g.setColour(yellow.withAlpha(.16f));g.fillRoundedRectangle(a.reduced(5,3),8);g.setColour(yellow);g.drawRoundedRectangle(a.reduced(5,3),8,2);}
                gridDial(g,a,cx::kGlide,"GLIDE",yellow,rh<110?42:58);
                continue;
            }
            gridDial(g,a,ctl,eng.control(ctl).label,c,rh<110?42:58);     // (R8: LOW, MID and HIGH glow in the lane's colour as the rest do)

        }
    }
    rowsClip=oldClip;skin.setClip(nullptr);
}
void Screen::gridCenter(G& g,R r)
{
    using namespace gs;
    if(off(g,r))return;
    gridPlate(g,r,gs::mid);
    auto h=r.reduced(10,8).withHeight(32);
    gridKey(g,h.removeFromRight(77),"NOTES",aNotes,0,ses.recallNotes,yellow,hAct);
    gridText(g,h,"PBF4    /    LIVE",18,paper,-1);
    auto body=r.reduced(8,8).withTrimmedTop(40);
    float cw=body.getWidth()/4;
    const float compact=juce::jlimit(0.f,1.f,(577-body.getHeight())/122.f);
    static const char* const punches[]={"RISER","IMPACT","TAPE STOP","STUTTER"};
    static const int acts[]={aPbfFill,aPbfDub,aPbfSpace,aPbfFillR};
    bool seq=ses.seqLane(0)>=0 || ses.seqLane(1)>=0;
    for(int i=0;i<4;i++){
        R strip=body.withWidth(cw).translated(cw*i,0).reduced(2,0);
        const int k=Session::kMacroKnobs+i;
        auto top=strip.removeFromTop(122-38*compact);
        bool assigned=ses.knobLive(k);
        auto mc=assigned?yellow:dim;
        const float mx=top.getCentreX(),my=top.getCentreY()-12;
        if(seen(g,top))lastShown[(size_t)(cx::kSnap+k)]=shownOf(cx::kSnap+k);
        knobCtl=assigned?cx::kSnap+k:-1;knobLight=mc;
        jumboDial(g,top,assigned?eng.shown(cx::kSnap+k):0,assigned?ses.knobs[(size_t)k].name:"S "+String(i+1),mc,false);
        knobCtl=-1;
        if(assigned)hit(top,hSnapKnob,k,0);else hit(top,hStudio,sKnob,k);
        bool note=seq && i>1;
        gridKey(g,strip.removeFromBottom(52-14*compact),note?(i==2?"NOTE":"OCT"):punches[i],acts[i],0,eng.punchOn(i),note?ice:paper,hAct);
        int slot=ses.bankUp[(size_t)i];
        auto led=strip.removeFromBottom(45);
        if(!recording)gs::lamp(g,mx,led.getCentreY(),slots[slot]);
        bool live=ses.knobLive(i);
        auto label=strip.removeFromTop(33);
        gridText(g,label,live?gridName(ses.knobs[(size_t)i].name,label.getWidth(),19,true):"M "+String(i+1),19,live?paper:dim);
        hit(label,hStudio,sKnob,i);
        strip.reduce(2,6);
        if(seen(g,strip))lastShown[(size_t)(cx::kSnap+i)]=shownOf(cx::kSnap+i);
        const auto value=gridMacroValue(i);
        if(collect)gridMacros[(size_t)i]=strip;
        if(collect&&(!recording||sheetAll))gridMacroWas[(size_t)i]=value;
        gridFader(g,strip,value,live?gs::slots[slot]:dim);
        if(live)hit(strip,hSnapKnob,i,0);else hit(strip,hStudio,sKnob,i);
    }
}

void Screen::gridPerform(G& g,R r,int sd)
{
    using namespace gs;
    if(off(g,r))return;
    auto& bk=ses.banks[(size_t)sd];
    int l=bk.target;
    if(l==kLanes){gridOutput(g,r);return;}
    if(eng.rh[l].source.load()>=0&&!rhPanelOff[l]){rabbitPanel(g,r,l);return;}
    if(!bk.seq){jumboPanel(g,r,sd);return;}
    auto c=hue(sd);
    gridPad(g,r,gs::base);
    r.reduce(12,12);
    auto h=r.removeFromTop(48);
    gridLaneLabel(g,sd,false);
    if(eng.rh[l].source.load()>=0)gridKey(g,h.removeFromRight(60),"RH",sRhTask,l*32+14,false,ice);
    gridKey(g,h.removeFromRight(70).reduced(3,4),"KEYS",sd,0,true,c,hBankMode);
    auto levels=r.removeFromTop(22);
    float dbs=eng.mixDb[(size_t)l].load();
    g.setColour(black);g.fillRect(levels.reduced(0,7));
    g.setColour(c);g.fillRect(levels.reduced(0,7).withWidth(levels.getWidth()*juce::jlimit(0.f,1.f,(dbs+60)/66)));
    auto p=ses.pattern(l);
    auto steps=r.removeFromTop(264);
    gridSteps(g,steps,sd,true);
    auto range=r.removeFromTop(34);
    gridText(g,range,"STEP  "+two(ledFirst[sd]*16+1)+" - "+two(std::min(p.length,ledFirst[sd]*16+64)),17,dim,-1);
    gridText(g,range,"LEN  "+String(p.length),17,dim,1);
    r.removeFromTop(8);
    auto nav=r.removeFromTop(37);
    gridKey(g,nav.removeFromLeft(50),"<",sStep,sd*2,false,c);
    gridKey(g,nav.removeFromRight(50),">",sStep,sd*2+1,false,c);
    gridText(g,nav,"PAGE    "+String(bk.seqPage+1)+"  /  "+String((p.length+15)/16),18,paper);
    r.removeFromTop(30);
    if(bk.seq){
        const int chosen=bk.seqChosen;
        const bool ok=juce::isPositiveAndBelow(chosen,p.length);
        gridText(g,r.removeFromTop(51),ok?"STEP     /     "+two(chosen+1):String("CHOOSE A STEP"),24,c,-1);
        const Step step=ok?p.steps[(size_t)chosen]:Step();
        const char* labels[]={"NOTE","OCT","VEL","GATE","RATCH"};
        const String values[]={juce::MidiMessage::getMidiNoteName(step.note,true,false,3),String(step.octave),
            String(juce::roundToInt(step.vel*100))+"%",String(step.gate,2),String(step.ratchet)};
        for(int j=0;j<5;j++){
            auto row=r.removeFromTop(68).reduced(0,7);
            gridText(g,row.removeFromLeft(115),labels[j],20,dim,-1);
            gridKey(g,row.removeFromLeft(54),"-",sd,j*2,false,c,hSeqField);
            gridKey(g,row.removeFromRight(54),"+",sd,j*2+1,false,c,hSeqField);
            gridText(g,row,ok?values[j]:String("-"),21,paper);
        }
        r.removeFromTop(15);
        gridText(g,r.removeFromTop(35),"LOCK",18,dim,-1);
        auto lock=r.removeFromTop(53);
        for(int i=0;i<3;i++)gridKey(g,lock.withWidth(lock.getWidth()/3).translated(i*lock.getWidth()/3,0).reduced(2,1),
            i==0?"OFF":i==1?"LEARN":"LOCK",sLock,sd*3+i,ok&&ses.stepLock(l,chosen)==i,i==1?yellow:c);
        r.removeFromTop(22);
        int mute=cx::lane(l,cx::kSeqMute);
        gridKey(g,r.removeFromTop(48),"MUTE SEQUENCE",mute,0,eng.target(mute)>.5f,red,hToggle);
        lastShown[(size_t)mute]=shownOf(mute);
        r.removeFromTop(12);
        auto nudges=r.removeFromTop(54);
        gridKey(g,nudges.removeFromLeft(nudges.getWidth()*.5f).reduced(2,3),"<   NUDGE",sSequenceOp,sd*4,false,c);
        gridKey(g,nudges.reduced(2,3),"NUDGE   >",sSequenceOp,sd*4+1,false,c);
        auto input=r.removeFromTop(54);
        bool armed=eng.recLane()==l && eng.recState()!=Engine::recIdle;
        gridKey(g,input.removeFromLeft(input.getWidth()*.5f).reduced(2,3),armed?"RECORDING":"NOTE REC",sSequenceOp,sd*4+2,armed,red);
        gridKey(g,input.reduced(2,3),"LIVE INPUT",sSequenceOp,sd*4+3,eng.liveInput(l),green);
        gridText(g,r.removeFromTop(38),"SHIFT   TIE     /     DOUBLE TAP   CLEAR",17,dim);
        return;
    }
}
void Screen::gridOutput(G& g,R r)
{
    using namespace gs;
    if(off(g,r))return;
    gridPad(g,r,gs::base);r.reduce(12,12);
    auto h=r.removeFromTop(40);
    gridKey(g,h.removeFromRight(79),"CLOSE",sOutput,0,false,ice);
    gridText(g,h,"12    /    OUT",18,ice,-1);
    gridText(g,r.removeFromTop(72),"MSTR",42,paper,-1);
    auto dbs=r.removeFromTop(116);
    gridPad(g,dbs,black);dbs.reduce(12,8);
    for(int i=0;i<2;i++)gridLevel(g,dbs.removeFromRight(16).reduced(3,0),i?eng.peakL.load():eng.peakR.load(),green);
    jumboRead(g,dbs.removeFromTop(62),gs::db(eng.lufs.load())+" LUFS");
    gridText(g,dbs,"PEAK    "+gs::db(std::max(eng.peakL.load(),eng.peakR.load()))+"   dB",18,dim,-1);
    r.removeFromTop(20);
    gridKey(g,r.removeFromTop(46),"MIX     /     OUTPUT",sTarget,0,false,ice);
    auto a=r.removeFromTop(248);
    int ctls[]={cx::kMaster,cx::kMaster+1,cx::kMaster+2,cx::kGain,cx::kClip};
    for(int i=0;i<5;i++){
        int ctl=ctls[i];
        gridDial(g,R(a.getX()+a.getWidth()/3*(i%3),a.getY()+124*(i/3),a.getWidth()/3,124),ctl,eng.control(ctl).label,ice,52);
    }
    gridKey(g,R(a.getRight()-a.getWidth()/3,a.getY()+159,a.getWidth()/3,45),"FINISH",aFinish,0,eng.finish()>.5f,yellow,hAct);
    h=r.removeFromTop(50);
    gridKey(g,h.removeFromLeft(h.getWidth()*.5f).reduced(2,0),"TRIM",aTrimHold,0,false,paper,hAct);
    gridKey(g,h.reduced(2,0),"POCKETS",aPockets,0,false,paper,hAct);
    r.removeFromTop(26);
    gridKey(g,r.removeFromTop(52),"DRUM BUS",sTarget,1,false,ice);
    a=r.removeFromTop(228);
    for(int i=0;i<kBusKnobs;i++)
        gridDial(g,R(a.getX()+a.getWidth()/2*(i%2),a.getY()+114*(i/2),a.getWidth()/2,114),cx::kBus+i,eng.control(cx::kBus+i).label,fire,52);
    gridKey(g,r.removeFromTop(52),"COMPRESSOR",sTarget,2,false,ice);
    r.removeFromTop(15);
    h=r.removeFromTop(52);
    gridKey(g,h.removeFromLeft(h.getWidth()*.5f).reduced(2,0),"DUB",sTarget,3,false,ice);
    gridKey(g,h.reduced(2,0),"SPACE",sTarget,4,false,ice);
    r.removeFromTop(24);
    gridKey(g,r.removeFromTop(45),"RESET LOUDNESS",aLufsReset,0,false,dim,hAct);
}
#include "RabbitPanel.inc"

void Screen::gridDesign(G& g,R r,int sd)
{
    using namespace gs;
    if(off(g,r))return;
    auto& bk=ses.banks[(size_t)sd];
    bool master=bk.target==kLanes,wide=r.getWidth()>800&&!master;
    auto h=r.removeFromTop(40);
    if(master) {
        const char* names[]={"MIX","DRUM BUS","COMP","DUB","SPACE"};
        for(int i=0;i<5;++i){
            int kind=i==0?Engine::kMixPage:i==1?3:i==2?4:2;
            gridKey(g,h.withWidth(h.getWidth()/5).translated(i*h.getWidth()/5,0).reduced(3,0),names[i],sTarget,i,bk.inspect.kind==kind && (i<3 || bk.inspect.slot==i-3),ice);
        }
    }else{
        gridLaneLabel(g,sd,true);
        const bool split=sd&&!wide;
        auto outer=h.withLeft(2024);
        if(sd)h.setRight(1835);else h.setLeft(205);
        int l=bk.target;
        if(!wide||h.getWidth()>=650){
            gridKey(g,(split?outer:h).removeFromRight(76).reduced(3,0),wide?"BOTH":"WIDE",sWide,sd,wide,hue(sd));
            if(wide)for(int j=3;j>=0;--j)gridKey(g,h.removeFromRight(84).reduced(2,0),"PIN "+String(j+1),sPinPick,bk.target*4+j,false,hue(sd));
            gridKey(g,h.removeFromRight(70).reduced(4,0),"GROOVE",sGr,sd,lowView&&eqSide==sd,hue(sd));
            gridKey(g,h.removeFromRight(72).reduced(4,0),"EQ",sEq,sd,!dualMeter&&!lowView&&eqSide==sd,hue(sd));
            gridKey(g,(split?outer:h).removeFromRight(86).reduced(3,0),rhOpen[l]?"CONFIG":"RH",sRhEdit,l,
                    rhOpen[l]||eng.rh[l].source.load()>=0,ice);
        }

        if(rhOpen[l]){
            cfgRect={};cfgDisplay={};bankCfgRect[(size_t)sd]={};
            r.removeFromTop(7);rabbitPanel(g,r,l);return;
        }
    }
    r.removeFromTop(7);
    // (R9) the expanded panel: the lane's CONFIG, and under it its three inserts side by side
    const bool big=wide&&r.getWidth()>=1110;
    if(!big)insPage[sd]=-1;
    auto config=r.removeFromTop(big?r.getHeight()-kInsertRow-8:wide?810.f:550.f);
    bankCfgRect[(size_t)sd]=config;
    {
        const G::ScopedSaveState save(g);g.reduceClipRegion(config.expanded(3).getSmallestIntegerContainer());
        skin.setClip(&config);drawConfig(g,config);skin.setClip(nullptr);
    }
    r.removeFromTop(7);
    if(master){
        gridText(g,r.removeFromTop(50),"FINAL OUTPUT     /     ALL WORKSPACES",20,ice,-1);
        auto a=r.removeFromTop(155);
        for(int i=0;i<5;i++){
            int ctl=i<3?cx::kMaster+i:i==3?cx::kGain:cx::kClip;
            gridDial(g,a.withWidth(a.getWidth()/5).translated(i*a.getWidth()/5,0),ctl,eng.control(ctl).label,ice,50);
        }
        h=r.removeFromTop(53);
        for(int i=0;i<3;i++)gridKey(g,h.withWidth(h.getWidth()/3).translated(i*h.getWidth()/3,0).reduced(3,0),i==0?"FINISH":i==1?"TRIM":"POCKETS",i==0?aFinish:i==1?aTrimHold:aPockets,0,false,paper,hAct);
        gridText(g,r.removeFromTop(70),"D-BUS",22,dim,-1);
        for(int i=0;i<kBusKnobs;i++)gridDial(g,r.withWidth(r.getWidth()/4).translated(i*r.getWidth()/4,0),cx::kBus+i,eng.control(cx::kBus+i).label,fire,54);
        return;
    }
    if(big){
        const int lane=bk.target;
        if(insPage[sd]>=0&&eng.insertType(lane,insPage[sd])<0)insPage[sd]=-1;
        const bool anyPick=insPickLane==lane&&insPick>=0&&insPick<kSlots;
        const float w=(r.getWidth()-16)/3;
        for(int i=0;i<kSlots;i++){
            // (the list of what a slot can be has the whole row: every effect by its whole name)
            if(anyPick&&insPick!=i)continue;
            auto ir=anyPick?r:R(r.getX()+(w+8)*i,r.getY(),w,r.getHeight());
            const G::ScopedSaveState save(g);g.reduceClipRegion(ir.expanded(2).getSmallestIntegerContainer());
            const R before=rowsClip;rowsClip=ir;skin.setClip(&rowsClip);
            const int tag=i+8*(lane+1),fx=eng.insertType(lane,i);
            if(anyPick||fx<0){
                hit(ir,hDropFx,1,tag);gridPlate(g,ir,gs::base);
                hit(ir,hInsHead,i,lane+1);
                auto inner=ir.reduced(12,10),header=inner.removeFromTop(44);
                auto c=hue(sd);
                gridKey(g,header.removeFromRight(anyPick?137:150).reduced(2,2),anyPick?"CANCEL":"ALL EFFECTS",i,lane+1,anyPick,c,hInsHead);
                gridText(g,header.removeFromLeft(119),"INS   0"+String(i+1),19,c,-1);
                if(anyPick)gridText(g,header,"CHOOSE EFFECT",17,dim,-1);
                inner.removeFromTop(8);
                static const char* picks[3][4]={{"DISTORTION","COMPRESSOR","CLIP","TAPE"},
                                                 {"RESONATOR","PHASER","SHIFT","DEREZ"},
                                                 {"DELAY","REVERB","CONVOLUTION","GALAXY"}};
                const int count=anyPick?(int)effects().size()+1:4,cols=anyPick?6:2,rows=(count+cols-1)/cols;
                for(int j=0;j<count;j++){
                    int which=anyPick?j-1:effectIndex(picks[i][j]);
                    const auto kw=inner.getWidth()/cols,hgt=std::min(64.f,inner.getHeight()/rows);
                    R cell(inner.getX()+kw*(j%cols),inner.getY()+hgt*(j/cols),kw,hgt);
                    gridKey(g,cell.reduced(3,3),which<0?String("EMPTY"):String(effects()[(size_t)which].name),
                        tag,which+1,anyPick&&fx==which,which<0?red:paper,hInsPick);
                }
            }else gridInsertCard(g,ir,sd,i);
            skin.setClip(nullptr);rowsClip=before;
        }
        return;
    }
    if(wide && r.getWidth()>=1110){
        R quick(r.getX(),r.getY(),554,r.getHeight());
        gridPad(g,quick,gs::base);
        quick.reduce(14,12);
        auto top=quick.removeFromTop(44);
        gridText(g,top,"LANE    /    "+gs::title(bk.target),21,hue(sd),-1);
        for(int i=1;i>=0;--i){
            int id=cx::lane(bk.target,i?cx::kSolo:cx::kMute);
            if(seen(g,top))lastShown[(size_t)id]=shownOf(id);
            gridKey(g,top.removeFromRight(76).reduced(3,0),i?"SOLO":"MUTE",id,0,eng.target(id)>.5f,i?yellow:red,hToggle);
        }
        gridText(g,quick.removeFromTop(52),"EQ     /     BANDS  1, 4, 7                         SENDS",18,dim,-1);
        const char* labels[]={"LOW","MID","HIGH","DUB","SPACE"};
        for(int j=0;j<5;j++){
            int id=cx::lane(bk.target,j<3?cx::kEqLow+j:cx::kSendA+j-3);
            auto dial=quick.withWidth(quick.getWidth()/5).translated(j*quick.getWidth()/5,0);
            gridDial(g,dial.withHeight(116),id,labels[j],hue(sd),55);
            gridText(g,dial.withTrimmedTop(116).withHeight(32),eng.valueText(id),18,paper);
        }
    }
    // In the expanded editor, keep all three inserts in signal order beside the controls.
    for(int i=0;i<kSlots;i++){
        auto ir=wide?R(r.getX()+572,config.getY()+435+i*235.f,r.getWidth()-572,228):
                R(r.getX(),r.getY()+i*203.f,554,198);
        const G::ScopedSaveState save(g);g.reduceClipRegion(ir.expanded(2).getSmallestIntegerContainer());
        const R before=rowsClip;rowsClip=ir;skin.setClip(&rowsClip);
        const int lane=bk.target,tag=i+8*(lane+1);
        const bool picking=insPick==i && insPickLane==lane;
        const int fx=eng.insertType(lane,i);
        if(picking || fx<0){
            // Keep the same drop target and effect IDs as the original three slots.
            hit(ir,hDropFx,1,tag);gridPlate(g,ir,gs::base);
            hit(ir,hInsHead,i,lane+1);
            auto inner=ir.reduced(12,10),header=inner.removeFromTop(42);
            auto c=hue(sd);
            gridKey(g,header.removeFromRight(137),picking?"CANCEL":"ALL EFFECTS",i,lane+1,picking,c,hInsHead);
            gridText(g,header.removeFromLeft(119),"INS   0"+String(i+1),19,c,-1);
            gridText(g,header,picking?"CHOOSE EFFECT":i==0?"DRIVE  +  DYNAMICS":i==1?"COLOR  +  MOTION":"DELAY  +  SPACE",17,dim,-1);
            inner.removeFromTop(9);
            static const char* picks[3][4]={{"DISTORTION","COMPRESSOR","CLIP","TAPE"},
                                             {"RESONATOR","PHASER","SHIFT","DEREZ"},
                                             {"DELAY","REVERB","CONVOLUTION","GALAXY"}};
            int count=picking?(int)effects().size()+1:4,cols=picking?4:2,rows=(count+cols-1)/cols;
            for(int j=0;j<count;j++){
                int which=picking?j-1:effectIndex(picks[i][j]);
                const auto w=inner.getWidth()/cols,hgt=inner.getHeight()/rows;
                R cell(inner.getX()+w*(j%cols),inner.getY()+hgt*(j/cols),w,hgt);
                gridKey(g,cell.reduced(3,2),which<0?String("EMPTY"):String(effects()[(size_t)which].name),
                    tag,which+1,picking&&fx==which,which<0?red:paper,hInsPick);
            }
        }else drawRigInsert(g,sd,i,ir);
        skin.setClip(nullptr);rowsClip=before;
    }
}

void Screen::gridScope(G& g,R r,juce::uint32 mask,int kind,int index)
{
    using namespace gs;
    for(int i=0;i<(kind==sStackKey?16:15);i++){
        const int bit=scopePartAt(i);
        R cell(r.getX()+r.getWidth()/8*(i%8),r.getY()+r.getHeight()/2*(i/8),r.getWidth()/8,r.getHeight()/2);
        auto c=i<6?fire:i<11?ice:i==14?green:yellow;
        if(kind==hArrKey)gridKey(g,cell.reduced(2),scopePartName(bit),index,bit,(mask>>bit)&1,c,hArrKey);
        else gridKey(g,cell.reduced(2),scopePartName(bit),kind,index*16+bit,(mask>>bit)&1,c);
    }
}
// (R8) MODULES, ARRANGE and LIBRARY were once drawn here as panels down the deck's sides. They are pages now
// (GridPages.inc), with the organizer on each, and the side panels are gone.

void Screen::gridDraw(G& g)
{
    using namespace gs;
    const bool design=studioMode==sDesign;
    const int was=cfgSide;
    if(insPick>=0 && insPickLane!=ses.banks[0].target && insPickLane!=ses.banks[1].target)insPick=-1;
    for(int sd=0;sd<2;sd++){
        const auto& bk=ses.banks[(size_t)sd];
        if(bk.inspect.kind==1 && bk.target>=0 && bk.target<kLanes)ses.inspectBank(sd,{0,bk.target,0});
        if(bk.target==kLanes && wideSide==sd)wideSide=-1;
    }
    syncBanks();
    if(pinnedBank>0 && design)eqSide=ses.eqBank=eqBankSeen=pinnedBank-1;
    if(collect){
        for(int sd=0;sd<2;sd++){
            ledArea[sd]={};
            for(auto& cell:ledCells[sd])cell={};
            for(auto& cell:encCells[sd])cell={};
        }
    }
    if(collect){masterRect={};seqRect={};for(auto& lr:laneLuRect)lr={};}
    rowsClip=R(10,82,vw()-20,vh()-92);
    if(desk!=dClosed){
        if(collect){
            studioEq={};studioDeck={};mixMeterRect.fill({});
            for(int sd=0;sd<2;sd++){sideTo(sd);cfgRect={};cfgDisplay={};eqRect={};
                studioSidebar[sd]={};bankCfgRect[sd]={};colRect[sd]={};seqRects[sd]={};}
            sideTo(was);
        }
        deckBlock={};
        gridDesk(g);
    }else{
    studioDeck=R(395+379*slideNow,90,1426,1200);
    deckBlock=studioDeck;
    studioSidebar[0]=R(16,90,365,1200);
    studioSidebar[1]=R(pairedColumns()?395:1835,90,365,1200);
    studioEq={};
    const bool single=design&&flySide>=0&&wideSide==flySide;
    const float amount=single?std::abs(spread):design?1.f:0.f;
    if(single){
        const float x=395+(flySide==0?761:-379)*amount;
        studioDeck=R(x,90,1426-382*amount,1200);
        deckBlock=studioDeck;
        studioSidebar[flySide]=R(flySide?studioDeck.getRight()+14:x-14-1126,90,1126,1200);
        studioSidebar[1-flySide]={};
        studioEq=studioDeck.removeFromTop(347*amount);
        studioDeck.removeFromTop(12*amount);
    }else if(design){
        // The entire controller block moves as one unit. Geometry and picking
        // are computed from the same frame of the transition.
        studioDeck=R(586+570*spread,90,1044,1200);
        deckBlock=studioDeck;
        studioSidebar[0]=spread<0?R():R(16,90,554+572*spread,1200);
        studioSidebar[1]=spread>0?R():R(1646+572*spread,90,554-572*spread,1200);
        studioEq=studioDeck.removeFromTop(347);studioDeck.removeFromTop(12);
    }
    R mix=studioDeck.removeFromTop(555-237*amount);studioDeck.removeFromTop(12);
    float cw=(studioDeck.getWidth()-24)/3;
    R center=studioDeck.withWidth(cw).translated(cw+12,0);
    for(int sd=0;sd<2;sd++){
        auto br=studioDeck.withWidth(cw).translated(sd*2*(cw+12),0);
        colRect[(size_t)sd]=br;seqRects[(size_t)sd]=ses.seqLane(sd)>=0?br:R();
        bankCfgRect[(size_t)sd]=design?studioSidebar[sd]:R();
    }
    for(int sd:{1-was,was}){
        sideTo(sd);
        const auto sr=studioSidebar[sd];
        if(!design || sr.isEmpty()){cfgRect={};cfgDisplay={};}
        eqRect={};
        if(sr.isEmpty())continue;
        if(design)gridDesign(g,sr,sd);
        else if(sd==1 && masterVisible())gridOutput(g,sr);
        else gridPerform(g,sr,sd);
    }
    gridMix(g,mix);
    gridCenter(g,center);
    for(int sd=0;sd<2;sd++){sideTo(sd);gridBank(g,colRect[(size_t)sd],sd);}
    if(design && studioEq.getHeight()>90){
        sideTo(juce::jlimit(0,1,eqSide));
        if(dualMeter && cfg.kind==0){
            auto a=studioEq;auto left=a.removeFromLeft(518);a.removeFromLeft(8);
            auto keepLow=lowGraph;
            lowView=false;drawRigEq(g,left);
            auto keepEq=eqGraph;
            lowGraph=keepLow;
            lowView=true;drawRigEq(g,a);
            lowView=false;eqGraph=keepEq;
        }else drawRigEq(g,studioEq);
        eqRect=studioEq.reduced(5);
    }
    sideTo(was);
    }
    rowsClip={};
    jumboFoot(g);
}
void Screen::gridAction(int a,int b)
{
    auto goLibrary=[&]{gridOpen(dBrowser);};
    // (R8) a snapshot onto the chosen stack, or into the arrangement after the chosen part, from whichever page asks: the
    // page stays where it is
    auto toStack=[&]{
        if(Session::isStack(selKnob) && ses.findSnap(grChip) && ses.stackAdd(selKnob,grChip,grKeys&Session::kAllKeys)){
            const int stops=(int)ses.knobs[(size_t)selKnob].snaps.size();
            gridScroll[3]=std::max(0,stops-1)/5;
            if(desk==dRack){rackTab=0;deskPage=std::max(0,stops-1)/kStopRows;}
        }else gridNotice("COULD NOT ADD TO THIS STACK");
    };
    auto toArrangement=[&]{
        const int at=selPart>=0?std::min(selPart+1,(int)ses.arrangement.size()):(int)ses.arrangement.size();
        if(ses.arrAdd(grChip,at,grKeys&Session::kAllLanes)){
            ses.arrNotes(at,(grKeys&Session::kNotesKey)!=0);selPart=at;gridScroll[0]=at/6;
            if(desk==dSong)deskPage=arrPageOf(at);
        }else gridNotice("CHECK SNAPSHOT AND ARRANGEMENT CAPACITY");
    };
    auto scope=[&]{
        auto sc=Session::scopeOf(grKeys&Session::kAllLanes);sc.notes=(grKeys&Session::kNotesKey)!=0;return sc;
    };
    switch(a){
        case sAppMenu:jumboMenu();return;
        case sHome:
            gridChoose(sPerform);        // (R9: shut at once; the stage draws the way)
            break;
        case sExpand:gridChoose(sDesign);eqSide=eqBankSeen=ses.eqBank=b;wideSide=flySide=b;spread=b==0?1.f:-1.f;break;
        case sPinPick:jumboPinMenu(b/4,b%4);return;
        case sRhTask:rabbitTask(b/32,b%32);break;
        case sRhPattern:eng.rh[b/6].pattern=b%6;ses.touch();break;
        case sRhCorner:rhCorner=b;break;
        case sRhEdit:rhOpen[b]=!rhOpen[b];break;
        case sRhTab:rhMode[b/2]=b%2;break;
        case sRhGate:eng.rh[b].gate=!eng.rh[b].gate.load();ses.touch();break;
        case sRhInputs:rhInputs[b]=!rhInputs[b];break;
        case sRhOff:eng.routeRh(b,{});rhInputs[b]=false;ses.touch();break;
        case sRhBoost:{
            auto& gain=eng.rh[b/2].boost;
            gain=juce::jlimit(0,42,gain.load()+((b&1)?3:-3));
            ses.touch();break;
        }
        case sRhLoad:{
            int lane=b/4;b%=4;
            rhPicker=std::make_unique<juce::FileChooser>("Load Rabbit Hole v0.5 reference profile",juce::File(),"*.json");
            juce::Component::SafePointer<Screen> safe(this);
            rhPicker->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
                [safe,b,lane](const juce::FileChooser& picker){
                    auto file=picker.getResult();
                    if(!safe||!file.existsAsFile())return;
                    if(file.getSize()<=2000000 && safe->eng.loadRhProfile(b,juce::JSON::parse(file))){
                        auto& ctl=safe->eng.rh[lane];
                        ctl.val[2]=float(b&1);ctl.val[3]=float(b<2);ctl.pattern=4;
                        safe->ses.touch();safe->gridNotice("REFERENCE LOADED FOR ALL RH LANES");
                    }else safe->gridNotice("USE A RABBIT HOLE REFERENCE MODEL EXPORT");
                    safe->repaint();
                });
            break;
        }
        // (R8) the top bar's MODULES, ARRANGE and LIBRARY: each opens its page; pressed again, it gives the deck back
        case sModules:case sArrange:case sLibrary:{
            const Desk want=a==sModules?dRack:a==sArrange?dSong:dBrowser;
            afterAdd=dClosed;
            if(desk==want)gridChoose(sPerform);else gridOpen(want);
            break;
        }
        case sPerform:case sDesign:afterAdd=dClosed;gridChoose(a);break;
        case sInsert:afterAdd=dClosed;if(desk!=dSong)gridOpen(dSong);break;
        case sReturn:gridChoose(sPerform);break;
        case sOutput:if(desk!=dClosed){gridOpen(dClosed);gridMaster(true);}else gridMaster(!masterVisible());break;
        case sOriginal:setStudio(false);if(b>0)setPage((Page)b);break;
        case sBackGrid:setStudio(true);break;
        case sTools:gridOpen(desk==dTools?dClosed:dTools);break;
        case sDone:if(desk==dBrowser && afterAdd!=dClosed){auto back=afterAdd;afterAdd=dClosed;gridOpen(back);}
            else gridOpen(dClosed);
            break;
        case sStage:setThree(!wantThree);if(onLook)onLook();break;
        case sWide:flySide=-1;flyingOut=false;wideSide=wideSide==b?-1:b;gridSettle();break;
        case sGo:setPage((Page)b);break;
        case sControl:if(b==aLearn)afterEdit=desk;act(b);if(b==aLearn && ses.learning>=0)gridChoose(sDesign);break;
        case sVisible:pinnedBank=pinnedBank>0?0:b+1;break;
        case sBoth:case sDrill:case sEq:case sGr:
            if(studioMode!=sDesign||desk!=dClosed)gridChoose(sDesign);
            if(a==sDrill && b>=2){
                int slot=(b-2)%kSlots;b=(b-2)/kSlots;
                auto l=ses.banks[(size_t)b].target;
                if(l<kLanes && eng.insertType(l,slot)<0){insPick=slot;insPickLane=l;}
            }
            if(a!=sDrill){lowView=a==sGr;dualMeter=a==sBoth;}
            if((a==sGr||a==sBoth) && ses.banks[(size_t)b].target==kLanes)b=0;
            if(pinnedBank)pinnedBank=b+1;
            if(wideSide>=0 && wideSide!=b)wideSide=-1;
            eqSide=b;ses.eqBank=eqBankSeen=b;break;
        case sTarget:
            gridMaster(true);gridChoose(sDesign);
            ses.inspectBank(1,{b==0?Engine::kMixPage:b==1?3:b==2?4:2,0,b==4?1:0});
            break;
        case sLock:{
            const auto& bk=ses.banks[(size_t)(b/3)];
            if(bk.target<kLanes && juce::isPositiveAndBelow(bk.seqChosen,ses.pattern(bk.target).length))
                ses.setStepLock(bk.target,bk.seqChosen,b%3);
            else gridNotice("CHOOSE A STEP FIRST");
            break;
        }
        case sStep:ses.seqPageBy(b/2,b%2?1:-1);break;
        case sSlot:{
            const int f=b/4,slot=b%4;
            if(ses.bankUp[(size_t)f]!=slot && !ses.macroToSlot(f,slot)){gridNotice("FINISH LEARN BEFORE CHANGING SLOTS");break;}
            selKnob=f;gridScroll[2]=0;deskPage=0;break;
        }
        case sKnob:deskPage=0;selKnob=b;rackTab=0;gridScroll[2]=gridScroll[3]=0;if(desk!=dRack)gridOpen(dRack);selKnob=b;break;
        case sScroll:gridScroll[b/2]=std::max(0,gridScroll[b/2]+(b%2?1:-1));break;
        case sSelectChip:case sCue:{
            if(juce::isPositiveAndBelow(b,(int)ses.library.size()))grChip=ses.library[(size_t)b].id;
            if(a==sCue && ses.findSnap(grChip)){
                auto sc=scope();ses.cueWith(grChip,sc,sc.notes?1:0);heardSays(grChip,ses.cue(grChip));
            }else if(ses.cueing() && ses.cueing()!=grChip)ses.cue(0);
            break;
        }
        case sChipKey:{
            grKeys^=1u<<b;
            if(ses.cueing()==grChip && grChip){auto sc=scope();ses.cueWith(grChip,sc,sc.notes?1:0);}
            break;
        }
        case sAdd:toArrangement();break;
        case sOrgAdd:
            if(juce::isPositiveAndBelow(b,(int)ses.library.size())){
                grChip=ses.library[(size_t)b].id;
                if(desk==dRack)toStack();else if(desk==dSong)toArrangement();
            }
            break;
        case sRecall:if(ses.findSnap(grChip))ses.recall(grChip,scope());break;
        case sStackAppend:if(desk!=dRack&&desk!=dBrowser)gridOpen(dRack);else toStack();break;
        case sStackKey:case sStopPick:case sStackMove:case sStackDelete:{
            if(!Session::isStack(selKnob))break;
            const auto& kn=ses.knobs[(size_t)selKnob];
            int i=a==sStackKey?b/16:a==sStackMove?b/2:b;
            if(!juce::isPositiveAndBelow(i,(int)kn.snaps.size()))break;
            auto id=kn.snaps[(size_t)i];
            if(a==sStopPick){
                auto sc=Session::scopeOf(kn.keysAt((size_t)i)&Session::kAllLanes);
                ses.cueWith(id,sc,kn.notesAt((size_t)i)?1:0);heardSays(id,ses.cue(id));
            }else if(a==sStackKey)ses.stackLanes(selKnob,i,kn.keysAt((size_t)i)^(1u<<(b%16)));
            else if(a==sStackDelete)ses.stackDrop(selKnob,i);
            else {int to=i+(b%2?1:-1);if(juce::isPositiveAndBelow(to,(int)kn.snaps.size()))ses.stackSwap(selKnob,i,to);}
            break;
        }
        case sEdit:afterEdit=desk;act(b);if(ses.arrEdit>=0)gridChoose(sPerform);break;
        case sExit:
            act(b);if(page!=pMain)setPage(pMain);
            gridScroll[0]=std::max(0,selPart)/6;
            gridOpen(b==aLearnKeep||b==aLearnDrop?dRack:dSong);afterEdit=dClosed;break;
        default:gridEditAction(a,b);break;
    }
    hits.clear();kbStale=true;repaint();
}

#include "GridEditors.inc"
#include "GridPages.inc"
#include "GridConfig.inc"

// Offline integration check. Exercise the same hit regions and mouse events used on stage.
int Screen::gridCheck()
{
    int failures=0,passed=0;
    auto check=[&](bool ok,const char* msg){
        std::printf("%s   %s\n",ok?"ok":"FAIL",msg);if(!ok)++failures;else ++passed;
    };
    auto draw=[&]{
        if(flyingOut)gridChoose(sPerform);
        slideNow=slideEnd;spread=wideSide==0?1.f:wideSide==1?-1.f:0.f;
        createComponentSnapshot(getLocalBounds(),false,.25f);
    };
    auto find=[&](int kind,int a,int b=0){
        for(const auto& h:hits)if(h.kind==kind&&h.a==a&&h.b==b)return toCase(h.r);
        return R();
    };
    auto click=[&](int kind,int a,int b=0,float dy=0){
        auto r=find(kind,a,b);
        if(r.isEmpty()){std::printf("FAIL   missing control %d %d %d\n",kind,a,b);++failures;return;}
        auto start=r.getCentre(),end=start.translated(0,-dy);
        auto ev=[&](juce::Point<float> pt,bool moved){
            auto t=juce::Time::getCurrentTime();
            return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),pt,juce::ModifierKeys(),
                0.f,0.f,0.f,0.f,0.f,this,this,t,start,t,1,moved);
        };
        mouseDown(ev(start,false));if(dy)mouseDrag(ev(end,true));mouseUp(ev(end,dy!=0));draw();
    };
    auto keypress=[&](int a,int b=0){
        // Menu actions and keyboard shortcuts have no permanent faceplate keys.
        if(a==sPerform || a==sDesign || a==sTools || a==sBoth || a==sVisible ||
           (a==sSlot && desk==dClosed && studioMode==sPerform)){gridAction(a,b);draw();}
        else click(hStudio,a,b);
    };
    setStudio(true,"perform");draw();
    int l=ses.banks[0].target,r=ses.banks[1].target;
    check(Session::homeDir().getFileName()=="SF-000 Grid" && Session::libraryDir()==Session::homeDir() &&
          Session::usualRecordingsDir().getFileName()=="SF-000 Grid","Grid uses private state and recording paths");
    check(studioOn() && l==Session::surfaceOrder()[0] && r==Session::surfaceOrder()[6],"Two Grid banks start in surface order");
    check(!find(hStudio,sLamp,255).isEmpty()&&!find(hStudio,sLamp,511).isEmpty(),"Both LED boards span sixteen rows");
    if(pinKey(l).contains("_fg_tune_")){
        click(hStudio,sPin,l*4,24);
        Engine::SetupParam attack;
        check(eng.setupParamOf({0,l,0},"fg_attack",attack)&&attack.value>0,"The pinned attack knob changes Forge attack");
        ses.setupByHand({0,l,0},"fg_attack",0);
    }
    keypress(sKill);
    check(eng.clearTails.load()&&!eng.holdTails.load(),"KILL requests a tail reset and releases its gate");
    eng.clearTails=false;
    const bool priorHit=ses.pattern(l).steps[2].on;
    keypress(sLamp,2);
    check(ses.pattern(l).steps[2].on!=priorHit && ses.seqLane(0)<0,"LED toggles a step without changing EN16 mode");
    keypress(sLamp,2);
    auto leftLabel=find(hStudio,sExpand,0);
    keypress(sExpand,0);
    check(find(hStudio,sHome,0)==leftLabel,"Left lane title stays fixed");
    check(wideSide==0&&!find(hStudio,sPinPick,l*4+3).isEmpty(),"EDIT opens all four pin selectors");
    {
        // (R9) the panel is laid out at once, as it will stand: there is no frame of the way for the screen to make. And a
        // lane's CONFIG on it is the deck's size: its knobs the deck's, its keys as tall, its pages' keys across the top
        check(spread==1.f && studioSidebar[0].getWidth()>1100,"A panel opened is laid out at once, as it will stand");
        sideTo(0);
        float knobW=0,keyH=0;int knobs=0;
        for(const auto& h:hits)if(h.kind==hSetup && juce::isPositiveAndBelow(h.a,(int)cfgParams.size())){
            const auto& sp=cfgParams[(size_t)h.a];
            if(sp.kind==Kind::Knob||sp.kind==Kind::Bipolar){knobW=knobW==0?h.r.getWidth():std::min(knobW,h.r.getWidth());++knobs;}
            else keyH=keyH==0?h.r.getHeight():std::min(keyH,h.r.getHeight());
        }
        R tab;for(const auto& h:hits)if(h.kind==hAct&&h.a==aCfgView1+1)tab=h.r;
        check(knobs>0 && knobW>=60 && keyH>=40 && tab.getHeight()>=40 && tab.getWidth()>=150,
              "The expanded panel's CONFIG has the deck's knobs and keys");
        // its inserts under it: one put in has its eight knobs there, and MORE puts its own page up in the lane's page's place
        int fx=-1;for(int t=0;t<(int)effects().size();++t)if(String(effects()[(size_t)t].name)=="DELAY")fx=t;
        const int was=eng.insertType(l,2);
        ses.setInsert(l,2,fx);cfgStale=true;draw();
        const bool card=!find(hKnob,cx::ins(l,2,0)).isEmpty() && !find(hStudio,sInsPage,2).isEmpty();
        keypress(sInsPage,2);
        bool own=false;for(const auto& h:hits)own|=h.kind==hInsSetup&&h.a==2&&h.r.getWidth()>=60;
        const bool up=insPage[0]==2&&own&&find(hSetup,0).isEmpty();
        click(hAct,aCfgView1);
        check(card&&up&&insPage[0]<0&&!find(hSetup,0).isEmpty(),"An insert's card has its eight knobs; MORE puts its own page up, and a page's key puts the lane's back");
        ses.setInsert(l,2,was);cfgStale=true;draw();
    }
    keypress(sHome);
    check(spread==0.f && wideSide<0 && studioMode==sPerform,"A panel shut is the deck again at once");
    auto rightLabel=find(hStudio,sExpand,1);
    keypress(sExpand,1);
    check(find(hStudio,sHome,1)==rightLabel,"Right lane title stays fixed");
    keypress(sHome,1);
    bool order=true;float prev=0;
    for(int i=0;i<12;i++){
        auto q=find(hMixSel,i==11?kLanes:Session::surfaceOrder()[(size_t)i]);order&=q.getX()>prev;prev=q.getX();
    }
    check(order,"All twelve EF44 targets are in physical order");
    {
        juce::Image none(juce::Image::ARGB,1,1,true,juce::SoftwareImageType());
        G g(none);g.reduceClipRegion(juce::Rectangle<int>());
        recorded.clear();recorded.dark=dark;
        recording=true;collect=true;skin.setMode(Skin::Mode::record,&recorded);
        drawAll(g);
        skin.setMode(Skin::Mode::pictures);recording=false;
        recorded.place(zoom(),pageAt().x,pageAt().y);recorded.settle();
        int anchors=0;
        for(auto& h:hits)if(h.kind==hKnob&&gridAnchor(h.a,h.r))++anchors;
        check(anchors>=40,"HUD targets match the physical caps on the 3D stage");
        check(recorded.plates.size()>=6 && recorded.knobs.size()>=48 && recorded.keys.size()>=16,
              "The native 3D scene contains the six modules, physical knobs and fader caps");
        check(std::all_of(recorded.knobs.begin(),recorded.knobs.end(),
                          [](const Parts::Knob& k){return k.pointer();}),
              "Grid records pointer caps without legacy ring lights");
        // A hit region alone does not prove an LED reached the stage texture.
        juce::Image sheet(juce::Image::ARGB,getWidth(),getHeight(),true,juce::SoftwareImageType());
        {
            G ink(sheet);
            printing=true;collect=false;skin.setMode(Skin::Mode::print);
            drawAll(ink);
            skin.setMode(Skin::Mode::pictures);printing=false;collect=true;
        }
        auto visibleLamp=[&](juce::Point<float> pt){
            auto colour=sheet.getPixelAt(int(pt.x),int(pt.y));
            return colour.getBrightness()>.13f;
        };
        int dots=0;
        for(int i=0;i<512;i++)if(visibleLamp(find(hStudio,sLamp,i).getCentre()))++dots;
        check(dots==512,"All 512 sequencer lamps reach the 3D print sheet");
        bool slotsVisible=true;
        for(int key:{aPbfFill,aPbfDub,aPbfSpace,aPbfFillR}){
            auto button=find(hAct,key);
            slotsVisible &= visibleLamp({button.getCentreX(),button.getY()-22.5f*zoom()});
        }
        check(slotsVisible,"Four PBF4 slot indicators reach the 3D print sheet");
        draw();
    }
    // Exercise the actual software paint path. Compare work, not device latency.
    {
        juce::Image surface(juce::Image::RGB,getWidth(),getHeight(),true,juce::SoftwareImageType());
        auto track=gridTracks[(size_t)l];float start=eng.mixFader(l);
        auto paintMove=[&](float next,bool clipped){
            const float was=eng.mixFader(l);
            eng.setMixFader(l,next);
            G context(surface);
            if(clipped)context.reduceClipRegion(toCase(gridFaderDamage(track,was,next)).transformedBy(xf).getSmallestIntegerContainer().expanded(2));
            auto time=juce::Time::getMillisecondCounterHiRes();paint(context);
            return juce::Time::getMillisecondCounterHiRes()-time;
        };
        paintMove(.3f,false);
        double full=0,partial=0;
        for(int i=0;i<6;i++){full+=paintMove(.5f,false);partial+=paintMove(.4f,true);}
        auto crop=toCase(track.reduced(18,1)).transformedBy(xf).toNearestInt();
        auto painted=surface.getClippedImage(crop).createCopy();
        paintMove(.4f,false);
        auto expected=surface.getClippedImage(crop);
        int diff=0;
        for(int y=0;y<crop.getHeight();y++)for(int x=0;x<crop.getWidth();x++){
            auto a=painted.getPixelAt(x,y),b=expected.getPixelAt(x,y);
            if(std::abs(a.getRed()-b.getRed())>4||std::abs(a.getGreen()-b.getGreen())>4||std::abs(a.getBlue()-b.getBlue())>4)++diff;
        }
        std::printf("Grid paint sample at %d x %d, six moves, mean CPU paint only: full %.3f ms, clipped %.3f ms, %d differing pixels\n",
                    getWidth(),getHeight(),full/6.,partial/6.,diff);
        check(diff<crop.getWidth()*crop.getHeight()/100,"Clipped repaint leaves the cap and track in the same position as a full paint");
        eng.setMixFader(l,start);draw();
    }
    auto f=eng.mixFader(l);click(hMixFader,l,0,-55);
    check(eng.mixFader(l)<f,"Dragging lane one changes its mixer fader");
    click(hBankMode,0,2);check(ses.seqLane(0)==l && !find(hBankCell,0,15).isEmpty(),"EN16 sequence mode has sixteen step targets");
    check(toCase(colRect[0]).contains(find(hBankCell,0,2)),"EN16 hit is inside the actual 4x4 module");
    click(hBankCell,0,2);check(ses.banks[0].seqChosen==2 && ses.pattern(l).steps[2].on,"A step press selects the same step as the controller");
    rigCellAt=gs::now();click(hBankCell,0,2);
    check(!ses.pattern(l).steps[2].on,"EN16 second tap clears the selected step");
    click(hBankCell,0,2);
    auto vel=ses.pattern(l).steps[2].vel;click(hSeqField,0,4);
    check(ses.pattern(l).steps[2].vel<vel,"Step velocity uses the sequencer editing path");
    int len=ses.pattern(l).length;click(hBankNav,0,3);
    check(ses.pattern(l).length==len+1,"The EN16 can extend a pattern beyond sixteen");
    click(hBankNav,0,2);
    auto savedPat=ses.pattern(l),longPat=savedPat;
    longPat.length=kMaxSteps;ses.setPattern(l,longPat);draw();
    auto pt=toCase(ledArea[0]).getCentre();
    auto time=juce::Time::getCurrentTime();
    juce::MouseEvent scroll(juce::Desktop::getInstance().getMainMouseSource(),pt,juce::ModifierKeys(),
        0.f,0.f,0.f,0.f,0.f,this,this,time,pt,time,1,false);
    juce::MouseWheelDetails wheel{};wheel.deltaY=-1;
    for(int i=0;i<5;i++)mouseWheelMove(scroll,wheel);
    draw();
    check(ledFirst[0]==4 && !find(hStudio,sLamp,127).isEmpty(),"Wheel reaches the last four rows and stops at pattern end");
    keypress(sLamp,127);
    check(ses.banks[0].seqPage==7&&ses.pattern(l).steps[127].on!=longPat.steps[127].on,"Last LED edits step 128 and brings up its EN16 page");
    ses.setPattern(l,savedPat);ses.banks[0].seqPage=0;ses.banks[0].seqChosen=2;draw();
    click(hBankMode,0,0);
    keypress(sSlot,1);check(ses.bankUp[0]==1,"PBF4 slot selection reaches the running bank");
    keypress(sSlot,0);
    keypress(sDesign);draw();
    check(!find(hEq,-1).isEmpty() && !find(hInsHead,2,l+1).isEmpty(),"Design exposes the real EQ and three inserts");
    {
        // R7: the EQ must answer the hand in every Grid view (band dots would not drag; LOW seemed dead).
        auto eqDrag=[&](const char* where){
            const int lane=ses.banks[(size_t)juce::jlimit(0,1,eqSide)].target;
            if(lane<0||lane>=kLanes){check(false,where);return;}
            const auto was=eng.eqBand(lane,3);
            click(hEq,3,0,40);
            const auto now=eng.eqBand(lane,3);
            std::printf("       %s: lane %d band 4 %.2f dB -> %.2f dB (cfgOpen %d, cfg lane %d kind %d, eqSide %d)\n",where,lane+1,was.db,now.db,int(cfgOpen),cfg.lane,cfg.kind,eqSide);
            check(std::abs(now.db-was.db)>.5f,where);
            ses.userSet(cx::lane(lane,cx::kEqLow+1),Engine::eqKnobPlace(was.db));draw();
        };
        eqDrag("An EQ band dot drags in the two-column editor");
        const int lowCtl=cx::lane(l,cx::kEqLow);
        const float lowWas=ses.value(lowCtl),dbWas=eng.eqBand(l,0).db;
        click(hKnob,lowCtl,0,40);
        std::printf("       LOW knob %.3f -> %.3f, band 1 %.2f dB -> %.2f dB\n",lowWas,ses.value(lowCtl),dbWas,eng.eqBand(l,0).db);
        check(std::abs(ses.value(lowCtl)-lowWas)>.01f && std::abs(eng.eqBand(l,0).db-dbWas)>.1f,"The LOW knob moves the lane's low band");
        ses.userSet(lowCtl,lowWas);draw();
        keypress(sWide,0);
        eqDrag("An EQ band dot drags in the expanded editor");
        {
            // what a paint costs here, at a laptop's two pixels to the point: everything, and the EQ's patch alone
            auto cost=[&](juce::Rectangle<int> area,int n){
                const double t0=juce::Time::getMillisecondCounterHiRes();
                for(int i=0;i<n;i++)(void)createComponentSnapshot(area,false,2.f);
                return (juce::Time::getMillisecondCounterHiRes()-t0)/n;
            };
            const auto patch=toCase(eqRect).getSmallestIntegerContainer();
            std::printf("       paint, expanded editor: everything %.1f ms, the EQ's patch (%d x %d) %.1f ms\n",cost(getLocalBounds(),3),patch.getWidth(),patch.getHeight(),cost(patch,6));
            auto part=[&](const char* name,R r){auto a=toCase(r).getSmallestIntegerContainer();if(!a.isEmpty())std::printf("       paint,   %s (%d x %d) %.1f ms\n",name,a.getWidth(),a.getHeight(),cost(a,3));};
            part("the open sidebar",studioSidebar[0]);part("the deck",studioDeck);part("the left bank",colRect[0]);part("the mixer strip",R(studioDeck.getX(),studioEq.getBottom()+12,studioDeck.getWidth(),318));
            part("the foot",R(16,1301,2184,116));part("the bar",R(16,10,2184,70));
            std::printf("       window %d x %d\n",getWidth(),getHeight());
        }
        keypress(sWide,0);
    }
    sideTo(0);
    auto chooseVoice=[&](bool wet){
        for(int i=0;i<(int)cfgParams.size();++i)if(cfgParams[i].id=="model"){
            const auto& sp=cfgParams[i];
            int choice=wet?sp.choices.size():juce::roundToInt(sp.value*(sp.choices.size()-1));
            openCfgMenu(i); chooseCfgMenu(choice); draw(); return;
        }
    };
    chooseVoice(true);
    check(rhOpen[l] && eng.rh[l].source.load()<0,"Model menu opens Rabbit Hole without routing before a source is selected");
    keypress(sRhInputs,l);
    keypress(sRhCell,(l*kLanes+r)*rabbit::Width);
    check(eng.rh[l].source.load()==r,"Higher lane feeds an earlier wet lane");
    int donor=laneAtNumber(2);
    int role=(l*kLanes+donor)*rabbit::Width;
    keypress(sRhCell,role);
    click(hStudio,sRhCell,role,-35);
    keypress(sRhCell,role+rabbit::Rhythm);
    keypress(sRhCell,role+rabbit::Pre);
    keypress(sRhCell,role+rabbit::Tone);
    auto matrix=eng.inputsOf(l);
    check(matrix.row[r].v[0]==100 && matrix.row[donor].v[0]==65 && matrix.row[donor].v[1]==100 &&
          matrix.row[donor].v[rabbit::Tone]==100 && matrix.row[donor].v[rabbit::Pre]==1,"RH input matrix adds, trims and taps a second source");
    rabbitInput((donor*kLanes+r)*rabbit::Width,100);draw();
    check(eng.rh[donor].source.load()<0,"RH secondary send blocks a nested route");
    keypress(sRhInputs,l);
    keypress(sRhTab,l*2+1);
    click(hStudio,sRhPad,l*16+2,40);
    keypress(sRhGate,l);keypress(sRhBoost,2*l+1);keypress(sRhBoost,2*l+1);
    auto savedRh=ses.capture();
    check(savedRh.rabbitLanes[l].boost==6,"RH output boost captured");
    check(savedRh.rabbitLanes[l].gate && savedRh.rabbitLanes[l].xy[3]>.5f,"RH square drag and gate captured");
    keypress(sRhEdit,l);sideTo(0);
    chooseVoice(false);
    check(!rhOpen[l] && eng.rh[l].source.load()<0,"Choosing a normal model leaves Rabbit Hole");
    keypress(sRhEdit,l);keypress(sRhInputs,l);keypress(sRhCell,(l*kLanes+r)*rabbit::Width);
    keypress(sRhOff,l);
    check(eng.rh[l].source.load()<0,"RH bypass restores the lane voice");
    keypress(sRhEdit,l);
    keypress(sWide,0);sideTo(0);
    check(cfgDisplay.getWidth()>1000 && studioSidebar[1].isEmpty(),"Expanded graphical editor replaces the other column");
    click(hAct,aCfgView1+1);sideTo(0);
    check(cfgViewShown==1 && !find(hDisplay,0).isEmpty(),"Source routes to the native model display");
    click(hAct,aCfgView1+2);sideTo(0);
    check(cfgViewShown==2 && !find(hCfgDisp,0).isEmpty(),"Shape exposes its graphical edit surface");
    {
        // Exercise the actual hit map at zero, across the skewed range, and back from maximum.
        auto attackDrag = [&](float turn) {
            sideTo(0);
            for (auto h : dispHandles) if (h.xId=="fg_attack" && h.xPer>0) {
                auto start=h.at*zoom()+pageAt(), end=start.translated(turn*zoom()/h.xPer,0);
                auto ev=[&](juce::Point<float> at,bool moved){
                    auto t=juce::Time::getCurrentTime();
                    return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),at,juce::ModifierKeys(),
                        0.f,0.f,0.f,0.f,0.f,this,this,t,start,t,1,moved);
                };
                mouseDown(ev(start,false));mouseDrag(ev(end,true));mouseUp(ev(end,true));draw();sideTo(0);
                return true;
            }
            return false;
        };
        const float noteAttack=normOf("env_attack"), pitchTime=normOf("fg_ptime");
        Engine::SetupParam sp;
        check(eng.setupParamOf(cfg,"fg_attack",sp) && sp.page==2 && sp.group=="AMP" && sp.def==0.f &&
              paramPlain("fg_attack")==0.f,"Forge starts with its original transient and an AMP Attack knob on Shape");
        check(attackDrag(1.1f) && std::abs(paramPlain("fg_attack")-500.f)<.1f,"Dragging the AMP peak right reaches 500 ms");
        check(attackDrag(-1.1f) && paramPlain("fg_attack")==0.f,"The peak is reachable at maximum and drags back to zero");
        auto before=ses.knobs[0];
        ses.learnBegin(0);draw();
        check(attackDrag(.5f) && std::abs(paramPlain("fg_attack")-25.f)<1.f &&
              normOf("env_attack")==noteAttack && normOf("fg_ptime")==pitchTime,
              "Half travel gives 25 ms without moving Motion Attack or pitch fall");
        auto snap=ses.capture();
        bool stored=false;
        for(auto& kv:snap.setup[(size_t)l]) if(kv.first=="fg_attack" && std::abs(kv.second-.5f)<.01f) stored=true;
        check(stored,"Snapshot capture stores the Forge attack on the selected lane");
        ses.learnKeep();
        bool learned=false;
        for(auto& tie:ses.knobs[0].cfg)
            if(tie.id=="fg_attack" && tie.amount>0 && ses.cfgName(tie).contains("AMP") &&
               ses.cfgName(tie).contains("ATTACK")) learned=true;
        check(learned,"Macro Learn keeps the graph gesture as AMP ATTACK");
        ses.userSet(cx::kSnap,0.f);ses.knobs[0]=before;
        ses.setupByHand(cfg,"fg_attack",0.f);draw();sideTo(0);
    }
    click(hAct,aCfgView1+3);sideTo(0);
    check(cfgViewShown==3 && !find(hCfgDisp,0).isEmpty(),"Motion exposes its graphical edit surface");
    click(hAct,aCfgView1);
    keypress(sWide,0);keypress(sGr,0);testTick();draw();
    check(lowView && eng.grooveWatched(),"Groove requests engine analysis");
    keypress(sEq,0);testTick();draw();
    check(!lowView && eng.eqWatched(0)==l,"EQ follows the left bank again");
    keypress(sBoth,0);testTick();draw();
    check(eng.grooveWatched() && eng.eqWatched(0)==l && !eqGraph.isEmpty() && !lowGraph.isEmpty(),"Dual view keeps both native graphs active");
    keypress(sVisible,0);click(hMixSel,Session::surfaceOrder()[7]);
    check(eqSide==0,"Pin preserves the analyzer bank while selecting the other side");
    click(hMixSel,r);keypress(sVisible,0);keypress(sEq,0);
    keypress(sPerform);
    for(int mode:{sPerform,sDesign,sModules,sArrange}){
        keypress(mode);keypress(sOutput);
        check(ses.banks[1].target==kLanes && !find(hStudio,sTarget,1).isEmpty() && !find(hAct,aFinish).isEmpty(),"Master, drum bus and finish reachable");
        // (R8: MODULES and ARRANGE are pages; the master opened over one gives the deck, and closing it leaves the deck)
        keypress(sOutput);check(ses.banks[1].target==r && studioMode==(mode==sModules||mode==sArrange?(int)sPerform:mode),"Closing master restores the bank and workspace");
    }
    keypress(sOutput);keypress(sTarget,2);
    check(ses.banks[1].inspect.kind==4 && studioMode==sDesign,"Compressor opens in master configuration");
    keypress(sOutput);keypress(sPerform);
    auto count=ses.library.size();click(hAct,aSnapshot);check(ses.library.size()==count+1,"Capture stores a real snapshot");
    if(!ses.library.empty()){
        // (R8) ARRANGE and MODULES are pages with the organizer on them: a snapshot goes where the page puts it and the page stays
        keypress(sArrange);
        check(desk==dSong && studioMode==sArrange && ses.findSnap(grChip)!=nullptr && !find(hStudio,sOrgAdd,ses.indexOf(grChip)).isEmpty(),
              "ARRANGE opens its page with the newly captured snapshot in the organizer");
        keypress(sChipKey,1);keypress(sAdd);
        check(desk==dSong && ses.arrangement.size()==1 && (ses.arrangement[0].lanes&2)==0,"The page's key adds with the selected scope and stays on the page");
        keypress(sOrgAdd,ses.indexOf(grChip));
        if(ses.arrangement.size()==2){
            click(hArrKey,1,1);click(hArrKey,1,kLanes+3);
            auto& first=ses.arrangement[0];auto& second=ses.arrangement[1];
            check(first.snap==second.snap && first.lanes!=second.lanes && first.notes!=second.notes,
                  "Two instances of one snapshot retain independent lanes and notes");
            keypress(sGoPart,0);
            check(selPart==0 && !find(hArrKey,0,0).isEmpty() && find(hArrKey,1,0).isEmpty(),"A part chosen on its row is the part the panel edits");
            keypress(sGoPart,1);
            keypress(sEdit,aArrCopyAfter);
            check(ses.arrangement.size()==3 && ses.arrEdit>=0 && studioMode==sPerform && desk==dClosed,"Copy after opens a new part in Edit");
            if(ses.arrEdit>=0)keypress(sExit,aEditDrop);
            check(desk==dSong,"Leaving Edit returns to the ARRANGE page");
        }else check(false,"Two parts inserted");
        keypress(sModules);
        // (a stack that already does something is taken by its knob, as on the deck; an empty one by a press)
        if(find(hStudio,sKnob,4).isEmpty())click(hSnapKnob,4);else keypress(sKnob,4);
        testTick();draw();
        check(desk==dRack && selKnob==4 && !find(hStudio,sSlot,15).isEmpty() && find(hStudio,sKnob,8).isEmpty(),
              "MODULES opens its page: four stack knobs and sixteen macro places");
        keypress(sOrgSort,1);keypress(sOrgSort,0);
        keypress(sOrgAdd,ses.indexOf(grChip));
        if(!ses.knobs[4].snaps.empty() && ses.knobs[4].snaps.back()==grChip){
            int stop=(int)ses.knobs[4].snaps.size()-1;
            auto mask=ses.knobs[4].keysAt((size_t)stop);keypress(sStackKey,16*stop+15);
            check(desk==dRack && (ses.knobs[4].keysAt((size_t)stop)^mask)==Session::kBlendKey,"Stack chips include the independent M switch");
        }else check(false,"Stack stop added");
    }
    if(studioMode==sModules){
        keypress(sModules);
        check(studioMode==sPerform,"Second MODS tap returns to the deck");
    }
    keypress(sModules);keypress(sSlot,0);keypress(sControl,aLearn);
    check(ses.learning==0 && studioMode==sDesign,"Macro Learn carries into Design");
    if(ses.learning>=0)keypress(sExit,aLearnDrop);
    check(ses.learning<0 && studioMode==sModules,"Dropping Learn returns to Modules");
    keypress(sDesign);keypress(sWide,1);sideTo(1);
    check(cfgDisplay.getWidth()>1000 && studioSidebar[0].isEmpty(),"Right bank expands independently");
    keypress(sWide,1);keypress(sPerform);
    if(!eng.isRunning())click(hAct,aRun);
    const auto t=eng.songPos();
    juce::AudioBuffer<float> blocks(2,512);
    for(int mode:{sDesign,sModules,sArrange,sLibrary,sPerform}){
        keypress(mode);for(int k=0;k<12;k++)eng.render(blocks);
    }
    check(eng.isRunning() && eng.songPos()>t,"The transport continues through all workspace changes");
    {
        // (R7) KILL with the rig stopped is the whole of a panic: voices in their release, echoes to come, every effect.
        // (What a panic itself leaves, some 40 dB down and gone in two seconds, is the same after either: not yet run to ground.)
        const bool ran=eng.isRunning();
        const int send=cx::lane(l,cx::kSendB);const float sendWas=ses.value(send);
        juce::AudioBuffer<float> b(2,512);
        auto peak=[&](int n){float p=0;for(int i=0;i<n;i++){b.clear();eng.render(b);p=std::max(p,b.getMagnitude(0,512));}return p;};
        eng.clearTails=false;
        ses.userSet(send,1.f);eng.setRunning(true);peak(400);
        eng.setRunning(false);peak(6);peak(30);const float left=peak(30);       // (left alone: what still rings two thirds of a second on)
        eng.setRunning(true);const float playing=peak(400);
        eng.setRunning(false);const float ringing=peak(6);
        eng.clearTails=true;peak(30);const float killed=peak(30);
        eng.setRunning(true);peak(400);eng.setRunning(false);peak(6);
        eng.panic();peak(30);const float panicked=peak(30);
        std::printf("       playing %.4f; stopped, ringing %.4f; two thirds of a second on: left alone %.5f, after KILL %.5f, after the whole panic %.5f\n",playing,ringing,left,killed,panicked);
        check(playing>.01f && left>.02f && killed<left*.2f && killed<panicked*1.5f,"KILL with the rig stopped does all that a panic does");
        ses.userSet(send,sendWas);eng.setRunning(ran);peak(4);
    }
    {
        // Run a complete bar through both 4x4 panels. Inspect the print
        // texture, including removal of the previous highlight on wrap.
        Pattern hold;hold.length=16;hold.steps[0].on=true;hold.steps[0].gate=16;
        LanePlayer player;player.pitched=true;player.pat=hold;
        const double spb=48000.*60./132.;
        int attacks=0;bool aligned=true;
        for(int sample=0;sample<16*spb;sample+=512){
            juce::MidiBuffer notes;
            player.render(sample/spb,(sample+512)/spb,spb,512,notes,sample/spb);
            for(auto event:notes)if(event.getMessage().isNoteOn()){
                // A non-integral bar boundary lands on the preceding whole sample.
                aligned &= sample+event.samplePosition==int(std::floor(4*spb*attacks+1.e-6));
                ++attacks;
            }
        }
        check(aligned&&attacks==5,"A 16-step pitched hold at 132 BPM sends one note-on per bar");
        Pattern old[2];bool seq[2];
        for(int sd=0;sd<2;sd++){
            auto& bank=ses.banks[sd];seq[sd]=bank.seq;
            old[sd]=ses.pattern(bank.target);ses.setPattern(bank.target,hold);
            ses.seqSet(sd,true);
        }
        draw();
        juce::Image sheet(juce::Image::ARGB,getWidth(),getHeight(),true,juce::SoftwareImageType());
        bool sweep=true;int last=-1,changes=0;
        for(int n=0;n<500 && changes<17;n++){
            eng.render(blocks);
            const int at=int(eng.songPos()/kStepBeats)%16;
            if(at==last)continue;
            gridFrame();
            juce::RectangleList<int> clip;
            for(int sd=0;sd<2;sd++)for(int e:{last,at})
                if(e>=0)clip.add(toCase(encCells[sd][e].expanded(0,10)).getSmallestIntegerContainer());
            G ink(sheet);ink.reduceClipRegion(clip);
            printing=true;collect=false;skin.setMode(Skin::Mode::print);drawAll(ink);
            skin.setMode(Skin::Mode::pictures);printing=false;collect=true;
            for(int sd=0;sd<2;sd++){
                sweep &= gridHead[sd]==at && seqLast[sd]==at;
                for(int e=0;e<16;e++){
                    auto cell=encCells[sd][e];
                    // (R7) by its lamp alone: the lamp's own middle, lit near white on the step playing (it was the name's plate)
                    auto pt=toCase(R(cell.getCentreX(),cell.getCentreY()-43,0,0)).getPosition();
                    bool bright=sheet.getPixelAt(int(pt.x),int(pt.y)).getBrightness()>.85f;
                    sweep &= bright==(e==at);
                }
            }
            last=at;++changes;
        }
        check(sweep&&changes==17,"Both EN16s illuminate one current step across a held bar and wrap");
        for(int sd=0;sd<2;sd++){
            ses.setPattern(ses.banks[sd].target,old[sd]);ses.seqSet(sd,seq[sd]);
        }
        draw();
    }
    keypress(sTools);check(desk==dTools && studioOn(),"Tools keeps Grid in control");
    for(int legacy:{(int)pMain,(int)pLibrary,(int)pMacros,(int)pPockets,(int)pArrange}){
        keypress(sOriginal,legacy);check(!studioOn() && page==legacy,"Explicit original view opens from Tools");
        keypress(sBackGrid);check(studioOn() && desk==dClosed,"Visible return key restores Grid");
        keypress(sTools);
    }
    keypress(sOriginal);keyPressed(juce::KeyPress('B',juce::ModifierKeys(),'b'));draw();
    check(!banksOn && !studioOn(),"Classic view remains available behind the original Banks view");
    keypress(sBackGrid);check(studioOn(),"Classic returns with the same visible button");
    keyPressed(juce::KeyPress('B',juce::ModifierKeys(),'b'));draw();
    check(studioOn() && desk==dTools,"B cannot strand the performer in Banks");
    keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));draw();
    check(desk==dClosed && studioOn(),"Escape closes Tools");
    keypress(sTools);keypress(sGo,pPockets);
    check(desk==dSpace && eng.pocketsWatched() && !find(hPocket,l).isEmpty(),"Pockets uses the engine maps in Grid");
    float home=eng.target(cx::pk(l,1));click(hPocket,l,0,home>.5f?-28.f:28.f);
    check(eng.target(cx::pk(l,1))!=home,"Pocket width follows map drag");
    keypress(sDone);check(!eng.pocketsWatched(),"Leaving Pockets releases analysis");
    keypress(sLibrary);
    check(studioOn() && desk==dBrowser && studioMode==sLibrary,"LIBRARY opens its page");
    if(!ses.library.empty()){
        auto id=ses.library.back().id;
        int index=ses.indexOf(id);keypress(sSelectChip,index);bool fav=ses.isFav(id);
        keypress(sFav,index);check(fav!=ses.isFav(id),"Favorite is stored in the session");
        keypress(sFav,index);keypress(sSearch);
        keyPressed(juce::KeyPress('B',juce::ModifierKeys(),'b'));draw();
        check(desk==dBrowser && query=="b","Search consumes shortcuts as text");
        keypress(sClearQuery);gridAction(sScopeSet,1);draw();
        bool mask=true;for(int i=0;i<kLanes;++i)mask&=(((grKeys>>Session::surfaceOrder()[(size_t)i])&1u)!=0)==(i<6);
        check(mask,"Left scope uses hardware order");keypress(sScopeSet,0);
        // (R8) the page's own tools: which snapshots are shown, and in what order
        const int shownAll=(int)orgList(2).size();
        query="NO SUCH CHIP";libTaken=1;libUsed=2;libCell=4;draw();
        keypress(sFilter,3);
        check(query.isEmpty()&&!libTaken&&!libUsed&&libCell==-1&&browserFilter==3&&
              (int)orgList(2).size()==shownAll,"ALL removes stacked library filters and search");
        keypress(sLibUsed,3);const int unused=(int)orgList(2).size();keypress(sLibUsed,0);
        keypress(sLibTaken,1);const int today=(int)orgList(2).size();keypress(sLibTaken,0);
        check(shownAll>0 && unused<shownAll && today==shownAll,"LIBRARY shows by use and by when a snapshot was taken");
        keypress(sOrgSort,3);check(orgSort==3 && orgLike==grChip && (int)orgList(2).size()==shownAll,"LIKE THIS orders by the chosen snapshot and drops none");
        keypress(sOrgSort,0);
        keypress(sLibrary);check(desk==dClosed && studioMode==sPerform,"LIBRARY pressed again gives the deck back");
    }
    keypress(sArrange);
    if(!ses.arrangement.empty())keypress(sGoPart,0);
    check(studioOn() && desk==dSong && !find(hArrKey,0,0).isEmpty(),"Timeline provides per-instance switches");
    if(!ses.arrangement.empty()){
        auto before=ses.arrangement[0].lanes;click(hArrKey,0,0);
        check(ses.arrangement[0].lanes==(before^1u),"Timeline edits only its own chip");
        auto n=ses.arrangement.size();keypress(sAdd);
        check(desk==dSong && ses.arrangement.size()==n+1,"Insert stays on the timeline");
        int part=selPart;keypress(sEdit,aArrCopyBefore);
        check(ses.arrEdit>=0 && desk==dClosed,"Copy before returns to deck for editing");
        if(ses.arrEdit>=0)keypress(sExit,aEditDrop);
        check(desk==dSong && selPart==part,"Drop returns to the full timeline");
    }
    int old=ses.arrsIndex();keypress(sCopySaved);
    check(ses.arrsIndex()!=old,"Arrangement copy is independently editable");
    keypress(sSelectSaved,old);keypress(sSelectSaved,-1);check(ses.arrsIndex()==old,"Confirmed selection restores arrangement");
    keypress(sModules);
    check(studioOn() && desk==dRack && !find(hStudio,sSlot,15).isEmpty(),"Module rack opens with all sixteen macro slots");
    keypress(sSlot,0);keypress(sControl,aLearn);
    check(ses.learning==0 && studioMode==sDesign && desk==dClosed,"Rack learn opens Design");
    if(ses.learning>=0)keypress(sExit,aLearnDrop);
    check(desk==dRack,"Learn returns to rack");
    if(selKnob!=4)gridAction(sKnob,4);
    draw();keypress(sStackAppend,1);
    check(desk==dRack && !find(hStudio,sStackKey,16*((int)ses.knobs[4].snaps.size()-1)+15).isEmpty(),"Stack append stays on the rack with blend switches");
    keypress(sMacroOp,1);keypress(sTab,2);
    check(!ses.stacks.empty()&&!find(hStudio,sPaste,0).isEmpty(),"Stack saved to reusable controls");
    old=ses.moduleIndex();keypress(sCopySaved);
    check(ses.moduleIndex()!=old,"Module copy is independent");
    keypress(sSelectSaved,old);keypress(sSelectSaved,-1);
    check(ses.moduleIndex()==old,"Confirmed selection restores original module");
    keypress(sPerform);
    {
        // (R8) GLIDE taken on the hardware's first encoder is said on that bank's screen EN16
        const bool before=!find(hKnob,cx::kGlide).isEmpty();
        auto keep=gridGlideOn;
        gridGlideOn=[](int bank){return bank==0;};testTick();draw();
        const bool shown=!find(hKnob,cx::kGlide).isEmpty();
        const bool lit=glideShown[0]&&!glideShown[1];
        gridGlideOn=keep;testTick();draw();
        check(!before && shown && lit && find(hKnob,cx::kGlide).isEmpty(),"GLIDE taken on a bank's first encoder is shown on its screen EN16");
    }
    bool tracked=true;
    for(int i=0;i<12;++i){
        int fader=i<11?Session::surfaceOrder()[(size_t)i]:Engine::kMixFaders;
        const float v=(i+1)/16.f;
        ses.setupByHand({Engine::kMixPage,0,0},i<11?Engine::mixId(fader):String(Engine::kOutputMasterId),v);
        gridWatchFaders();
        tracked&=std::abs(gridMixWas[(size_t)fader]-v)<.0001f && !gridTracks[(size_t)fader].isEmpty();
    }
    check(tracked,"All 12 mixer targets tracked with no meter change or audio render");
    for(int mode:{sPerform,sDesign}){
        keypress(mode);
        const float start=eng.mixFader(l),d=gridTracks[(size_t)l].getHeight()-28.f;
        click(hMixFader,l,0,d*zoom()*.33f);
        check(std::abs(eng.mixFader(l)-start-.33f)<.005f,"Mouse movement matches mixer track length");
    }
    keypress(sPerform);
    bool macroOK=true;int macroCount=0;
    for(int k=0;k<4;k++)if(ses.knobLive(k)){
        ++macroCount;float v=eng.target(cx::kSnap+k)>.5f?.22f:.78f;
        ses.userSet(cx::kSnap+k,v);gridWatchFaders();
        macroOK&=std::abs(gridMacroWas[(size_t)k]-v)<.0001f;
    }
    check(macroOK && macroCount>0,"PBF4 caps track assigned macro targets before an audio block");
    keypress(sDesign);
    int lane=ses.banks[0].target;
    if(lane>=0&&lane<kLanes){
        ses.setInsert(lane,0,-1);draw();int tag=8*(lane+1);
        click(hInsPick,tag,effectIndex("TAPE")+1);
        check(eng.insertType(lane,0)==effectIndex("TAPE"),"Design quick pick installs a real insert");
        click(hInsHead,0,lane+1);check(!find(hInsPick,tag,effectIndex("SHIFT")+1).isEmpty(),"All effects remain available in any slot");
        click(hInsPick,tag,0);check(eng.insertType(lane,0)<0,"Empty removes only the specified insert");
    }
    keypress(sPerform);
    keypress(sTools);keypress(sOriginal);keyPressed(juce::KeyPress(juce::KeyPress::F6Key));draw();
    check(studioOn(),"F6 still recovers from the original surface");
    {
        auto model=juce::JSON::parse(R"({"title":"Air","ref":{"knobs":[1,1,1],"envelopes":[[],[],[],[0.05,0,0.06,0,1]]}})");
        check(eng.loadRhProfile(0,model) && eng.rhProfile[0].memory.load()>.95f,"RH reads exported sustain");
        check(!eng.loadRhProfile(0,juce::var()),"RH rejects missing profile");
        eng.rh[l].source=r;eng.rh[l].val[0]=.63f;eng.rh[l].gate=true;
        ses.selectTarget(0,l);keypress(sPerform);keypress(sRhTab,l*2+1);draw();
        check(!find(hStudio,sRhPad,l*16+2).isEmpty(),"Perform exposes Model Morph");
        keypress(sRhTab,l*2);draw();
        auto square=find(hStudio,sRhPad,l*16+6);
        check(!square.isEmpty() && std::abs(square.getWidth()-square.getHeight())<2 &&
              !find(hStudio,sRhTask,l*32+4).isEmpty(),"Perform exposes square RH pad and Freeze");
        keypress(sRhTask,l*32+14);
        check(!find(hStudio,sExpand,0).isEmpty(),"RH lane view exposes the lane editor");
        keypress(sRhTask,l*32+14);
        check(!find(hStudio,sRhPad,l*16+6).isEmpty(),"RH lane view returns to the square pad");
        keypress(sRhTask,l*32+20);
        keypress(sRhTask,l*32+21);
        check(!find(hStudio,sRhPad,l*16+10).isEmpty()&&!find(hStudio,sRhPad,l*16+14).isEmpty()&&eng.rh[l].path.load()==1,"FUSE exposes controls and selects a path");
        keypress(sRhTask,l*32+20);
        bool motion=false;
        for(auto& sp:eng.setupParams({0,l,0}))if(sp.id=="m1_target"){
            motion=sp.choices.contains("RH FUSE") && sp.choices.contains("RH NEXT") && sp.choices.contains("RH EVOLUTION") && sp.choices.contains("RH VARIANT") &&
                   sp.choices.contains("RH SUSTAIN") && sp.choices.contains("RH CONTINUITY");
        }
        check(motion,"RH axes, sustain and continuity available as Motion targets");
        auto previous=Session::stateFileForTests;
        auto dir=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(juce::Uuid().toString());
        Session::stateFileForTests=dir.getChildFile("session.json");
        auto bank=std::make_shared<rabbit::Bank>();bank->pcm.resize(114000);bank->pcm[33]=4321;
        check(eng.saveRh(l,bank),"Save frozen RH bank");
        eng.rh[l].val[6]=.71f;eng.rh[l].val[7]=.22f;eng.rh[l].val[8]=.32f;eng.rh[l].val[9]=.48f;
        eng.rh[l].val[10]=.72f;eng.rh[l].val[14]=.24f;eng.rh[l].boost=39;eng.rh[l].pattern=3;eng.routeRh(l,matrix,r);
        const auto firstPin=pinKey(l)+"0";
        ses.jumboPins.set(firstPin,"#6");
        auto saved=juce::JSON::parse(juce::JSON::toString(ses.stateVar()));
        ses.jumboPins.clear();
        eng.openRh(l,"");eng.rhBanks.clear();eng.rh[l].pattern=0;
        for(int j=6;j<10;j++)eng.rh[l].val[j]=0;
        eng.rh[l].source=-1;eng.rh[l].val[0]=0;eng.rh[l].gate=false;
        eng.routeRh(l,{});eng.rh[l].boost=0;eng.rh[l].path=0;eng.rh[l].val[10]=0;eng.rh[l].val[14]=0;ses.takeState(saved);
        check(eng.rh[l].path.load()==1&&std::abs(eng.rh[l].val[10].load()-.72f)<.001f&&std::abs(eng.rh[l].val[14].load()-.24f)<.001f,"RH FUSE survives JSON round trip");
        check(eng.rh[l].boost.load()==39,"RH output boost survives JSON round trip");
        check(eng.inputsOf(l)==matrix,"RH independent sends survive JSON round trip");
        check(ses.jumboPins[firstPin]=="#6","Custom pins survive a session round trip");
        check(eng.rh[l].source.load()==r && eng.rh[l].gate.load() && std::abs(eng.rh[l].val[0].load()-.63f)<.001f,
              "RH routing, gate and pad survive JSON round trip");
        auto* restored=eng.rh[l].frozen.load();
        check(restored&&restored->frames()==1000&&restored->pcm[33]==4321&&eng.rh[l].pattern.load()==3&&
              std::abs(eng.rh[l].val[6].load()-.71f)<.001f&&std::abs(eng.rh[l].val[7].load()-.22f)<.001f&&
              std::abs(eng.rh[l].val[8].load()-.32f)<.001f&&std::abs(eng.rh[l].val[9].load()-.48f)<.001f,
              "RH frozen audio, rhythm, axes, sustain and mix survive disk recall");
        Session::stateFileForTests=previous;dir.deleteRecursively();
        ses.newTrack();
        check(eng.rh[l].source.load()==-1,"NEW clears RH");
    }
    {
        auto audio=std::make_unique<Engine>();
        audio->prepare(48000.,256);
        float signal[256]{};
        audio->setLiveInputForTests(signal,signal);
        audio->setLaneIn(r,3,false,0.f);
        audio->setMixFader(r,0.f);
        audio->rh[l].source=r;audio->rh[l].val[0]=.5f;
        audio->solo=l;
        juce::AudioBuffer<float> out(2,256);
        bool finite=true;
        auto chooseRh=[&](String id,String value){
            for(auto& sp:audio->setupParams({0,l,0}))if(sp.id==id && sp.choices.contains(value))
                audio->setSetup({0,l,0},id,float(sp.choices.indexOf(value))/(sp.choices.size()-1));
        };
        chooseRh("m1_src","SINE");chooseRh("m1_rate","1/4");chooseRh("m1_target","RH EVOLUTION");
        audio->setSetup({0,l,0},"m1_depth",1.f);
        audio->setRunning(true);
        float low=1,high=0;
        for(int i=0;i<135;i++){
            for(int j=0;j<256;j++)signal[j]=.15f*std::sin((i*256+j)*.03f);
            audio->render(out);
            float x=audio->rh[l].shown[6].load();
            low=std::min(low,x);high=std::max(high,x);
            for(int j=0;j<256;j++)finite &= std::isfinite(out.getSample(0,j));
        }
        check(high-low>.1f,"Motion drives audible RH evolution during playback");
        check(finite && audio->laneSq[l]>.001 && audio->laneSq[r]==0,"RH audible with silent source fader and destination soloed");
        float silent[256]{};
        audio->setLiveInputForTests(silent,signal);
        audio->setLaneIn(r,1,false,0.f);
        audio->setLaneIn(donor,2,false,0.f);
        audio->setMixFader(donor,0.f);
        audio->rh[l].val[9]=0;
        auto pair=rabbit::Inputs::single(r);
        pair.row[donor].v[rabbit::Audio]=100;
        audio->routeRh(l,pair,r);
        for(int i=0;i<150;i++)audio->render(out);
        check(audio->laneSq[l]>.001 && audio->laneSq[donor]==0,"RH second input audible with silent primary and donor fader down");
        audio->setSetup({0,l,0},"m1_depth",.5f); // bipolar depth, neutral for the pitch measurement
        audio->rh[l].val[0]=0;audio->rh[l].val[6]=1;audio->rh[l].val[7]=.5f;
        audio->rh[l].val[9]=1;audio->rh[l].val[10]=1;
        pair.row[donor].v[rabbit::Audio]=0;
        pair.row[donor].v[rabbit::Tone]=100;
        audio->routeRh(l,pair,r);
        float fundamental[256]{};
        audio->setLiveInputForTests(fundamental,signal);
        for(int i=0;i<180;i++){
            for(int j=0;j<256;j++){
                float a=float((i*256+j)*6.28318530718*440/48000);
                fundamental[j]=.1f*std::sin(a);signal[j]=.1f*std::sin(2*a);
            }
            audio->render(out);
        }
        auto tape=audio->rhHistory(l).take(false,12000);
        auto component=[&](double hz){
            double re=0,im=0;
            for(int i=0;i<int(tape.size())/2;i++){
                double a=6.28318530718*hz*i/48000;
                re+=tape[i*2]*std::cos(a);im+=tape[i*2]*std::sin(a);
            }
            return std::hypot(re,im)/(6000.*32768);
        };
        check(component(880)>.04&&component(440)<.01&&audio->mixDb[l].load()>-35,
              "RH harmonic transfer reaches the live lane and Freeze history");

    }
    {
        eng.setInsertType(l,0,effectIndex("DELAY"));
        auto* delay=eng.processorFor({1,l,0});
        auto* send=eng.processorFor({2,0,0});
        bool dry=delay && send;
        juce::AudioBuffer<float> buf(2,512);
        juce::MidiBuffer midi;
        for(auto* fx:{delay,send})if(fx){
            const bool insert=fx==delay;
            for(int k=0;k<3;++k){
                for(int ch=0;ch<2;++ch)std::fill_n(buf.getWritePointer(ch),512,.125f);
                fx->tailGate(k==0,true,insert);
                fx->processBlock(buf,midi);
                if(k>0)for(int ch=0;ch<2;++ch)for(int i=0;i<512;++i)
                    dry &= std::abs(buf.getSample(ch,i)-(insert?.125f:0.f))<.00001f;
            }
            fx->tailGate(false,false,insert);
        }
        check(dry,"Held KILL passes dry stereo through a delay and silences the return");
    }
    {
        // Exercise real arrangement recall and the exact engine values sampled
        // by Stage::rings, with a visible EN16 knob on a one-bar morph.
        eng.setRunning(false);eng.render(blocks);
        ses.newTrack();gridChoose(sPerform);ses.selectTarget(0,l);ses.seqSet(0,false);
        const int ctl=cx::lane(l,0);
        eng.set(ctl,.15f);eng.render(blocks);auto a=ses.take();
        eng.set(ctl,.85f);eng.render(blocks);auto b=ses.take();
        ses.arrangement.clear();ses.arrAdd(a);ses.arrAdd(b);
        ses.arrSet(0,1,0);ses.arrSet(1,2,3);
        ses.arrPlay();
        juce::Image scratch(juce::Image::ARGB,1,1,true,juce::SoftwareImageType());
        G ink(scratch);ink.reduceClipRegion(juce::Rectangle<int>());
        recorded.clear();recording=true;collect=true;skin.setMode(Skin::Mode::record,&recorded);
        drawAll(ink);recording=false;skin.setMode(Skin::Mode::pictures);
        recorded.place(zoom(),pageAt().x,pageAt().y);recorded.settle();
        const Parts::Knob* cap=nullptr;
        for(auto& h:hits)if(h.kind==hKnob && h.a==ctl && colRect[0].contains(h.r.getCentre()))cap=gridAnchor(ctl,h.r);
        int moving=0;float previous=-1;double longest=0;
        for(int frame=0;frame<500 && ses.arrPlaying();++frame){
            eng.render(blocks);
            auto begin=juce::Time::getMillisecondCounterHiRes();
            ses.arrTick();
            longest=std::max(longest,juce::Time::getMillisecondCounterHiRes()-begin);
            if(ses.arrPart()!=1||!cap)continue;
            float v=eng.handShown(cap->ctl);
            if(v>.16f&&v<.84f&&v>previous&&std::abs(v-shownOf(ctl))<.001f)++moving;
            previous=v;
        }
        std::printf("Arrangement morph: %d intermediate pointer values, longest recall tick %.2f ms\n",moving,longest);
        check(cap&&cap->pointer()&&moving>20&&previous>.84f,"Arrangement morph drives the EN16 pointer through intermediate positions");
        ses.arrStop();
    }
    std::printf("GRID CHECK   %d passed, %d failed\n",passed,failures);
    return failures?1:0;
}
