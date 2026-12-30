// Grid R3. These editors share the live session, gestures and renderer with the deck.
float Screen::gridMixValue(int f) const
{
    return f==Engine::kMixFaders?eng.outputMaster():eng.mixFader(f);
}
float Screen::gridMacroValue(int k) const
{
    return ses.knobLive(k)?eng.target(cx::kSnap+k):0.f;
}
static juce::Rectangle<float> gridFaderDamage(juce::Rectangle<float> track,float was,float now)
{
    const auto span=track.getHeight()-28.f;
    const float a=track.getBottom()-14-span*std::max(was,now);
    const float b=track.getBottom()-14-span*std::min(was,now);
    // Include the bevel and its shadow at both endpoints, plus the trace in between.
    return {track.getCentreX()-36,a-25,72,b-a+50};
}
void Screen::gridFaderChange(R track,float was,float now)
{
    if(!track.isEmpty() && was!=now)dirty(gridFaderDamage(track,was,now));
}
void Screen::gridWatchFaders()
{
    if(studioOn())shapeWatch();
    if(!studioOn()||desk!=dClosed||hits.empty())return;
    for(int i=0;i<=Engine::kMixFaders;i++){
        auto& prev=gridMixWas[(size_t)i];auto next=gridMixValue(i);
        if(next==prev)continue;
        if(i<kLanes||i==Engine::kMixFaders)gridFaderChange(gridTracks[(size_t)i],prev,next);
        if(i>=kLanes)for(const auto& h:hits)if(h.kind==hMixFader && h.b==1 && h.a==i)dirty(h.r);
        if(ses.banks[1].target==kLanes && studioMode==sDesign && ses.banks[1].inspect.kind==Engine::kMixPage)
            {cfgStale=stash.stale=true;dirty(studioSidebar[1]);}
        prev=next;
    }
    for(int k=0;k<4;k++){
        auto& prev=gridMacroWas[(size_t)k];const auto next=gridMacroValue(k);
        gridFaderChange(gridMacros[(size_t)k],prev,next);prev=next;
    }
}
void Screen::gridOpen(Desk next)
{
    endEdit(true);
    if(desk==dSpace && next!=dSpace)eng.watchPockets(false);
    const bool wasPage=desk==dBrowser||desk==dRack||desk==dSong,toPage=next==dBrowser||next==dRack||next==dSong;
    if(wasPage && ses.cueing()!=0 && next!=desk)ses.cue(0);
    desk=dClosed;searchFocus=false;savedPick=-1;deskPage=0;savedPage=0;rackOffset=0;orgPage=0;
    // (R8) a page closed leaves the deck as it is played: the top bar's three modes are their pages and nothing else
    if(!toPage && (studioMode==sModules||studioMode==sArrange||studioMode==sLibrary))studioMode=sPerform;
    if(toPage && !ses.findSnap(grChip) && !ses.library.empty())grChip=ses.library.back().id;
    if(next==dBrowser){
        if(studioMode!=sLibrary)gridChoose(sLibrary);
    }
    if(next==dSong){
        if(studioMode!=sArrange)gridChoose(sArrange);
        ses.arrsReady();savedPage=std::max(0,ses.arrsIndex())/savedRows;
        selPart=juce::jlimit(-1,(int)ses.arrangement.size()-1,selPart);
        if(selPart<0&&!ses.arrangement.empty())selPart=0;
        deskPage=arrPageOf(std::max(0,selPart));
    }
    if(next==dRack){
        if(studioMode!=sModules)gridChoose(sModules);
        ses.modulesReady();savedPage=std::max(0,ses.moduleIndex())/savedRows;
        if(!Session::isStack(selKnob)&&!Session::isMacro(selKnob))selKnob=Session::kMacroKnobs;
        rackTab=0;
    }
    if(next==dSpace){eng.watchPockets(true);pkSig.fill(0);}
    if(next!=dBrowser && next!=dClosed)afterAdd=dClosed;
    desk=next;hits.clear();kbStale=true;cfgStale=stash.stale=true;moveAsk=true;
    repaint();
}
bool Screen::gridQueryKey(const juce::KeyPress& k)
{
    if(k==juce::KeyPress::escapeKey||k==juce::KeyPress::returnKey)searchFocus=false;
    else if(k.getKeyCode()==juce::KeyPress::backspaceKey)query=query.dropLastCharacters(1);
    else if(k.getModifiers().isCommandDown()||k.getModifiers().isCtrlDown()){
        if(k.getKeyCode()=='V')query+=juce::SystemClipboard::getTextFromClipboard().trim().substring(0,48);
        else if(k.getKeyCode()=='A')query.clear();
        else return false;
    }else if(k.getTextCharacter()>=32 && k.getTextCharacter()!=127)query+=String::charToString(k.getTextCharacter());
    else return false;
    query=query.substring(0,48);orgPage=0;hits.clear();repaint();return true;
}
void Screen::gridDesk(G& g)
{
    using namespace gs;
    R area(16,90,2184,1200);if(off(g,area))return;
    // (R8) MODULES, ARRANGE and LIBRARY are pages of the instrument: the top bar's keys open and close them, and they have
    // the whole of the deck's place (GridPages.inc)
    if(desk==dBrowser){gridBrowser(g,area);return;}
    if(desk==dRack){gridRack(g,area);return;}
    if(desk==dSong){gridSong(g,area);return;}
    auto top=area.removeFromTop(72);area.removeFromTop(12);gridPad(g,top,gs::base);top.reduce(12,11);
    gridKey(g,top.removeFromLeft(144),"<   BACK",sDone,0,true,ice);top.removeFromLeft(24);
    gridText(g,top.removeFromLeft(298),desk==dSpace?"PKTS":"TOOLS",32,paper,-1);
    if(desk==dSpace)gridText(g,top,"28 BANDS   /   11 LANES   +   DUB   +   SPACE",20,dim,1);
    else gridText(g,top,"JUMBO-J    /    GRID R8",20,dim,1);
    if(off(g,area))return;
    if(desk==dSpace)gridPockets(g,area);
    else gridTools(g,area);
}
void Screen::gridPager(G& g,R r,int& offset,int n,int per,int list)
{
    using namespace gs;
    const int last=std::max(0,(n-1)/per);
    offset=juce::jlimit(0,last,offset);
    gridKey(g,r.removeFromLeft(70),"<",sDrawerPage,2*list,false,offset>0?paper:dim);
    gridKey(g,r.removeFromRight(70),">",sDrawerPage,2*list+1,false,offset<last?paper:dim);
    gridText(g,r,two(offset+1)+"   /   "+two(last+1),20,dim);
}
void Screen::gridKeysLine(G& g,R r,juce::uint32 mask,int kind,int index)
{
    using namespace gs;
    int n=kind==sStackKey?16:15;
    float w=r.getWidth()/n;
    for(int i=0;i<n;i++){
        int bit=scopePartAt(i);
        if(mini::hides(bit))continue;
        auto cell=r.removeFromLeft(w).reduced(2,1);
        auto c=i<6?fire:i<11?ice:i==14?green:yellow;
        if(kind==hArrKey)gridKey(g,cell,scopePartName(bit),index,bit,(mask>>bit)&1,c,hArrKey);
        else gridKey(g,cell,scopePartName(bit),kind,index*16+bit,(mask>>bit)&1,c);
    }
}
void Screen::gridPattern(G& g,R r,const Snapshot& sn,juce::uint32 mask,bool labelled)
{
    using namespace gs;
    if(!vis(g,r)||recording)return;
    gridPad(g,r,black);r.reduce(9,9);
    const auto row=r.getHeight()/(mini::on?mini::kLanesUp:kLanes);
    for(int i=0;i<kLanes;i++){
        const int lane=Session::surfaceOrder()[(size_t)i];
        if(mini::hides(lane))continue;
        const auto& pat=sn.patterns[(size_t)lane];
        R q=r.removeFromTop(row);
        auto c=(mask&(1u<<lane))?hue(i<6?0:1):gs::line;
        if(labelled)gridText(g,q.removeFromLeft(142),gs::title(lane),17,c,-1);
        int n=juce::jlimit(1,kMaxSteps,pat.length);
        // Fold longer patterns into columns, keeping the strongest velocity in each.
        int bins=std::min(labelled?64:32,n);
        float w=q.getWidth()/bins;
        for(int j=0;j<bins;j++){
            float level=0;
            for(int k=j*n/bins;k<(j+1)*n/bins;k++){
                const auto& st=pat.steps[(size_t)k];
                if(st.on)level=std::max(level,st.vel);
            }
            g.setColour(level>0?c.withAlpha(.22f+.78f*juce::jlimit(0.f,1.f,level)):gs::mid.withAlpha(j%4==0?.9f:.44f));
            g.fillRect(q.removeFromLeft(w).reduced(std::min(1.f,w*.2f),labelled?4.f:1.f));
        }
    }
}
void Screen::gridPockets(G& g,R r)
{
    using namespace gs;
    auto head=r.removeFromTop(142);
    if(!off(g,head)){
        gridPad(g,head,gs::base);head.reduce(16,9);
        for(int i=0;i<kPkGlobals;i++)gridDial(g,head.removeFromLeft(146),cx::kPkG+i,eng.control(cx::kPkG+i).label,ice,53);
        head.removeFromLeft(35);
        auto keys=head.removeFromLeft(180);
        gridKey(g,keys.removeFromTop(62).reduced(3,4),"AUTO",aPkAuto,0,false,yellow,hAct);
        gridKey(g,keys.reduced(3,4),"RESET",aPkReset,0,false,dim,hAct);
        head.removeFromLeft(35);
        gridText(g,head.removeFromTop(62),pkNote.isEmpty()?String("HOME   /   WIDTH     +     HOLD   /   YIELD"):pkNote,25,yellow,-1);
        gridText(g,head.removeFromTop(47),"DRAG THE YELLOW CURVE TO PLACE A LANE    /    RED SHOWS HOW MUCH IT GIVES WAY",20,paper,-1);
    }
    const float labelWidth=264,ctrlWidth=468,mw=r.getWidth()-labelWidth-ctrlWidth-20;
    auto scale=r.removeFromTop(36);scale.removeFromLeft(labelWidth+10);
    static const char* const hz[]={"31","63","125","250","500","1K","2K","4K","8K","16K"};
    for(int i=0;i<10;i++){
        const auto whereHz=scale.getX()+3.f+(i*3+.5f)*(mw-6)/Pockets::kBands;
        gridText(g,R(whereHz-27,scale.getY(),54,36),hz[i],17,dim);
    }
    auto h=r.getHeight()/(Pockets::kParts-(mini::on?kLanes-mini::kLanesUp:0));
    for(int i=0;i<Pockets::kParts;i++){
        if(i<kLanes&&mini::hides(Session::surfaceOrder()[(size_t)i]))continue;
        auto q=r.removeFromTop(h).reduced(0,2);if(off(g,q))continue;
        int lane=i<kLanes?Session::surfaceOrder()[(size_t)i]:i;
        auto c=i<6?fire:i<kLanes?ice:yellow;
        gridPad(g,q,gs::base);q.reduce(10,3);
        auto tag=q.removeFromLeft(labelWidth);
        const int mute=lane<kLanes?cx::lane(lane,cx::kMute):cx::kRetMS+(lane-kLanes)*2;
        for(int k=1;k>=0;k--){
            auto keyArea=tag.removeFromRight(51).reduced(3,9);
            gridKey(g,keyArea,k?"S":"M",mute+k,0,eng.shown(mute+k)>.5f,k?green:red,hToggle);
            if(seen(g,keyArea))lastShown[(size_t)(mute+k)]=eng.shown(mute+k);
        }
        gridText(g,tag,i<kLanes?gs::title(lane):i==kLanes?"DUB":"SPACE",21,c,-1);
        auto map=q.removeFromLeft(mw).reduced(0,2);
        drawPocketMap(g,lane,map);
        if(lane<kLanes){
            hit(map,hPocket,lane,0);float w=q.getWidth()/kPkLane;
            for(int k=0;k<kPkLane;k++){
                int ctl=cx::pk(lane,k);auto a=q.removeFromLeft(w).reduced(5,1);
                gridText(g,a.withHeight(24),gridName(eng.control(ctl).label,a.getWidth(),16,true),16,dim);
                gridText(g,a.withTrimmedTop(21),eng.valueText(ctl),21,k<2?yellow:paper);
                g.setColour(k<2?yellow:c);g.fillRect(a.withTop(a.getBottom()-3).withWidth(a.getWidth()*eng.shown(ctl)));
                hit(a,hKnob,ctl,0);if(seen(g,a))lastShown[(size_t)ctl]=shownOf(ctl);
            }
        }else gridText(g,q,"RETURN    /    YIELDS TO LANES",18,dim);
    }
}
void Screen::gridTools(G& g,R r)
{
    using namespace gs;
    auto left=r.removeFromLeft(728);r.removeFromLeft(12);
    auto live=r.removeFromLeft(728);r.removeFromLeft(12);
    auto section=[&](R area,String heading,Colour c){
        gridPad(g,area,gs::base);area.reduce(22,18);
        gridText(g,area.removeFromTop(60),heading,29,c,-1);
        area.removeFromTop(14);return area;
    };
    auto item=[&](R& area,String name,String value){
        auto q=area.removeFromTop(58);
        gridText(g,q.removeFromLeft(202),name,18,dim,-1);gridText(g,q,value,22,paper,1);
    };
    auto device=section(left.removeFromTop(484),"01    /    AUDIO  +  GRID",ice);
    item(device,"AUDIO",eng.deviceName().isEmpty()?"NO DEVICE":eng.deviceName());
    item(device,"RATE",eng.reportedRate()>0?String((int)eng.reportedRate())+" Hz":"-");
    item(device,"MIX","GLIDE    /    "+eng.valueText(cx::kGlide));
    item(device,"GRID","3 EF44    /    EN16    PBF4    EN16");
    device.removeFromTop(26);
    gridKey(g,device.removeFromTop(66),"AUDIO, MIDI  +  CONTROLLER SETUP",aAudio,0,false,ice,hAct);
    left.removeFromTop(12);
    auto controls=left.removeFromBottom(123);
    gridDial(g,controls.removeFromLeft(220),cx::kKey,"KEY",ice,0);
    gridDial(g,controls.removeFromLeft(220),cx::kGlide,"GLIDE",ice,0);
    gridKey(g,controls.reduced(18,30),"FILL",aFillRig,0,false,yellow,hAct);
    auto view=section(left,"02    /    STAGE",ice);
    gridKey(g,view.removeFromTop(52).reduced(0,4),wantThree?"3D ON":"3D OFF",sStage,0,wantThree,ice);
    if(wantThree){
        gridKey(g,view.removeFromTop(52).reduced(0,4),"NEXT CAMERA     /     V",sRigOption,'V',false,paper);
        gridKey(g,view.removeFromTop(52).reduced(0,4),eyeLocked?"VIEW LOCKED     /     K":"FREE CAMERA     /     K",sRigOption,'K',eyeLocked,ice);
        gridKey(g,view.removeFromTop(52).reduced(0,4),"FOLLOW CONTROLS     /     M",sRigOption,'M',eyeFollow,ice);
    }
    item(view,"DATA","SHARED WITH SF-000");
    item(view,"BUILD","JUMBO-J   /   R6");
    gridKey(g,view.removeFromBottom(54),"FULL SCREEN",aFull,0,false,paper,hAct);
    auto q=section(live.removeFromTop(484),"03    /    CUE  +  TAKE",green);
    auto* cued=ses.cueStackAt(ses.cueCursor);
    item(q,"STACK",ses.cueStack.empty()?String("NONE"):ses.cueStackName);
    item(q,"POS",String(ses.cueCursor+1)+"   /   "+String((int)ses.cueStack.size()));
    item(q,"CUE",cued?cued->name:String("-"));
    auto nav=q.removeFromTop(70);
    gridKey(g,nav.removeFromLeft(259).reduced(3,5),"NEXT STACK",aCueFrom,0,false,paper,hAct);
    gridKey(g,nav.removeFromLeft(210).reduced(3,5),"<    PREV",aCuePrev,0,false,dim,hAct);
    gridKey(g,nav.reduced(3,5),"NEXT    >",aCueNext,0,false,dim,hAct);
    gridKey(g,q.removeFromTop(80).reduced(3,6),ses.takePending()?"TAKE PENDING":"TAKE CUE",aTakeCue,0,ses.cueReady(),green,hAct);
    live.removeFromTop(12);
    auto trans=section(live,"04    /    TRANS",fire);
    auto tx=trans.removeFromTop(98);
    gridKey(g,tx.removeFromLeft(342).reduced(4,6),ses.transBeatsLeft()>0?String(ses.transBeatsLeft()/4,1)+"   BARS":"FIRE",aTransFire,0,ses.transBeatsLeft()>0,fire,hAct);
    gridKey(g,tx.reduced(4,6),"ARM     /     "+String(ses.transWaiting()),aTransArm,0,ses.transArmed,yellow,hAct);
    const int fields[]={Session::tBars,Session::tLevel,Session::tLead,Session::tHit,Session::tDub,Session::tSpace};
    for(int i=0;i<3;i++){
        auto row=trans.removeFromTop(106);
        for(int j=0;j<2;j++){
            int k=i*2+j;
            gridKey(g,row.removeFromLeft(342).reduced(4,8),ses.transSays(fields[k]),aTransBars+k,0,false,paper,hAct);
        }
    }
    gridText(g,trans,"TAP A VALUE TO CYCLE",18,dim);
    auto editors=section(r.removeFromTop(484),"05    /    EDIT",yellow);
    for(int i=0;i<4;i++){
        Page to=i==0?pLibrary:i==1?pMacros:i==2?pArrange:pPockets;
        gridKey(g,editors.removeFromTop(88).reduced(0,7),i==0?"SNAPSHOT BROWSER":i==1?"MODULE RACK":i==2?"ARRANGEMENT":"POCKETS",sGo,to,false,yellow);
    }
    r.removeFromTop(12);
    auto legacy=section(r,"06    /    ORIG",dim);
    gridText(g,legacy.removeFromTop(45),"TEMPORARY VIEW    /    YOUR GRID SESSION STAYS OPEN",19,paper,-1);
    gridText(g,legacy.removeFromTop(45),"USE < GRID AT TOP LEFT OR F6 TO COME BACK",19,ice,-1);
    legacy.removeFromTop(27);
    const char* labels[]={"ORIGINAL BANKS","ORIGINAL LIBRARY  +  ONLINE","ORIGINAL MODULES","ORIGINAL POCKETS","ORIGINAL ARRANGEMENT"};
    for(int i=0;i<5;i++)gridKey(g,legacy.removeFromTop(78).reduced(0,7),labels[i],sOriginal,i,false,dim);
}
void Screen::gridEditAction(int a,int b)
{
    const bool song=desk==dSong;
    switch(a){
        case sTravel:travelAction(b);break;
        case sTab:rackTab=b;rackOffset=0;deskPage=0;break;
        case sDrawerPage:{
            int& offset=b/2==1?savedPage:b/2==2?rackOffset:b/2==3?orgPage:deskPage;
            offset=std::max(0,offset+(b%2?1:-1));
            if(song && b/2==0)followPart=false;
            break;
        }
        case sSearch:searchFocus=true;break;
        case sClearQuery:query.clear();orgPage=0;break;
        case sFilter:browserFilter=b;orgPage=0;break;
        case sOrgSort:orgSort=b;orgPage=0;if(b==3)orgLike=grChip;break;
        case sLibTaken:libTaken=b;orgPage=0;break;
        case sLibUsed:libUsed=b;orgPage=0;break;
        case sLibCell:libCell=libCell==b?-1:b;orgPage=0;break;
        case sInsPage:insPage[(b/4)&1]=insPage[(b/4)&1]==b%4?-1:b%4;break;
        case sFav:if(juce::isPositiveAndBelow(b,(int)ses.library.size())){
            auto id=ses.library[(size_t)b].id;ses.setFav(id,!ses.isFav(id));
        }break;
        case sArchive:if(ses.findSnap(grChip))ses.setArchived(grChip,!ses.isArchived(grChip));break;
        case sRename:
            if(b==1)nameIs(1,grChip);
            if(b==2)nameIs(2,0,selKnob);
            if(b==5)nameIs(5,0,-1,ses.moduleAt);
            if(b==6)nameIs(6,0,-1,ses.arrAtId);
            renameNamed();break;
        case sScopeSet:
            grKeys&=Session::kBlendKey;
            if(b==0)grKeys|=Session::kAllLanes|Session::kNotesKey;
            else if(b<3){
                grKeys|=Session::kNotesKey;
                for(int i=0;i<kLanes;i++)if((i<6)==(b==1))grKeys|=1u<<Session::surfaceOrder()[(size_t)i];
            }
            if(ses.cueing()==grChip && grChip){
                auto sc=Session::scopeOf(grKeys&Session::kAllLanes);sc.notes=(grKeys&Session::kNotesKey)!=0;ses.cueWith(grChip,sc,sc.notes?1:0);
            }break;
        case sExportSaved:{
            // (Mini-J) the module that is loaded, as a file: for a USB stick, for the unit, for someone else
            // (what goes with it is said first: which room, which files, how long. One with no room of its own can be given the one it is heard in)
            juce::Component::SafePointer<Screen> safe(this);
            auto go=[safe]{
                if(safe==nullptr)return;
                safe->exportPicker=std::make_unique<juce::FileChooser>("Export module",juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile(juce::File::createLegalFileName(safe->ses.moduleName().isEmpty()?String("MODULE"):safe->ses.moduleName())+".sf000"),"*.sf000");
                safe->exportPicker->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe](const juce::FileChooser& c){
                    if(safe==nullptr||c.getResult()==juce::File())return;
                    String why;if(mini::on&&safe->ses.moduleTempo()<=0)safe->ses.moduleTempo(safe->eng.tempo());safe->gridNotice(safe->ses.moduleExport(c.getResult().withFileExtension("sf000"),why)?"EXPORTED "+c.getResult().getFileNameWithoutExtension().toUpperCase():"NOT EXPORTED: "+why);
                });
            };
            const int at=ses.moduleIndex();const bool roomless=!ses.moduleRoom(at).isObject();
            auto box=juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("EXPORT "+ses.moduleName()).withMessage(ses.moduleNeedsSay(at)).withAssociatedComponent(this);
            box=roomless?box.withButton("EXPORT WITH THE ROOM IT IS IN NOW").withButton("EXPORT WITHOUT ONE").withButton("CANCEL"):box.withButton("EXPORT").withButton("CANCEL");
            juce::AlertWindow::showAsync(box,[safe,go,roomless](int r){
                // (the buttons' numbers, as JUCE gives them: the first 1, the last 0)
                if(safe==nullptr||r==0)return;
                if(roomless&&r==1)safe->ses.roomBind();
                go();
            });
            break;
        }
        case sSelectSaved:case sNewSaved:case sCopySaved:{
            if(a==sSelectSaved&&b>=0){savedPick=b;break;}
            if(ses.arrEdit>=0||ses.learning>=0){gridNotice("FINISH EDIT OR LEARN FIRST");break;}
            if(song&&ses.arrPlaying()){gridNotice("STOP ARRANGEMENT PLAYBACK TO SWITCH");break;}
            int index=-1;
            if(song){
                if(a==sNewSaved)index=ses.arrsNew();
                else if(a==sCopySaved)index=ses.arrsCopy();
                else if(ses.arrsLoad(savedPick))index=ses.arrsIndex();
                if(index>=0){selPart=ses.arrangement.empty()?-1:0;gridScroll[0]=0;}
            }else{
                if(a==sNewSaved)index=ses.moduleNew();
                else if(a==sCopySaved)index=ses.moduleCopy();
                else if(ses.moduleLoad(savedPick))index=ses.moduleIndex();
                if(index>=0){selKnob=0;gridScroll[2]=gridScroll[3]=0;}
            }
            if(index>=0){savedPage=index/savedRows;savedPick=-1;deskPage=0;gridNotice(song?ses.arrsName():ses.moduleName());}
            else gridNotice("SELECTION UNCHANGED");
            break;
        }
        case sGoPart:selPart=b;deskPage=arrPageOf(b);gridScroll[0]=b/6;followPart=false;break;
        case sFocusPart:followPart=!followPart;break;
        case sMacroOp:
            if(b==0||b==3)gridNotice(ses.knobKeep(selKnob,b==3)>=0?"CONTROL SAVED":"CHOOSE A CONTROL WITH CONTENT");
            if(b==1)gridNotice(ses.stackKeep(selKnob)>=0?"STACK SAVED":"ADD A SNAPSHOT FIRST");
            if(b==2)gridNotice(ses.prepareCueStack(selKnob)?"CUE STACK READY":"ADD A SNAPSHOT FIRST");
            break;
        case sPaste:
            if(ses.learning>=0){gridNotice("FINISH LEARN FIRST");break;}
            if(rackTab==2)gridNotice(ses.stackOnto(b,selKnob)?"STACK APPENDED":"CHOOSE A STACK WITH ENOUGH ROOM");
            else gridNotice(ses.knobPut(b,selKnob)==Session::putDone?"CONTROL LOADED":"CHOOSE AN EMPTY CONTROL OF THE SAME KIND");
            break;
        case sSequenceOp:{
            const int sd=b/4;
            if(juce::isPositiveAndBelow(sd,2) && ses.seqLane(sd)>=0){
                rigSeqTo(sd);
                act(b%4==0?aNudgeL:b%4==1?aNudgeR:b%4==2?aStepRec:aLiveIn);
            }break;
        }
        case sRigOption:keyPressed(juce::KeyPress(b,juce::ModifierKeys(),(juce::juce_wchar)b));break;
        default:break;
    }
}
