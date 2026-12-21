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
    if(desk==dBrowser && next!=dBrowser && ses.cueing()==grChip)ses.cue(0);
    desk=dClosed;searchFocus=false;savedPick=-1;deskPage=0;savedPage=0;rackOffset=0;
    if(next==dBrowser){
        if(afterAdd!=dClosed){browserFilter=0;query.clear();}
        if(studioMode!=sLibrary)gridChoose(sLibrary);
        if(!ses.findSnap(grChip)&&!ses.library.empty())grChip=ses.library.back().id;
    }
    if(next==dSong){
        if(studioMode!=sArrange)gridChoose(sArrange);
        ses.arrsReady();savedPage=std::max(0,ses.arrsIndex())/10;
        selPart=juce::jlimit(-1,(int)ses.arrangement.size()-1,selPart);
        if(selPart<0&&!ses.arrangement.empty())selPart=0;
        deskPage=std::max(0,selPart)/7;
    }
    if(next==dRack){
        if(studioMode!=sModules)gridChoose(sModules);
        ses.modulesReady();savedPage=std::max(0,ses.moduleIndex())/10;
        if(!Session::isStack(selKnob)&&!Session::isMacro(selKnob))selKnob=0;
        if(Session::isStack(selKnob))deskPage=gridScroll[3]*5/7;
    }
    if(next==dSpace){eng.watchPockets(true);pkSig.fill(0);}
    if(next!=dBrowser && next!=dClosed)afterAdd=dClosed;
    desk=next;hits.clear();kbStale=true;cfgStale=stash.stale=true;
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
    query=query.substring(0,48);deskPage=0;hits.clear();repaint();return true;
}
void Screen::gridDesk(G& g)
{
    using namespace gs;
    R area(16,90,2184,1200);if(off(g,area))return;
    auto top=area.removeFromTop(72);area.removeFromTop(12);gridPad(g,top,gs::base);top.reduce(12,11);
    gridKey(g,top.removeFromLeft(144),"<   BACK",sDone,0,true,ice);top.removeFromLeft(24);
    auto label=desk==dBrowser?"SNAPS":desk==dRack?"RACK":desk==dSong?"ARR":desk==dSpace?"PKTS":"TOOLS";
    gridText(g,top.removeFromLeft(298),label,32,paper,-1);
    if(desk==dSong||desk==dRack){
        gridText(g,top.removeFromRight(435),"SAVED AUTOMATICALLY   /   GRID SET",18,dim,1);
        if(desk==dSong)gridText(g,top.removeFromRight(240),String(ses.arrBars())+" BARS    /    "+String(ses.arrSeconds(),1)+" s",22,ice);
        const bool song=desk==dSong;
        auto titleBar=top.removeFromLeft(684);
        gridText(g,titleBar,song?ses.arrsName():ses.moduleName(),29,yellow,-1);
        nameAt(song?6:5,0,-1,song?ses.arrAtId:ses.moduleAt,titleBar);
        gridKey(g,top.removeFromLeft(128),"RENAME",sRename,song?6:5,false,paper);
    }else if(desk==dBrowser){
        gridText(g,top.removeFromRight(410),String((int)ses.library.size())+"  SNAPSHOTS    /    LOCAL SET",20,dim,1);
        gridKey(g,top.removeFromLeft(627),query.isNotEmpty()?query+(searchFocus?"|":""):searchFocus?"TYPE A NAME   |":"SEARCH BY NAME",sSearch,0,searchFocus,paper);
        gridKey(g,top.removeFromLeft(95).reduced(5,0),"CLEAR",sClearQuery,0,false,dim);
        for(int i=0;i<3;i++)gridKey(g,top.removeFromLeft(134).reduced(3,0),i==0?"RECENT":i==1?"FAVORITES":"ARCHIVE",sFilter,i,browserFilter==i,yellow);
    }else if(desk==dSpace)gridText(g,top,"28 BANDS   /   11 LANES   +   DUB   +   SPACE",20,dim,1);
    else gridText(g,top,"JUMBO-J    /    GRID R6",20,dim,1);
    if(off(g,area))return;
    if(desk==dBrowser)gridBrowser(g,area);
    else if(desk==dRack)gridRack(g,area);
    else if(desk==dSong)gridSong(g,area);
    else if(desk==dSpace)gridPockets(g,area);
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
        int bit=scopePartAt(i);auto cell=r.removeFromLeft(w).reduced(2,1);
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
    const auto row=r.getHeight()/kLanes;
    for(int i=0;i<kLanes;i++){
        const int lane=Session::surfaceOrder()[(size_t)i];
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
void Screen::gridBrowser(G& g,R r)
{
    using namespace gs;
    auto detail=r.removeFromRight(754);r.removeFromRight(12);
    if(!off(g,r)){
        std::vector<int> indices;
        for(int i=(int)ses.library.size()-1;i>=0;--i){
            const auto& s=ses.library[(size_t)i];
            if((browserFilter==2)!=ses.isArchived(s.id)||(browserFilter==1&&!ses.isFav(s.id)))continue;
            if(query.isEmpty()||s.name.containsIgnoreCase(query))indices.push_back(i);
        }
        const int n=(int)indices.size();
        auto strip=r.removeFromBottom(60);gridPad(g,strip,gs::base);strip.reduce(16,8);
        gridPager(g,strip.removeFromRight(345),deskPage,n,9);
        gridText(g,strip,String(n)+"  MATCHES      /      STORED SEQUENCES      /      BRIGHTER STEPS PLAY LOUDER",18,dim,-1);
        if(!n)gridText(g,r,query.isEmpty()?"NO SNAPSHOTS IN THIS VIEW":"NO MATCHES",29,dim);
        float w=(r.getWidth()+12)/3,h=r.getHeight()/3;
        for(int j=0;j<9 && deskPage*9+j<n;j++){
            int i=indices[(size_t)(deskPage*9+j)];
            const auto& sn=ses.library[(size_t)i];
            R tile(r.getX()+w*(j%3),r.getY()+h*(j/3),w-12,h-12);
            if(off(g,tile))continue;
            bool sel=grChip==sn.id,heard=ses.cueing()==sn.id;
            gridPad(g,tile,sel?gs::mid:gs::base);
            if(sel){g.setColour(yellow);g.drawRoundedRectangle(tile.reduced(1.5f),6,3);}
            hit(tile,hStudio,sSelectChip,i);
            tile.reduce(15,13);
            auto titleRow=tile.removeFromTop(49);
            gridKey(g,titleRow.removeFromRight(60).reduced(2,2),"FAV",sFav,i,ses.isFav(sn.id),yellow);
            gridText(g,titleRow,sn.name,25,sel?yellow:paper,-1);
            auto last=tile.removeFromBottom(60);last.removeFromTop(12);
            gridKey(g,last.removeFromRight(105),heard?"STOP":"CUE",sCue,i,heard,green);
            gridText(g,last,"#"+String(sn.id)+"     "+(sn.time.toMilliseconds()>0?sn.time.formatted("%d %b %Y"):String()),17,dim,-1);
            gridPattern(g,tile,sn,Session::kAllLanes,false);
        }
    }
    if(off(g,detail))return;
    gridPad(g,detail,gs::base);detail.reduce(20,18);
    auto sn=ses.findSnap(grChip);
    if(!sn){gridText(g,detail,"CAPTURE YOUR FIRST SNAPSHOT",24,dim);return;}
    auto titleRow=detail.removeFromTop(55);
    gridKey(g,titleRow.removeFromRight(121).reduced(2,3),"RENAME",sRename,1,false,paper);
    gridText(g,titleRow,sn->name,32,yellow,-1);nameAt(1,grChip,-1,{},titleRow);
    gridText(g,detail.removeFromTop(42),"SEQUENCES   /   "+String(sn->hasSetup?"INCLUDES SETUP":"PANEL ONLY")+(sn->hasPlayed?"   /   PERFORMANCE DATA":""),18,dim,-1);
    gridPattern(g,detail.removeFromTop(350),*sn,grKeys,true);
    detail.removeFromTop(14);
    auto scope=detail.removeFromTop(44);
    for(int i=3;i>=0;i--)gridKey(g,scope.removeFromRight(87).reduced(2,1),i==0?"ALL":i==1?"LEFT":i==2?"RIGHT":"NONE",sScopeSet,i,false,dim);
    gridText(g,scope,"INCL",22,paper,-1);
    detail.removeFromTop(10);gridScope(g,detail.removeFromTop(117),grKeys,sChipKey,0);
    gridText(g,detail.removeFromTop(49),"R   RTN       B   D-BUS       K   MSTR       N   NOTES",18,dim,-1);
    auto pair=detail.removeFromTop(72).reduced(0,5);bool cue=ses.cueing()==grChip;
    gridKey(g,pair.removeFromLeft(353),cue?"STOP CUE":"CUE IN PHONES",sCue,-1,cue,green);
    pair.removeFromLeft(8);gridKey(g,pair,"RECALL",sRecall,0,false,fire);
    gridKey(g,detail.removeFromTop(72).reduced(0,5),selPart<0?"+   ADD TO ARRANGEMENT":"+   AFTER PART "+two(selPart+1),sAdd,0,previousWorkspace==sArrange,yellow);
    if(Session::isStack(selKnob))gridKey(g,detail.removeFromTop(72).reduced(0,5),"+   STACK  "+two(selKnob+1),sStackAppend,1,previousWorkspace==sModules,ice);
    auto bottom=detail.removeFromBottom(56);
    gridKey(g,bottom.removeFromRight(154),ses.isArchived(grChip)?"RESTORE":"ARCHIVE",sArchive,0,false,dim);
    gridKey(g,bottom.removeFromLeft(182),ses.isFav(grChip)?"FAVORITE":"MARK FAVORITE",sFav,ses.indexOf(grChip),ses.isFav(grChip),yellow);
    if(!Session::isStack(selKnob))return;
    gridText(g,detail.removeFromTop(51),"BLEND MODELS ON STACK",18,dim,-1);
    auto toggle=R(detail.getRight()-135,detail.getY()-46,135,42);
    gridKey(g,toggle,grKeys&Session::kBlendKey?"ON":"OFF",sChipKey,15,(grKeys&Session::kBlendKey)!=0,yellow);
}
void Screen::gridSaved(G& g,R area,bool song)
{
    using namespace gs;
    if(off(g,area))return;
    gridPad(g,area,gs::base);area.reduce(12,12);
    const int active=song?ses.arrsIndex():ses.moduleIndex();
    int n=song?(int)ses.arrs.size():(int)ses.modules.size();
    gridText(g,area.removeFromTop(47),song?"SAVED ARRANGEMENTS":"SAVED MODULES",22,paper,-1);
    auto add=area.removeFromTop(63).reduced(0,5);
    gridKey(g,add.removeFromLeft(add.getWidth()*.48f),"+   NEW",sNewSaved,0,false,ice);
    add.removeFromLeft(7);
    gridKey(g,add,"COPY CURRENT",sCopySaved,0,false,paper);
    area.removeFromTop(8);
    gridPager(g,area.removeFromBottom(48),savedPage,n,10,1);
    auto action=area.removeFromBottom(87).reduced(0,14);
    if(savedPick>=0&&savedPick<n&&active!=savedPick)
        gridKey(g,action,song?"OPEN SELECTION":"LOAD SELECTION",sSelectSaved,-1,true,yellow);
    else gridText(g,action,"SELECT A SAVED "+String(song?"ARRANGEMENT":"MODULE"),17,dim);
    const float rowHeight=area.getHeight()/10.f;
    for(int i=savedPage*10;i<std::min(n,savedPage*10+10);i++){
        auto q=area.removeFromTop(rowHeight).reduced(0,4);
        const auto& id=song?ses.arrs[(size_t)i].id:ses.modules[(size_t)i].id;
        auto name=song?ses.arrs[(size_t)i].name:ses.modules[(size_t)i].name;
        bool sel=i==active,armed=i==savedPick;
        gridPad(g,q,sel?ice:armed?yellow:gs::mid);
        hit(q,hStudio,sSelectSaved,i);
        q.reduce(10,5);
        gridText(g,q.removeFromTop(38),(sel?"*  ":"")+name,22,sel||armed?black:paper,-1);
        if(!recording)gridText(g,q,ses.isArchived(id)?String("ARCHIVED"):song?ses.arrsSays(i):ses.moduleSays(i),16,sel||armed?black:dim,-1);
    }
}
void Screen::gridSong(G& g,R r)
{
    using namespace gs;
    gridSaved(g,r.removeFromLeft(382),true);r.removeFromLeft(12);
    gridArrange(g,r.removeFromRight(406),1);r.removeFromRight(12);
    if(off(g,r))return;
    const int n=(int)ses.arrangement.size(),playing=ses.arrPart();
    auto head=r.removeFromTop(185);gridPad(g,head,gs::base);head.reduce(14,12);
    auto bar=head.removeFromTop(50);
    gridKey(g,bar.removeFromLeft(221),"+    SNAPSHOT",sInsert,0,true,yellow);
    bar.removeFromLeft(9);gridKey(g,bar.removeFromLeft(140),"+    BREAK",aArrBreak,0,false,paper,hAct);
    bar.removeFromLeft(9);gridKey(g,bar.removeFromLeft(151),"FOLLOW",sFocusPart,0,followPart,green);
    gridPager(g,bar.removeFromRight(313),deskPage,n,7);
    gridText(g,bar,String(n)+"   PARTS    /    "+String(ses.arrBars())+"   BARS",21,dim);
    head.removeFromTop(12);
    auto ruler=head.removeFromTop(32);
    gridText(g,ruler,"01",16,dim,-1);
    gridText(g,ruler,playing>=0?"PLAYING   /   "+two(playing+1):"SELECT A SECTION TO JUMP TO ITS CHIP",17,playing>=0?green:dim);
    gridText(g,ruler,String(ses.arrBars()),16,dim,1);
    gridPad(g,head,black);
    head.reduce(5,4);
    if(collect)songTrack=head;
    const auto unit=head.getWidth()/std::max(1,ses.arrBars());float x=head.getX();
    for(int i=0;i<n;i++){
        const auto& p=ses.arrangement[(size_t)i];float w=unit*p.bars;
        auto piece=R(x,head.getY(),w,head.getHeight());x+=w;
        auto c=playing==i?green:selPart==i?yellow:p.isBreak()?gs::line:i%2==0?ice.darker(.42f):ice.darker(.74f);
        g.setColour(c);g.fillRect(piece.reduced(std::min(w*.15f,1.4f),0));
        if(w>28)gridText(g,piece,two(i+1),19,black);
        hit(piece,hStudio,sGoPart,i);
    }
    if(playing>=0){
        const float live=head.getX()+juce::jlimit(0.f,head.getWidth(),unit*(float)ses.arrPos()/4);
        // Recording geometry for an unrelated meter must not advance the
        // last painted playhead. The next timer still needs to erase it.
        if((collect&&(!recording||sheetAll))||songCursor<0)songCursor=live;
        const float whereNow=songCursor;
        g.setColour(paper);g.fillRect(R(whereNow-2,head.getY()-6,4,head.getHeight()+12));
    }
    r.removeFromTop(8);
    if(!n){gridPad(g,r,gs::base);gridText(g,r,"ADD A SNAPSHOT OR A BREAK TO BEGIN",27,dim);return;}
    const float rowHeight=r.getHeight()/7.f;
    for(int i=deskPage*7;i<std::min(n,deskPage*7+7);i++){
        auto q=r.removeFromTop(rowHeight).reduced(0,4);
        if(off(g,q))continue;
        const auto& part=ses.arrangement[(size_t)i];
        auto* snap=ses.findSnap(part.snap);
        auto col=playing==i?green:selPart==i?yellow:dim;
        gridPad(g,q,selPart==i?gs::mid:gs::base);
        g.setColour(col);g.fillRoundedRectangle(q.withWidth(6),3.f);
        q.reduce(14,9);
        gridKey(g,q.removeFromLeft(80).reduced(2,3),two(i+1),sGoPart,i,selPart==i||i==playing,col);
        q.removeFromLeft(8);auto hi=q.removeFromTop(51);
        gridText(g,hi.removeFromLeft(120),"BAR   "+String(ses.arrBarsBefore(i)+1),19,col);
        gridKey(g,hi.removeFromRight(144).reduced(3,1),part.isBreak()?Session::breakName(part.breakQ):String(part.bars)+"   BARS",i,0,false,paper,hArrBars);
        if(!part.isBreak()&&i>0){
            gridKey(g,hi.removeFromRight(205).reduced(3,1),"MORPH   "+Session::morphName(part.morph),i,0,false,yellow,hArrMorph);
            gridKey(g,hi.removeFromRight(141).reduced(3,1),part.fillQ?"FILL   "+Session::breakName(part.fillQ):"FILL   OFF",i,0,false,dim,hArrFill);
        }
        bool cue=ses.cueing()==part.snap && part.snap!=0;
        gridKey(g,hi.reduced(4,1),part.isBreak()?String("BREAK"):snap?(cue?"STOP   /   ":"CUE   /   ")+snap->name:String("MISSING SNAPSHOT"),i,0,cue,cue?green:paper,hArrPart);
        q.removeFromTop(9);
        if(!part.isBreak())gridKeysLine(g,q,part.lanes|(part.notes?Session::kNotesKey:0),hArrKey,i);
        else gridText(g,q,"SILENCE",18,dim);
    }
}
void Screen::gridRack(G& g,R r)
{
    using namespace gs;
    gridSaved(g,r.removeFromLeft(382),false);r.removeFromLeft(12);
    bool stack=Session::isStack(selKnob);
    if(!stack&&!Session::isMacro(selKnob))return;
    const auto& kn=ses.knobs[(size_t)selKnob];
    auto bank=r.removeFromLeft(702);r.removeFromLeft(12);
    if(!off(g,bank)){
        gridPad(g,bank,gs::base);bank.reduce(12,12);
        auto tab=bank.removeFromTop(58);
        gridKey(g,tab.removeFromLeft(339).reduced(2,1),"FADERS  +  STACKS",sTab,0,!rackTab,paper);
        gridKey(g,tab.reduced(2,1),"SAVED CONTROLS",sTab,1,rackTab,ice);
        bank.removeFromTop(12);
        if(!rackTab){
            auto rows=bank.removeFromTop(454);float cw=rows.getWidth()/4;
            for(int i=0;i<4;i++){
                auto strip=rows.removeFromLeft(cw);
                auto slot=ses.bankUp[(size_t)i];
                gridKey(g,strip.removeFromTop(60).reduced(3,3),"FDR "+String(i+1),sKnob,i,selKnob==i,paper);
                for(int j=0;j<4;j++){
                    auto tile=strip.removeFromTop(97).reduced(3);
                    const auto& k=ses.slotKnob(i,j);bool live=slot==j;
                    gridPad(g,tile,live?gs::slots[j]:gs::mid);
                    hit(tile,hStudio,sSlot,i*4+j);
                    gridText(g,tile.removeFromTop(35),"0"+String(j+1),18,live?black:gs::slots[j]);
                    gridText(g,tile,k.name.isEmpty()?String("EMPTY"):k.name,22,live?black:paper);
                }
            }
            gridText(g,bank.removeFromTop(61),"STACKS    /    FIRST FOUR ON PBF4",20,yellow,-1);
            int n=0;
            for(int k=4;k<16;k++)if(Session::isStack(k)){
                const auto& pile=ses.knobs[(size_t)k];float width=bank.getWidth()/2;
                R tile(bank.getX()+(n%2)*width,bank.getY()+(n/2)*80,width,80);++n;
                gridKey(g,tile.reduced(3),two(k+1)+"    "+(pile.name.isEmpty()?String("STACK"):pile.name)+"    /    "+String((int)pile.snaps.size()),sKnob,k,k==selKnob,yellow);
            }
            bank.removeFromTop(400);
            auto bottom=bank.removeFromBottom(59);
            gridKey(g,bottom.removeFromLeft(293).reduced(2),"CUE",aStackCue,0,ses.stackCue,green,hAct);
            gridKey(g,bottom.reduced(2),"TOOLS",sTools,0,false,ice);
        }else{
            auto hdr=bank.removeFromTop(72);
            gridKey(g,hdr.removeFromLeft(338).reduced(3),"KNOBS",sTab,1,rackTab==1,ice);
            gridKey(g,hdr.reduced(3),"STACKS",sTab,2,rackTab==2,yellow);
            const bool pile=rackTab==2;
            int n=pile?(int)ses.stacks.size():(int)ses.keptKnobs.size();
            gridPager(g,bank.removeFromBottom(54),rackOffset,n,10,2);
            gridText(g,bank.removeFromTop(55),pile?"APPEND TO THE SELECTED STACK":"LOAD INTO AN EMPTY CONTROL OF THE SAME KIND",18,dim,-1);
            if(!n)gridText(g,bank,"SAVE A CONTROL TO SEE IT HERE",20,dim);
            const float rowHeight=bank.getHeight()/10.f;
            for(int i=rackOffset*10;i<std::min(n,rackOffset*10+10);i++){
                auto line=bank.removeFromTop(rowHeight).reduced(2,3);
                gridPad(g,line,gs::mid);line.reduce(12,7);
                gridKey(g,line.removeFromRight(125).reduced(2,5),pile?"APPEND":"LOAD",sPaste,i,false,pile?yellow:ice);
                gridText(g,line.removeFromTop(36),pile?ses.stacks[(size_t)i].name:ses.keptKnobs[(size_t)i].name(),23,paper,-1);
                gridText(g,line,pile?String((int)ses.stacks[(size_t)i].snaps.size())+"   SNAPSHOTS":ses.keptSays(i),16,dim,-1);
            }
        }
    }
    if(off(g,r))return;
    gridPad(g,r,gs::base);r.reduce(16,12);
    auto titleRow=r.removeFromTop(64);
    gridText(g,titleRow.removeFromLeft(191),(stack?"STACK    /    ":"FADER    /    ")+two(selKnob+1),22,stack?yellow:fire,-1);
    gridKey(g,titleRow.removeFromRight(127).reduced(3,6),"RENAME",sRename,2,false,paper);
    gridText(g,titleRow,kn.name.isEmpty()?String("UNTITLED"):kn.name,33,paper,-1);nameAt(2,0,selKnob,{},titleRow);
    auto actions=r.removeFromTop(65);
    gridKey(g,actions.removeFromLeft(250).reduced(3,4),stack?"+    SNAPSHOT":"LEARN",stack?sStackAppend:sControl,stack?0:aLearn,true,stack?yellow:fire);
    gridKey(g,actions.removeFromLeft(246).reduced(3,4),"SAVE CONTROL",sMacroOp,0,false,ice);
    if(stack){
        gridKey(g,actions.removeFromLeft(229).reduced(3,4),"SAVE STACK",sMacroOp,1,false,yellow);
        gridKey(g,actions.reduced(3,4),"PREPARE CUE",sMacroOp,2,false,green);
    }else{
        gridKey(g,actions.removeFromLeft(246).reduced(3,4),"UPDATE SAVED",sMacroOp,3,false,ice);
        gridKey(g,actions.reduced(3,4),"HOLD TO CLEAR",aClearKnob,0,false,red,hAct);
    }
    const int count=stack?(int)kn.snaps.size():(int)(kn.links.size()+kn.cfg.size());
    auto summary=r.removeFromTop(73).reduced(0,12);
    gridPager(g,summary.removeFromRight(266),deskPage,count,stack?7:12);
    gridText(g,summary,String(count)+(stack?"   STOPS      /      N   NOTES     M   BLEND":"   TARGETS      /      DRAG THE SIGNED DEPTH"),19,dim,-1);
    if(!count)gridText(g,r,stack?"ADD A SNAPSHOT TO START A MORPH":"PRESS LEARN AND MOVE A CONTROL IN EDIT",24,dim);
    if(stack){
        const float rowHeight=r.getHeight()/7.f;
        for(int i=deskPage*7;i<std::min(count,deskPage*7+7);i++){
            auto tile=r.removeFromTop(rowHeight).reduced(0,4);if(off(g,tile))continue;
            gridPad(g,tile,black);tile.reduce(8,8);
            auto row=tile.removeFromTop(49);auto sn=ses.findSnap(kn.snaps[(size_t)i]);
            gridText(g,row.removeFromLeft(63),two(i+1),21,dim);
            gridKey(g,row.removeFromRight(62).reduced(2,0),"X",sStackDelete,i,false,red);
            for(int d=1;d>=0;--d)gridKey(g,row.removeFromRight(78).reduced(2,0),d?">":"<",sStackMove,2*i+d,false,dim);
            gridKey(g,row.reduced(3,0),sn?sn->name:String("MISSING"),sStopPick,i,ses.cueing()==kn.snaps[(size_t)i],yellow);
            tile.removeFromTop(9);gridKeysLine(g,tile,kn.keysAt((size_t)i),sStackKey,i);
        }
    }else{
        const float rowHeight=r.getHeight()/12.f;
        for(int i=deskPage*12;i<std::min(count,deskPage*12+12);i++){
            auto row=r.removeFromTop(rowHeight).reduced(0,4);if(off(g,row))continue;
            gridPad(g,row,black);row.reduce(10,7);
            String label,loc;float amount=0;
            if(i<(int)kn.links.size()){
                const auto& link=kn.links[(size_t)i];const char* what=nullptr;
                describe(link.ctl,loc,label,what);amount=link.amount;
            }else{
                const auto& link=kn.cfg[(size_t)i-kn.links.size()];Engine::Target t;
                label=ses.cfgName(link);amount=link.amount;
                loc=!ses.cfgTarget(link,t)?"WAITING":t.kind==0?gs::title(t.lane):"CONFIG";
            }
            gridKey(g,row.removeFromRight(57).reduced(2,2),"X",i,1,false,red,hTieEd);
            auto control=row.removeFromRight(374).reduced(4,2);auto num=control.removeFromRight(104);
            gridKey(g,num,(amount>0?"+":"")+String(juce::roundToInt(amount*100))+" %",i,0,false,amount>=0?ice:fire,hTieEd);
            hit(control,hTieEd,i,0);control.reduce(12,17);
            g.setColour(gs::mid);g.fillRect(control);
            float mid=control.getCentreX(),value=mid+control.getWidth()*.5f*juce::jlimit(-1.f,1.f,amount);
            g.setColour(amount>0?ice:fire);g.fillRect(R(std::min(mid,value),control.getY(),std::abs(mid-value),control.getHeight()));
            g.setColour(paper);g.fillRect(R(mid-1,control.getY()-4,2,control.getHeight()+8));
            gridText(g,row.removeFromLeft(196),loc,18,dim,-1);gridText(g,row,label,22,paper,-1);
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
    auto h=r.getHeight()/Pockets::kParts;
    for(int i=0;i<Pockets::kParts;i++){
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
        case sTab:rackTab=b;rackOffset=0;break;
        case sDrawerPage:{
            int& offset=b/2==1?savedPage:b/2==2?rackOffset:deskPage;
            offset=std::max(0,offset+(b%2?1:-1));
            if(song && b/2==0)followPart=false;
            break;
        }
        case sSearch:searchFocus=true;break;
        case sClearQuery:query.clear();deskPage=0;break;
        case sFilter:browserFilter=b;deskPage=0;break;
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
            if(index>=0){savedPage=index/10;savedPick=-1;deskPage=0;gridNotice(song?ses.arrsName():ses.moduleName());}
            else gridNotice("SELECTION UNCHANGED");
            break;
        }
        case sGoPart:selPart=b;deskPage=b/7;gridScroll[0]=b/6;followPart=false;break;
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
