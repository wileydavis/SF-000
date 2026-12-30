// Mini-J on the stage: the box itself, slotted into the deck where the PBF4 stands, between the two EN16s. It is played with
// the same hands the board has (MiniPanel.h); this file only draws it and says what the mouse did. Wiley, Dec 23: "in the place
// of the PBF4, you could have what looks like the mini-j slotted into that space... That way the mini-j would operate just
// like the real thing while composing snapshots."
namespace gs
{
    // A fader's four macros: red, orange, yellow, green, the order colour counts in here. PARAMETER's eleven go on from there round
    // to magenta (HandTable.h). STACK is plain white, the way the instrument is played, and LEVEL is blue.
    static Colour handColour(int p){const auto* c=hand::colour(p);return Colour(c[0],c[1],c[2]);}
    static Colour ringColour(const MiniPanel& m,int c){return m.mode(c)==MiniPanel::parameter?handColour(m.param(c)):m.mode(c)==MiniPanel::level?ice:paper;}
    const Colour olive(0xff6a7046), tan(0xffb39c72), rust(0xffd9632a), bone(0xffe6dec8), slot(0xff12281c), etch(0xff1b1e10);
}
void Screen::gridMini(G& g,R r)
{
    using namespace gs;
    if(collect)miniBox=r;
    if(off(g,r))return;
    auto& m=*miniPanel;
    // a tan tub in the deck's opening, and the olive lid standing on it
    const auto lid=r.reduced(5);
    if(recording){
        for(int k=0;k<2;k++){
            const auto q=k?lid:r;
            recorded.plates.push_back({q,(k?olive:tan).getARGB(),skin.clipNow(),0.f,Parts::seedOf(q)});
        }
    }else{
        if(vis(g,r)){g.setColour(tan.darker(.35f));g.fillRoundedRectangle(r,7);}
        if(vis(g,lid)){
            g.setGradientFill(juce::ColourGradient(olive.brighter(.06f),lid.getX(),lid.getY(),olive.darker(.14f),lid.getX(),lid.getBottom(),false));
            g.fillRoundedRectangle(lid,6);
        }
    }
    r=lid.reduced(9,10);
    const float cw=r.getWidth()/4,tall=juce::jlimit(.7f,1.f,r.getHeight()/603.f),ring=std::min(44.f,cw*.405f);
    // the printed decal's upper part (the unit's own: docs/BOX.md): the name, a bar's steps for four lanes, what the lights mean
    auto head=r.removeFromTop(92*tall);
    const auto print=[&](R q,const String& t,float ht,Colour c,int pos){
        if(recording||!vis(g,q))return;
        auto f=face(BinaryData::B612Regular_ttf,BinaryData::B612Regular_ttfSize,ht*.80f,.02f).boldened();
        textRaw(g,t,q,f,c,pos<0?juce::Justification::centredLeft:pos>0?juce::Justification::centredRight:juce::Justification::centred);
    };
    const Colour shade(0xff454a2c);
    if(!recording&&vis(g,head)){
        const float x=head.getX()+6,y=head.getY()+2,w=head.getWidth()-12,k=head.getHeight()/92.f;
        // (the name is engraved as the top bar's nameplate is, one stroke wide)
        juce::Path mark;
        const auto stroke=[&](int i,std::initializer_list<int> pts){bool first=true;for(int q:pts){const float px=x+8*k+(26*i+8.5f*(q%3))*k,py=y+9*k+17*k*(q/3);if(first)mark.startNewSubPath(px,py);else mark.lineTo(px,py);first=false;}};
        stroke(0,{6,0,4,2,8});stroke(1,{1,7});stroke(2,{6,0,8,2});stroke(3,{1,7});stroke(4,{3,5});stroke(5,{2,8,6,3});
        g.setColour(bone);g.strokePath(mark,juce::PathStrokeType(5*k,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        g.setColour(rust);g.fillRect(R(x+5*k,y+54*k,w*.36f,4*k));
        print(R(x+5*k,y+61*k,w*.42f,18*k),"STRANGE FREQUENCIES",13.5f*k,bone,-1);
        static const int on[4]={0x1111,0x4444,0x2449,0x0810};
        const float sx=x+w*.45f,step=w*.55f/16;
        for(int row=0;row<4;row++)for(int i=0;i<16;i++){
            g.setColour(on[row]>>i&1?(row?bone:rust):shade);
            g.fillRect(R(sx+step*i,y+(5+13*row)*k,step*.66f,7.5f*k));
        }
        const float ly=y+71*k,q=9*k;
        const auto sw=[&](float px,Colour c){g.setColour(c);g.fillRect(R(px,ly-q*.5f,q,q));};
        sw(sx,bone);print(R(sx+14*k,ly-9*k,70,18*k),"STACK",13.5f*k,bone,-1);
        sw(sx+62*k,ice);print(R(sx+76*k,ly-9*k,70,18*k),"LEVEL",13.5f*k,bone,-1);
        for(int i=0;i<hand::kParams;i++){g.setColour(handColour(i));g.fillRect(R(sx+(122+4.2f*i)*k,ly-q*.5f,4.3f*k,q));}
        print(R(sx+172*k,ly-9*k,90,18*k),"PARAMETER",13.5f*k,bone,-1);
    }
    for(int c=0;c<4;c++){
        R col=r.withWidth(cw).translated(cw*c,0);
        // the encoder: its cap, and the twelve lights round it, which are all the box itself has to say
        auto dial=col.removeFromTop(ring*2+16);
        const float x=dial.getCentreX(),y=dial.getCentreY();
        const auto light=ringColour(m,c);
        const auto mode=m.mode(c);
        if(recording)skin.recordKnob(x,y,ring>40?40:28,-1,Parts::kPlain,0,rust,0,0,-1);
        else if(!printing&&!three&&vis(g,dial)){
            g.setColour(black.withAlpha(.4f));g.fillEllipse(x-25,y-20,50,52);
            juce::Path flutes;
            for(int i=0;i<48;i++){
                const float t=i*juce::MathConstants<float>::twoPi/48,q=i%4<2?25.f:22.5f;
                const juce::Point<float> p(x+std::sin(t)*q,y-std::cos(t)*q);
                if(i)flutes.lineTo(p);else flutes.startNewSubPath(p);
            }
            flutes.closeSubPath();
            g.setColour(rust.darker(.25f));g.fillPath(flutes);
            g.setGradientFill(juce::ColourGradient(rust.brighter(.15f),x-10,y-16,rust.darker(.1f),x+10,y+16,false));g.fillEllipse(x-18,y-18,36,36);
            g.setColour(rust.darker(.3f));g.drawEllipse(x-12,y-12,24,24,1.2f);
        }
        const float breath=m.breath(c,gs::now());
        if(!recording&&vis(g,dial.expanded(4)))for(int i=0;i<=MiniPanel::kRing;i++){       // (the last is the foot's: on the box it beats, here it is lit while it plays)
            const float t=(-150.f+30.f*i)*juce::MathConstants<float>::pi/180.f,v=i<MiniPanel::kRing?m.ringAt(c,i,gs::now())*m.ringLevel(c)*breath:m.redFoot(c)?m.footAt(c,gs::now()):eng.isRunning()?.6f:0.f;
            const auto light=i==MiniPanel::kRing&&m.redFoot(c)?slots[0]:ringColour(m,c);
            const float px=x+std::sin(t)*ring,py=y-std::cos(t)*ring;
            g.setColour(etch);g.fillEllipse(px-5.5f,py-5.5f,11,11);
            if(v>.03f){
                g.setColour(light.withAlpha(.30f*v));g.fillEllipse(px-11,py-11,22,22);
                g.setColour(Colour(0xff7f8776).interpolatedWith(light,.3f+.7f*v));g.fillEllipse(px-4.5f,py-4.5f,9,9);
                g.setColour(juce::Colours::white.withAlpha(.7f*v));g.fillEllipse(px-2,py-2,4,4);
            }else{g.setColour(Colour(0xff7f8776));g.fillEllipse(px-4,py-4,8,8);}
        }
        hit(dial.withSizeKeepingCentre(ring*2,ring*2),hStudio,sMiniKnob,c);
        // what the box does not say, the app does: what the encoder is on, and the fader's macro
        auto label=col.removeFromTop(23);
        const bool out=m.muted(c);
        const int own=mode==MiniPanel::stack&&!m.tempoUp()?ses.travelOwn(MiniPanel::stackOf(c)):TravelRun::itself;       // (taken from its journey, or on the way back to it: that, in place of its name)
        const auto says=out?String("MUTE"):own!=TravelRun::itself?m.travelWord(c):m.shows(c);
        if(!recording)gridText(g,label,says.isEmpty()?String("STACK ")+String(c+1):gridName(says,label.getWidth(),18,true),18,says.isEmpty()?etch:out?slots[0].brighter(.25f):mode!=MiniPanel::level?bone:light.brighter(.1f));
        if(!recording&&!out&&mode==MiniPanel::parameter&&vis(g,label)){g.setColour(light);g.fillRoundedRectangle(R(x-17,label.getBottom()-2,34,3.5f),1.7f);}      // (its colour under its name, which stays as easy to read as any)
        // the key, at the foot
        const float side=std::min(cw-18.f,88.f*tall);
        auto foot=col.removeFromBottom(side+10).withSizeKeepingCentre(side,side);
        const auto lit=mode==MiniPanel::parameter?handColour(m.param(c)):slots[m.slot(c)];
        const int press=m.keyDown(c)||miniLatch==c?Parts::kHeld:Parts::kUp;
        const auto cap=m.holding(c)?lit:bone;
        if(!recording&&vis(g,foot.expanded(4))){g.setColour(etch);g.fillRoundedRectangle(foot.expanded(4),4);}
        if(recording)skin.key(g,foot,cap,press);
        else if(vis(g,foot)){
            g.setColour(cap);g.fillRoundedRectangle(foot,4);
            const auto top=foot.reduced(side*.17f);
            g.setColour(cap.darker(.22f));
            for(int k=0;k<4;k++)g.drawLine(k%2?foot.getRight()-2:foot.getX()+2,k/2?foot.getBottom()-2:foot.getY()+2,k%2?top.getRight():top.getX(),k/2?top.getBottom():top.getY(),1.2f);
            g.drawRect(top,1.2f);
        }
        hit(foot,hStudio,sMiniKey,c);
        // the light that says which of its four macros the fader has; its name; and the fader
        auto lampR=col.removeFromBottom(24);
        if(!recording&&vis(g,lampR)){
            const float px=lampR.getCentreX(),py=lampR.getCentreY();
            g.setColour(etch);g.fillEllipse(px-6,py-6,12,12);
            const float glow=m.keyGlow(c,gs::now());         // (breathing: a hand has added something to the parameter)
            g.setColour(lit.withAlpha(.3f*glow));g.fillEllipse(px-11,py-11,22,22);
            g.setColour(etch.interpolatedWith(lit,glow));g.fillEllipse(px-5,py-5,10,10);
            // what a tap of the key does, and what holding it does
            static const char* const holds[]={"RISER","IMPACT","TAPE","STUTTER"};
            const bool par=mode==MiniPanel::parameter;
            print(lampR.withRight(px-11),par?"PARAM":"MACRO",13.5f,bone,1);
            print(lampR.withLeft(px+11).withWidth(60),mode==MiniPanel::stack?String(holds[c]):String("DROP"),13.5f,rust.brighter(.12f),-1);
        }
        const bool live=ses.knobLive(c);
        auto name=col.removeFromTop(23);
        if(!recording)gridText(g,name,live?gridName(ses.knobs[(size_t)c].name,name.getWidth(),18,true):String("M ")+String(c+1),18,live?bone:etch);
        col.reduce(6,3);
        if(collect)miniTracks[(size_t)c]=col;
        const float half=std::min(29.f,col.getHeight()*.2f),v=gridMacroValue(c),cy=col.getBottom()-half-(col.getHeight()-2*half)*v;
        if(!recording&&vis(g,col)){g.setColour(slot);g.fillRoundedRectangle(R(col.getCentreX()-6,col.getY(),12,col.getHeight()),6);}
        if(!recording&&vis(g,col))for(int i=0;i<=10;i++)for(int e=-1;e<=1;e+=2){       // the fader's marks
            const float my=col.getBottom()-half-(col.getHeight()-2*half)*i*.1f,in=27,out=i%5?33.f:38.f,mx=col.getCentreX();
            g.setColour(i%5?shade:bone);g.fillRect(R(e<0?mx-out:mx+in,my-1.2f,out-in,2.4f));
        }
        const R grip(col.getCentreX()-22,cy-half,44,half*2);
        if(recording)skin.key(g,grip,bone,Parts::kUp);
        else if(vis(g,grip.expanded(3))){
            if(!printing&&!three){g.setColour(black.withAlpha(.4f));g.fillRoundedRectangle(grip.translated(0,4),4);}
            g.setColour(bone);g.fillRoundedRectangle(grip,4);
            for(float o:{-.72f,-.5f,.5f,.72f}){g.setColour(bone.darker(.3f));g.fillRect(R(grip.getX()+1,cy+half*o-1,42,2));}
            g.setColour(etch);g.fillRect(R(grip.getX(),cy-1.2f,44,2.4f));
        }
        hit(col,hStudio,sMiniFader,c);
    }
    if(collect)for(int c=0;c<4;c++)miniWas[(size_t)c]=miniSays(c);
}
// Everything about a column that its drawing shows, as one number: another, and it is drawn again.
juce::int64 Screen::miniSays(int c) const
{
    const auto& m=*miniPanel;
    juce::int64 h=(m.mode(c)*16+m.param(c))*2+(m.tempoUp()?1:0);
    h=h*64+(juce::int64)juce::roundToInt(hand::turned(m.marked(c,gs::now()))*20)+(m.marked(c,gs::now())<hand::kShownMs?32:0);      // (its tap's light, going)
    h=h*8+m.slot(c)*2+(m.live(c)?1:0);
    h=h*8+(m.muted(c)?1:0)+(m.waits(c)?(gs::now()/90%2?2:4):0);
    h=h*4+(m.keyDown(c)||miniLatch==c?2:0)+(m.holding(c)?1:0);
    h=h*16+juce::roundToInt(m.breath(c,gs::now())*12);
    h=h*16+juce::roundToInt(m.keyGlow(c,gs::now())*12);
    h=h*4+ses.travelOwn(MiniPanel::stackOf(c));
    h=h*1024+juce::roundToInt(m.value(c)*1000);
    return h*1024+juce::roundToInt(gridMacroValue(c)*1000);
}
void Screen::miniTick()
{
    if(!mini::on||miniPanel==nullptr)return;
    if(miniHand!=0&&miniFore&&!juce::Process::isForegroundProcess()){         // (another program came in front with the mouse still down: that press is over, and was none)
        if(miniHand==sMiniKnob)miniPanel->leave(miniCol);else if(miniHand==sMiniKey)miniPanel->letGo();
        miniHand=0;miniStill=false;
    }
    miniPanel->tick(gs::now());
    if(!studioOn()||desk!=dClosed)return;
    bool any=false;
    for(int c=0;c<4;c++)if(miniSays(c)!=miniWas[(size_t)c]){miniWas[(size_t)c]=miniSays(c);any=true;}
    // (the caps and keys are the stage's own shapes: what stands up is written down again with what is printed on it)
    if(any){dirty(miniBox.expanded(4));if(three)triggerAsyncUpdate();}
    for(int sd=0;sd<2;sd++){
        // the bank of a track says which of its cells the encoder has; and a sampler's three are no control of the engine's, whose dials are looked after
        if(const int is=miniChosen(sd);is!=miniChose[(size_t)sd]){miniChose[(size_t)sd]=is;dirty(colRect[(size_t)sd]);if(three)triggerAsyncUpdate();}
        const int l=ses.banks[(size_t)sd].target;
        for(int k=0;k<Session::kHandCfgs&&juce::isPositiveAndBelow(l,kLanes);k++)
            if(const int d=ses.handDest(l,3+k);Session::isHandCfg(d))
                if(const float v=ses.handShown(d);std::abs(v-miniCfgWas[(size_t)sd][(size_t)k])>.002f){
                    miniCfgWas[(size_t)sd][(size_t)k]=v;
                    for(const auto& h:hits)if(h.kind==hHand&&h.a==d)dirty(h.r.expanded(12,6));
                    if(three)triggerAsyncUpdate();
                }
    }
}
// Which cell of the bank on that side its track's encoder has, in PARAMETER (-1: none; the bank is on its steps or its GLIDE is shown
// where that cell is).
int Screen::miniChosen(int sd) const
{
    const int l=ses.banks[(size_t)sd].target,c=mini::columnOf(l);
    if(miniPanel==nullptr||c<0||ses.seqLane(sd)>=0||miniPanel->tempoUp()||miniPanel->mode(c)!=MiniPanel::parameter)return -1;
    return miniPanel->param(c);
}
// A track's sixteen, read as a page is: the eleven its encoder steps through, each with its colour, then LEVEL, one more of its
// instrument's own, and its EQ. What a cell turns is what the encoder turns there (Session::handCell), whatever instrument is in.
void Screen::miniBank(G& g,R body,int sd)
{
    using namespace gs;
    const int l=ses.banks[(size_t)sd].target,chosen=miniChosen(sd);
    const auto c=hue(sd);
    const float cw=body.getWidth()/4,rh=body.getHeight()/4;const int size=rh<110?42:58;
    for(int e=0;e<hand::kCells;e++){
        const R a(body.getX()+cw*(float)(e%4),body.getY()+rh*(float)(e/4),cw,rh);
        const int d=ses.handCell(l,e);
        if(e==0&&gridGlideOn&&gridGlideOn(sd)){
            if(!recording&&vis(g,a)){g.setColour(yellow.withAlpha(.16f));g.fillRoundedRectangle(a.reduced(5,3),8);g.setColour(yellow);g.drawRoundedRectangle(a.reduced(5,3),8,2);}
            gridDial(g,a,cx::kGlide,"GLIDE",yellow,size);
            continue;
        }
        if(e==chosen&&!recording&&vis(g,a)){
            // the one the encoder has: a line round it in its colour, and a corner turned down, which needs no colour to be seen
            const R box=a.reduced(5,2);
            g.setColour(handColour(e).withAlpha(.10f));g.fillRoundedRectangle(box,8);
            g.setColour(handColour(e));g.drawRoundedRectangle(box,8,1.8f);
            juce::Path tip;tip.addTriangle(box.getX()+7,box.getY()+7,box.getX()+19,box.getY()+7,box.getX()+7,box.getY()+19);g.setColour(paper);g.fillPath(tip);
        }
        if(d<0)continue;
        dialMark=e<hand::kParams?handColour(e):dim;
        if(Session::isHandCfg(d)){
            knobCtl=-1;knobLight=c;
            jumboDial(g,a,ses.handShown(d),ses.handCellSays(l,e),c,true);
            hit(a.reduced(3,2),hHand,d,0);
        }else gridDial(g,a,d,ses.handCellSays(l,e),c,size);
        dialMark=Colour();
    }
}
// An encoder and a mouse: a finger can press a knob without turning it, and turn it without pressing. A mouse has to click to
// take hold of it at all, so a click is only that: it never changes the mode, however short, still or long it is. Two clicks,
// both of them still, are the press; and the second held down is the hold.
bool Screen::miniDown(const Hit& h,juce::Point<float> p,int clicks)
{
    if(!mini::on||h.kind!=hStudio||(h.a!=sMiniKnob&&h.a!=sMiniFader&&h.a!=sMiniKey))return false;
    const auto now=gs::now();
    miniTwice=h.a==sMiniKnob&&clicks>1&&clicks%2==0&&miniStill&&miniCol==h.b;
    miniHand=h.a;miniCol=h.b;miniAt=p;miniFore=juce::Process::isForegroundProcess();miniMoved=miniStill=miniTook=false;
    if(h.a==sMiniKnob){
        // (and its lane is the one its side's EN16 and panel have: the column in the hand is the lane being worked on)
        const int l=mini::laneAt(h.b);
        ses.selectTarget(Session::bankOf(l),l);
        if(miniTwice)miniPanel->knob(h.b,true,now,MiniPanel::kTwiceFarMs);
    }
    else if(h.a==sMiniFader)miniStart=gridMacroValue(h.b);
    else if(downShift){
        // SHIFT holds a key down for the mouse, which has one finger: the next key is then pressed with it
        miniHand=0;miniLatch=miniLatch==h.b?-1:h.b;
    }else{
        if(miniPanel->tempoUp()&&h.b<2){miniHand=0;miniPanel->key(0,false,now);miniPanel->key(1,false,now);}
        else if(miniLatch>=0&&miniLatch!=h.b&&miniLatch<2&&h.b<2){
            // (the left two: the tempo is up until either of them is clicked again)
            miniPanel->key(miniLatch,true,now);miniPanel->key(h.b,true,now);miniLatch=-1;miniHand=0;
        }
        else if(miniLatch>=0&&miniLatch!=h.b){miniPanel->key(miniLatch,true,now);miniPanel->key(h.b,true,now);miniPanel->key(miniLatch,false,now);miniLatch=-1;}
        else{miniLatch=-1;miniPanel->key(h.b,true,now);}
    }
    miniTick();
    return true;
}
bool Screen::miniDrag(juce::Point<float> p,bool fine)
{
    if(miniHand==0)return false;
    if(miniHand==sMiniKnob){
        const float dy=miniAt.y-p.y;
        if(!miniMoved&&std::abs(dy)<3)return true;
        if(!miniMoved){
            miniMoved=true;miniAt=p;
            // (the second of two clicks, dragged: pressed and turned, which takes a stack from its journey or lets it go. On
            // anything else it is a turn, and the press is over)
            if(miniTwice&&!(miniTook=miniPanel->pressTurn(miniCol,gs::now())))miniPanel->leave(miniCol);
            miniTick();
            return true;
        }
        const float whole=miniPanel->tempoUp()?320.f:miniPanel->mode(miniCol)==MiniPanel::stack?900.f:300.f;      // (a stack is turned finely, as the deck's are)
        miniPanel->turn(miniCol,dy/(whole*(fine?5.f:1.f)));miniAt=p;
    }else if(miniHand==sMiniFader){
        const float track=std::max(1.f,miniTracks[(size_t)miniCol].getHeight()*.75f);
        miniPanel->fader(miniCol,miniStart+(miniAt.y-p.y)/(track*(fine?5.f:1.f)));
    }
    miniTick();
    return true;
}
bool Screen::miniUp()
{
    if(miniHand==0)return false;
    const auto now=gs::now();
    if(miniHand==sMiniKnob){
        miniStill=!miniMoved;
        if(miniTwice&&(miniStill||miniTook))miniPanel->knob(miniCol,false,now);
    }
    else if(miniHand==sMiniKey)miniPanel->key(miniCol,false,now);
    miniHand=0;
    miniTick();
    return true;
}
// The wheel over an encoder turns it, nothing taken hold of.
bool Screen::miniWheel(juce::Point<float> p,const juce::MouseWheelDetails& w,bool fine)
{
    if(!mini::on||miniPanel==nullptr||mouseIsDown||ses.printing())return false;
    const auto* h=hitAt(p);
    if(h==nullptr||h->kind!=hStudio||h->a!=sMiniKnob)return false;
    const float d=(w.deltaY!=0?w.deltaY:w.deltaX)*(w.isReversed?-1.f:1.f);      // (fingers up is up, whichever way the Mac scrolls)
    if(d!=0){miniPanel->turn(h->b,d*(miniPanel->mode(h->b)==MiniPanel::stack?.15f:.3f)/(fine?5.f:1.f));miniTick();}
    return true;
}
void Screen::miniMake()
{
    if(!mini::on)return;
    miniPanel=std::make_unique<MiniPanel>(ses);
    miniPanel->onRun=[this]{act(aRun);};
    miniPanel->onSay=[this](const String& s){gridNotice(s);};
    miniPanel->onNextModule=[this]{
        const int n=(int)ses.modules.size(),at=ses.moduleIndex();
        for(int i=1;i<n;i++)if(ses.moduleLoad((at+i)%n)){gridNotice(ses.moduleName());repaint();return;}
        gridNotice("ONLY ONE MODULE");
    };
}

// (--minipose, for a picture: every mode at once, faders up, a key held)
void Screen::testMiniPose()
{
    if(miniPanel==nullptr)return;
    auto& m=*miniPanel;
    auto press=[&](int c){m.knob(c,true,1);m.knob(c,false,2);};
    m.turn(0,.55f);
    press(1);m.turn(1,-.1f);
    press(2);press(2);for(int i=0;i<4;i++){m.key(2,true,10*i+1);m.key(2,false,10*i+2);}m.turn(2,.3f);
    press(3);press(3);
    m.fader(0,.7f);m.fader(1,.35f);m.key(1,true,5);m.key(1,false,6);m.key(1,true,7);m.key(1,false,8);m.fader(3,.5f);
}
// (a picture of a macro's target with a shape: a plain fixture, the same as authoring/examples/groove-to-room.json)
void Screen::testShape()
{
    selKnob=0;auto& kn=ses.knobs[0];kn.name="GROOVE TO ROOM";kn.cfg.clear();const int l=mini::laneAt(0);
    const auto shape=[](const char* points){MacroShape s;MacroShape::read(juce::JSON::parse(String("{\"curve\":\"points\",\"points\":")+points+"}"),s);return s;};
    kn.links={{cx::lane(l,cx::kDry),-1.f,shape("[[0,0],[0.25,0.05],[0.5,0.25],[0.75,0.65],[1,1]]")},{cx::lane(l,cx::kSendB),1.f,shape("[[0,0],[0.25,0.35],[0.5,0.7],[0.75,0.95],[1,1]]")},{cx::lane(l,kSoundKnobs+2),-.3f}};
    ses.userSet(cx::lane(l,cx::kDry),1);ses.userSet(cx::lane(l,cx::kSendB),0);ses.turnSnapKnob(0,.6f);gridOpen(dRack);selKnob=0;shapeAction(0,2);shapePoint=2;
}
// The box played with a mouse, through the same places and events as on the stage (--minicheck, after MiniCheck.cpp's own).
int Screen::miniScreenCheck()
{
    using namespace gs;
    int bad=0;
    auto check=[&](bool ok,const char* what){std::printf("  %s  %s\n",ok?"ok  ":"FAIL",what);if(!ok)++bad;};
    auto draw=[&]{createComponentSnapshot(getLocalBounds(),false,.25f);};
    auto find=[&](int kind,int a,int b){for(const auto& h:hits)if(h.kind==kind&&h.a==a&&h.b==b)return toCase(h.r);return R();};
    auto ev=[&](juce::Point<float> at,juce::Point<float> from,bool moved,bool shift,int clicks=1){
        const auto t=juce::Time::getCurrentTime();
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),at,shift?juce::ModifierKeys(juce::ModifierKeys::shiftModifier):juce::ModifierKeys(),0.f,0.f,0.f,0.f,0.f,this,this,t,from,t,clicks,moved);
    };
    auto press=[&](int a,int c,float dy=0,bool shift=false,int clicks=1){
        const auto r=find(hStudio,a,c);
        if(r.isEmpty()){check(false,"a place to press is missing");return;}
        const auto p=r.getCentre(),q=p.translated(0,-dy);
        mouseDown(ev(p,p,false,shift,clicks));
        if(dy!=0){mouseDrag(ev(p.translated(0,-dy*.1f),p,true,shift));mouseDrag(ev(q,p,true,shift));}
        mouseUp(ev(q,p,dy!=0,shift,clicks));draw();
    };
    auto twice=[&](int c){press(sMiniKnob,c);press(sMiniKnob,c,0,false,2);};
    setStudio(true,"perform");ses.userSet(cx::kGlide,0);draw();
    check(miniBox.getX()>colRect[0].getRight()&&miniBox.getRight()<colRect[1].getX()&&miniBox.getY()==colRect[0].getY()&&miniBox.getHeight()==colRect[0].getHeight(),"The box stands between the two EN16s, in the PBF4's place");
    bool apart=true;int there=0;
    for(const auto& h:hits)if(h.kind==hStudio&&(h.a==sMiniKnob||h.a==sMiniFader||h.a==sMiniKey)){++there;for(const auto& o:hits)if(&o!=&h)apart=apart&&!o.r.intersects(h.r);}
    check(there==12&&apart,"Four encoders, four faders and four keys, none under another thing's place");
    bool only=true;int mixers=0;
    for(const auto& h:hits)mixers+=h.kind==hMixSel||h.kind==hMixFader?1:0;
    check(mixers==0,"The mixers' three places are covers, with nothing to press");
    check(!find(hKnob,cx::lane(ses.banks[0].target,cx::kSendA),0).isEmpty()&&!find(hKnob,cx::lane(ses.banks[1].target,cx::kSendA),0).isEmpty()&&!find(hAct,aNotes,0).isEmpty(),"SEND A and NOTES, which those places had, are elsewhere");
    for(int sd=0;sd<2;sd++)for(int i=0;i<8;i++){stepBank(sd,1);only=only&&!mini::hides(ses.banks[(size_t)sd].target);}
    draw();
    check(only,"Stepping a bank's lane never lands on one it does not have");
    check(find(hStudio,sArrange,0).isEmpty()&&find(hStudio,sRhEdit,ses.banks[0].target).isEmpty(),"No arrangement and no Rabbit Hole");
    {
        // the TRAVEL page, pressed key by key
        const int k=Session::kMacroKnobs+1;
        press(sModules,0);selKnob=k;rackTab=3;hits.clear();draw();
        const auto& kn=ses.knobs[(size_t)k];const auto& t=kn.travel;
        check(!t.set&&!find(hStudio,sTravel,0).isEmpty(),"A stack has a TRAVEL page, and starts with none");
        press(sTravel,11);press(sTravel,21);press(sTravel,32);press(sTravel,103);press(sTravel,102);press(sTravel,200);press(sTravel,301);press(sTravel,106);
        check(t.set&&t.on&&t.mode==Travel::pendulum&&t.curve==Travel::smooth&&t.hand==Travel::back&&t.length==132&&t.from==0&&std::abs(t.to-1.0/kn.snaps.size())<1e-9&&t.backOver==9,"Its way, curve, hand, places and lengths are set by its keys");
        press(sTravel,110);check(!t.bars&&t.length>1,"Its length is bars or time");
        for(int i=0;i<20;i++)press(sTravel,103);check(t.length==Travel::kMostSeconds,"Eight hours is the most");
        press(sTravel,110);for(int i=0;i<20;i++)press(sTravel,103);check(t.length==Travel::kMostBars,"And 16384 bars");
        for(int i=0;i<24;i++)press(sTravel,100);check(t.length==Travel::kLeastBars,"And a quarter of a bar the least");
        press(sTravel,120);press(sTravel,131);press(sTravel,141);
        check(kn.between==1&&kn.reach==(MacroKnob::rAll&~(unsigned)MacroKnob::rFilter)&&ses.stacksTogether,"Gates, what it reaches and the stacks together");
        press(sTravel,140);press(sTravel,120);press(sTravel,131);
        press(sTravel,0);check(ses.travels(k),"START sets it off");press(sTravel,0);check(!ses.travels(k),"And STOP stops it");
        press(sTravel,3);check(!t.set&&kn.between==0&&kn.reach==MacroKnob::rAll&&!ses.stacksTogether,"NO TRAVEL takes it away");
        rackTab=0;press(sModules,0);
    }
    {
        // a macro's target, its SHAPE opened: every key, number and handle pressed or dragged with the mouse
        auto at=[&](R r,float dx=0,float dy=0){if(r.isEmpty()){check(false,"a place on the SHAPE page is missing");return;}const auto p=r.getCentre(),q=p.translated(dx,-dy);mouseDown(ev(p,p,false,false));if(dx!=0||dy!=0){mouseDrag(ev(p.translated(dx*.1f,-dy*.1f),p,true,false));mouseDrag(ev(q,p,true,false));}mouseUp(ev(q,p,dx!=0||dy!=0,false));draw();};
        const auto was=ses.knobs[0];const float f=eng.target(cx::kSnap);const int l=mini::laneAt(0),cut=cx::lane(l,kSoundKnobs+2),dry=cx::lane(l,cx::kDry);const float c0=eng.target(cut);
        auto& kn=ses.knobs[0];kn.cfg.clear();kn.depth=1;kn.links={{cut,.4f},{dry,-.5f}};ses.userSet(cut,.5f);ses.turnSnapKnob(0,.5f);
        press(sModules,0);selKnob=0;rackTab=0;hits.clear();draw();
        at(find(hTieEd,0,2));check(rackTab==4&&!find(hTieEd,0,5).isEmpty()&&!find(hTieEd,1,6).isEmpty(),"SHAPE opens a target's: its numbers and its two handles");
        at(find(hTieEd,0,5),0,60);const float in0=kn.links[0].shape.in0;at(find(hTieEd,2,5),0,-30);const float from=kn.links[0].shape.from;at(find(hTieEd,3,5),0,30);
        check(in0>.05f&&in0<.4f&&from<-.05f&&kn.links[0].amount>.45f&&std::abs(eng.target(cut)-juce::jlimit(0.f,1.f,.5f+kn.links[0].shape.push(kn.links[0].amount,.5f)))<1e-4f,"Its numbers are dragged, and the sound is there with them");
        at(find(hTieEd,MacroShape::smooth,4));const bool smooth=kn.links[0].shape.curve==MacroShape::smooth;at(find(hTieEd,1,6),-20,-10);const auto handle=kn.links[0].shape.in1;
        at(find(hTieEd,MacroShape::points,4));const auto five=kn.links[0].shape;at(find(hTieEd,2,6),12,14);const auto moved=kn.links[0].shape;
        check(smooth&&handle<1.f&&five.count==5&&moved.count==5&&moved.px[2]>five.px[2]&&moved.py[2]>five.py[2]&&moved.px[1]==five.px[1],"The way between, an end's handle and a point's are where the mouse put them");
        const auto g=toCase(shapeGraph);at(R(g.getX()+g.getWidth()*.70f,g.getY()+4,2,2));const int six=kn.links[0].shape.count;at(find(hTieEd,5,8));if(six!=6)std::printf("    (%d points; graph %s)\n",six,g.toString().toRawUTF8());check(six==6&&kn.links[0].shape.count==5,"A press on the picture puts a point there; TAKE POINT OUT takes it away");
        at(find(hTieEd,3,8));const bool back6=kn.links[0].shape.count==6;at(find(hTieEd,3,8));at(find(hTieEd,3,8));const bool back5=kn.links[0].shape==five;at(find(hTieEd,4,8));check(back6&&back5&&kn.links[0].shape==moved,"UNDO goes back a step at a time, a drag being one, and REDO forward");
        at(find(hTieEd,1,8));at(find(hTieEd,0,3));at(find(hTieEd,1,2));at(find(hTieEd,2,8));check(kn.links[1].shape==moved&&kn.links[1].amount==kn.links[0].amount,"COPY, and PASTE on another target");
        at(find(hTieEd,0,8));check(kn.links[1].shape.plain()&&!kn.links[0].shape.plain(),"RESET makes that one a plain line again, and no other");
        at(find(hTieEd,0,3));check(rackTab==0&&!find(hTieEd,0,0).isEmpty(),"BACK is the list of targets, with the quick amounts");
        press(sModules,0);kn=was;ses.turnSnapKnob(0,f);ses.userSet(dry,1);ses.userSet(cut,c0);ses.turnSnapKnob(0,f);draw();
        check(!find(hKnob,cx::lane(ses.banks[0].target,cx::kDry),0).isEmpty(),"DRY is beside the send on the main page");
    }
    const float f0=eng.target(cx::kSnap+1);
    press(sMiniFader,1,40);
    check(eng.target(cx::kSnap+1)>f0+.1f,"A fader dragged up turns its macro up");
    const float s0=eng.target(cx::kSnap+MiniPanel::stackOf(0));
    press(sMiniKnob,0,60);
    check(eng.target(cx::kSnap+MiniPanel::stackOf(0))>s0+.02f&&miniPanel->mode(0)==MiniPanel::stack,"An encoder dragged turns its stack, and is not pressed");
    press(sMiniKnob,1);
    check(ses.banks[0].target==mini::laneAt(1)&&miniPanel->mode(1)==MiniPanel::stack,"The encoder in the hand brings its lane to its side, and a click alone is not a press");
    {
        // the second of two clicks, dragged: a stack is taken from its journey, and given back
        const int k=MiniPanel::stackOf(0);Travel t;t.set=true;t.to=1;t.length=600;t.bars=false;t.backOver=20;
        ses.travelSet(k,t);ses.travelStart(k);const double at0=ses.stackAt(k);
        press(sMiniKnob,0);press(sMiniKnob,0,60,false,2);
        check(ses.travelOwn(k)==TravelRun::manual&&ses.stackAt(k)==at0&&miniPanel->mode(0)==MiniPanel::stack,"Two clicks, the second dragged: its stack is taken from its journey, and nothing moves");
        check(miniPanel->travelWord(0)=="MANUAL"&&miniPanel->breath(0,gs::now()+1000)==1.f,"And the app says so");
        press(sMiniKnob,0,40);const double at1=ses.stackAt(k);
        check(at1>at0+.01&&ses.travelOwn(k)==TravelRun::manual,"Then a drag turns it freely");
        press(sMiniKnob,0);press(sMiniKnob,0,-60,false,2);
        check(ses.travelOwn(k)==TravelRun::returning&&ses.stackAt(k)==at1&&miniPanel->mode(0)==MiniPanel::stack,"And the same again gives it back, from where it is");
        press(sModules,0);selKnob=k;rackTab=3;hits.clear();draw();
        check(travelSays().startsWith("RETURNING"),"The TRAVEL page says it is returning");
        press(sTravel,151);check(ses.knobs[(size_t)k].travel.fromHere&&find(hStudio,sTravel,105).isEmpty(),"GOES ON FROM HERE is chosen there, and has no length to return over");
        press(sTravel,150);check(!ses.knobs[(size_t)k].travel.fromHere&&!find(hStudio,sTravel,105).isEmpty(),"REJOINS ITS TIME has one, whatever the hand does");
        press(sTravel,3);rackTab=0;press(sModules,0);
    }
    {
        // both banks, every instrument: the sixteen where a page is read, each turning what the encoder turns there and nothing else
        bool order=true,turns=true,lit=true,far=true,home=true;
        auto cell=[&](int d)->const Hit*{for(const auto& h:hits)if(h.a==d&&(h.kind==hKnob||h.kind==hHand)&&(colRect[0].contains(h.r.getCentre())||colRect[1].contains(h.r.getCentre())))return &h;return nullptr;};
        for(int c=0;c<4;c++){
            const int l=mini::laneAt(c),sd=Session::bankOf(l);const float was=[&]{for(auto& q:eng.setupParams({0,l,0}))if(q.id=="model")return q.value;return 0.f;}();
            ses.selectTarget(sd,l);
            for(int m=0;m<3;m++){
                ses.setupByHand({0,l,0},"model",(float)m*.5f);draw();
                for(int i=0;i<4&&miniPanel->mode(c)!=MiniPanel::parameter;i++){miniPanel->knob(c,true,1000);miniPanel->knob(c,false,1040);}
                for(int e=0;e<hand::kCells;e++){
                    const int d=ses.handCell(l,e);const auto* h=cell(d);if(h==nullptr){order=false;continue;}
                    const auto at=h->r.getCentre();const auto& bank=colRect[(size_t)sd];const auto body=bank.reduced(7,6).withTrimmedTop(44);
                    order=order&&bank.contains(at)&&(int)((at.x-body.getX())/(body.getWidth()/4))==e%4&&(int)((at.y-body.getY())/(body.getHeight()/4))==e/4;
                    if(e<hand::kParams){
                        for(int i=0;i<12&&miniPanel->param(c)!=e;i++){miniPanel->key(c,true,2000);miniPanel->key(c,false,2040);}
                        const float v=ses.handAt(d);miniTick();lit=lit&&miniPanel->control(c)==d&&miniChosen(sd)==e&&miniChosen(1-sd)<0&&ses.handAt(d)==v;
                        // (with something added by the encoder: put to a place on the bank, it is at that place)
                        miniPanel->turn(c,v>.5f?-.1f:.1f);
                    }
                    std::vector<float> all;for(int k=0;k<4;k++)for(int j=0;j<hand::kCells;j++)all.push_back(ses.handAt(ses.handCell(mini::laneAt(k),j)));
                    const float v0=ses.handAt(d),dy=v0>.5f?-32.f:32.f;const auto p=toCase(h->r).getCentre();
                    mouseDown(ev(p,p,false,false));mouseDrag(ev(p.translated(0,-dy),p,true,false));mouseUp(ev(p.translated(0,-dy),p,true,false));
                    const float went=ses.handAt(d)-v0;int others=0;size_t n=0;for(int k=0;k<4;k++)for(int j=0;j<hand::kCells;j++,n++)if(ses.handCell(mini::laneAt(k),j)!=d&&std::abs(all[n]-ses.handAt(ses.handCell(mini::laneAt(k),j)))>1e-5f)++others;
                    turns=turns&&std::abs(went)>.05f&&(went>0)==(dy>0)&&others==0&&ses.handTrim(d)==0.0;
                    if(e==3||e==9){mouseDoubleClick(ev(p,p,false,false,2));home=home&&std::abs(ses.handAt(d)-ses.handHome(d))<1e-5f;}
                    draw();
                }
                // its steps, and back; and what its bank has no room for is in its editor
                ses.seqSet(sd,true);draw();lit=lit&&miniChosen(sd)<0;ses.seqSet(sd,false);draw();lit=lit&&miniChosen(sd)>=0;
            }
            ses.setupByHand({0,l,0},"model",was);
            for(int i=0;i<4&&miniPanel->mode(c)!=MiniPanel::stack;i++){miniPanel->knob(c,true,3000);miniPanel->knob(c,false,3040);}
            miniTick();lit=lit&&miniChosen(sd)<0;
        }
        for(int m=0;m<3;m++){
            const int l=mini::laneAt(2);ses.selectTarget(1,l);ses.setupByHand({0,l,0},"model",(float)m*.5f);gridAction(sExpand,1);std::array<bool,kSoundKnobs> seenIt{};
            for(int v=0;v<Engine::SetupPage::kPages;v++){cfgView=v;cfgStale=true;draw();draw();for(int k=0;k<kSoundKnobs;k++)for(const auto& h:hits)if(h.kind==hKnob&&h.a==cx::lane(l,k))seenIt[(size_t)k]=true;}
            for(int k=0;k<kSoundKnobs;k++)if(!seenIt[(size_t)k]){far=false;std::printf("    (%s is nowhere to be turned)\n",eng.control(cx::lane(l,k)).label.toRawUTF8());}
            gridAction(sHome,0);ses.setupByHand({0,l,0},"model",.5f);draw();
        }
        check(order,"Both banks have the eleven where a page is read, then LEVEL, the instrument's own and the EQ, for every instrument on every track");
        check(turns&&home,"Each turns what the encoder turns there and nothing else, is at the place it was put to with whatever was added in it, and goes home");
        check(lit,"The cell the encoder is on is the one marked, on its own track's bank only; not on its steps, nor in another mode; and marking it moves nothing");
        check(far,"What a bank has no room for is in the track's editor, every one of every instrument's own");
    }
    twice(0);
    check(miniPanel->mode(0)==MiniPanel::level,"Two clicks press it");
    {
        const auto p=find(hStudio,sMiniKnob,0).getCentre();const int gone=MiniPanel::muteOf(0);
        press(sMiniKnob,0);
        mouseDown(ev(p,p,false,false,2));miniPanel->tick(gs::now()+5000);mouseUp(ev(p,p,false,false,2));draw();
        check(miniPanel->mode(0)==MiniPanel::level&&miniPanel->muted(0),"The second of two clicks held mutes the lane, and its mode stays");
        press(sMiniKnob,0);press(sMiniKnob,0,10);
        check(eng.target(gone)>.5f,"Taken hold of and turned, a muted lane stays muted");
        twice(0);
        check(eng.target(gone)<.5f&&miniPanel->mode(0)==MiniPanel::level,"Two clicks bring it back, in the mode it was in");
    }
    press(sMiniKnob,0);
    {
        // taken hold of, held a good while, and then turned; and let go again without a turn
        const auto p=find(hStudio,sMiniKnob,0).getCentre();
        mouseDown(ev(p,p,false,false));miniPanel->tick(gs::now()+5000);mouseUp(ev(p,p,false,false));draw();
        check(miniPanel->mode(0)==MiniPanel::level,"Taken hold of again, for however long, it stays in its mode");
        press(sMiniKnob,0,5);press(sMiniKnob,0,0,false,2);
        check(miniPanel->mode(0)==MiniPanel::level,"A small turn and a quick second click are not two clicks");
        press(sMiniKnob,0);press(sMiniKnob,0,30,false,2);
        check(miniPanel->mode(0)==MiniPanel::level,"Nor is a second click that turns it");
        const float w0=eng.mixFader(mini::laneAt(0));
        juce::MouseWheelDetails w;w.deltaX=0;w.deltaY=-.2f;w.isReversed=false;w.isSmooth=true;w.isInertial=false;
        mouseWheelMove(ev(p,p,false,false),w);draw();
        check(eng.mixFader(mini::laneAt(0))<w0-.02f&&miniPanel->mode(0)==MiniPanel::level,"The wheel turns the encoder it is over");
    }
    const float l0=eng.mixFader(mini::laneAt(0));
    press(sMiniKnob,0,-40);
    check(eng.mixFader(mini::laneAt(0))<l0-.02f,"And then moves the lane's level");
    press(sMiniKey,3);
    check(miniPanel->slot(3)==1,"A key clicked brings up the next macro");
    const bool ran=eng.isRunning();
    press(sMiniKey,0,0,true);press(sMiniKey,3);
    check(eng.isRunning()!=ran&&miniPanel->slot(3)==1,"SHIFT holds one outer key for the other: it runs or stops");
    // with a lane's panel open the deck is narrower, and the box with it
    gridAction(sExpand,0);draw();
    int still=0;bool in=true;
    for(const auto& h:hits)if(h.kind==hStudio&&(h.a==sMiniKnob||h.a==sMiniFader||h.a==sMiniKey)){++still;in=in&&miniBox.contains(h.r)&&h.r.getWidth()>40&&h.r.getHeight()>40;}
    check(still==12&&in,"With a lane's panel open it is all still there, and still big enough for a hand");
    gridAction(sHome,0);draw();
    // the pages a module is made on
    for(int page:{(int)sModules,(int)sLibrary}){press(page,0);only=only&&desk!=dClosed;for(const auto& h:hits)only=only&&!(h.kind==hStudio&&h.a==sChipKey&&mini::hides(h.b));press(page,0);}
    check(only&&desk==dClosed,"MODULES and LIBRARY open and shut, with keys for the four lanes only");
    std::printf(bad==0?"MINI-J ON THE SCREEN: ALL CHECKS PASSED\n":"MINI-J ON THE SCREEN: %d CHECK(S) FAILED\n",bad);
    return bad;
}
