// Grid R8. The three pages the top bar opens: MODULES, ARRANGE and LIBRARY, and the one snapshot organizer they share.
// Wiley, Dec 21: "module interface should have everything I need to create modules right there on the page, including a
// robust way of sorting through snapshots. The same minimal snapshot organizer can also be used on the Arrange page as
// well. then the library page is the same but with more tools to work with snapshots." And: "don't put the long
// descriptions of how to use things anywhere in the UI" (labels only), "5 letter limit should only apply to the knob
// labels", "give everything just a bit more padding". The pages keep what the session already does (stacks, parts,
// saved modules and arrangements, cue, recall); only where it is done from is new.

// A number read on the deck: the readouts' own face and colour, at the size its place wants.
void Screen::gridRead(G& g,R r,const String& s,float ht,int pos)
{
    if(recording||!vis(g,r))return;
    auto font=face(BinaryData::B612MonoRegular_ttf,BinaryData::B612MonoRegular_ttfSize,ht,0);
    textRaw(g,s,r,font,Colour(0xffffc03a),pos<0?juce::Justification::centredLeft:pos>0?juce::Justification::centredRight:juce::Justification::centred);
}
// The page of the arrangement's rows that part begins on.
int Screen::arrPageOf(int part) const
{
    return std::max(0,ses.arrBarsBefore(juce::jlimit(0,(int)ses.arrangement.size(),part)))/(kArrRowBars*kArrRows);
}
// Where a snapshot is used: the stack stops and the parts that hold it, a line for each (at most `most`).
juce::StringArray Screen::usedSays(juce::int64 id,int most) const
{
    juce::StringArray says;
    for(int k=Session::kMacroKnobs;k<16;k++)if(Session::isStack(k)){
        const auto& kn=ses.knobs[(size_t)k];
        for(size_t i=0;i<kn.snaps.size();i++)if(kn.snaps[i]==id)says.add("STACK "+String(k-Session::kMacroKnobs+1)+"     STOP "+String((int)i+1));
    }
    for(size_t i=0;i<ses.arrangement.size();i++){
        const auto& p=ses.arrangement[i];
        if(!p.isBreak()&&p.snap==id)says.add("ARRANGEMENT     PART "+gs::two((int)i+1)+"     "+String(p.bars)+" BARS");
    }
    while(says.size()>most)says.remove(says.size()-1);
    return says;
}
// The snapshots the organizer shows, as places in the library, in the order it shows them.
std::vector<int> Screen::orgList(int mode)
{
    std::vector<int> v;
    std::set<juce::int64> inStack,inArr;
    if(mode==2&&libUsed){
        for(int k=Session::kMacroKnobs;k<16;k++)if(Session::isStack(k))for(auto id:ses.knobs[(size_t)k].snaps)inStack.insert(id);
        for(const auto& p:ses.arrangement)if(!p.isBreak())inArr.insert(p.snap);
    }
    const auto today=juce::Time::getCurrentTime();
    for(int i=(int)ses.library.size()-1;i>=0;--i){
        const auto& s=ses.library[(size_t)i];
        if((browserFilter==2)!=ses.isArchived(s.id))continue;
        if(browserFilter==1&&!ses.isFav(s.id))continue;
        if(query.isNotEmpty()&&!s.name.containsIgnoreCase(query))continue;
        if(mode==2){
            if(libTaken&&(today-s.time).inDays()>(libTaken==1?1.0:7.0))continue;
            const bool st=inStack.count(s.id)!=0,ar=inArr.count(s.id)!=0;
            if((libUsed==1&&!st)||(libUsed==2&&!ar)||(libUsed==3&&(st||ar)))continue;
            if(libCell>=0&&(!s.profile.has||Session::energyRow(s.profile)!=libCell/4||Session::brightCol(s.profile)!=libCell%4))continue;
        }
        v.push_back(i);
    }
    auto prof=[&](int i)->const Profile&{return ses.library[(size_t)i].profile;};
    if(orgSort==1||orgSort==2)
        std::stable_sort(v.begin(),v.end(),[&](int a,int b){
            const auto& pa=prof(a);const auto& pb=prof(b);
            if(pa.has!=pb.has)return pa.has;
            if(!pa.has)return false;
            return orgSort==1?pa.energy>pb.energy:pa.bright>pb.bright;
        });
    if(orgSort==3){
        // LIKE THIS: nearest in sound to the snapshot that was chosen when the key was pressed (none: to what is playing)
        const auto* ref=ses.findSnap(orgLike);
        const Profile like=ref&&ref->profile.has?ref->profile:ses.heardNow();
        std::unordered_map<juce::int64,int> rank;int at=0;
        for(auto id:ses.fitting(like,Session::Fit::like,1<<20))rank[id]=at++;
        auto place=[&](int i){auto f=rank.find(ses.library[(size_t)i].id);return f==rank.end()?1<<30:f->second;};
        std::stable_sort(v.begin(),v.end(),[&](int a,int b){return place(a)<place(b);});
    }
    return v;
}
// THE ORGANIZER. One on each page: how the snapshots are sorted and which are shown, a name to find, what of the rig a
// snapshot is taken for, the snapshots themselves (each with its picture, how much is going on in it and how bright it is,
// CUE, FAV and, where the page has somewhere to put it, +), and the page's own key under them.
// mode: 0 MODULES (a snapshot goes onto the chosen stack), 1 ARRANGE (after the chosen part), 2 LIBRARY (nowhere: it is chosen).
void Screen::gridOrganizer(G& g,R r,int mode)
{
    using namespace gs;
    if(off(g,r))return;
    gridPad(g,r,gs::base);r.reduce(18,16);
    const auto list=orgList(mode);
    const int n=(int)list.size();
    auto head=r.removeFromTop(44);
    gridRead(g,head.removeFromRight(140),String(n),24,1);
    gridText(g,head,"SNAPSHOTS",26,paper,-1);
    r.removeFromTop(10);
    const float lab=92;
    auto row=r.removeFromTop(48);
    gridText(g,row.removeFromLeft(lab),"SORT",18,dim,-1);
    {
        static const char* const names[]={"NEWEST","ENERGY","BRIGHT","LIKE THIS"};
        const float w=row.getWidth()/4;
        for(int i=0;i<4;i++)gridKey(g,row.removeFromLeft(w).reduced(3,2),names[i],sOrgSort,i,orgSort==i,yellow);
    }
    r.removeFromTop(8);
    row=r.removeFromTop(48);
    gridText(g,row.removeFromLeft(lab),"SHOW",18,dim,-1);
    {
        static const char* const names[]={"ALL","FAVORITES","ARCHIVE"};      // (SORT's NEWEST is what puts the recent ones first)
        const float w=row.getWidth()/3;
        for(int i=0;i<3;i++)gridKey(g,row.removeFromLeft(w).reduced(3,2),names[i],sFilter,i,browserFilter==i,yellow);
    }
    r.removeFromTop(8);
    row=r.removeFromTop(48);
    gridText(g,row.removeFromLeft(lab),"FIND",18,dim,-1);
    gridKey(g,row.removeFromRight(110).reduced(3,2),"CLEAR",sClearQuery,0,false,dim);
    gridKey(g,row.reduced(3,2),query+(searchFocus?"|":""),sSearch,0,searchFocus,paper);
    r.removeFromTop(8);
    row=r.removeFromTop(92);
    {
        auto side=row.removeFromLeft(lab);
        gridText(g,side.removeFromTop(46),"TAKE",18,dim,-1);
        gridKey(g,side.reduced(0,3).withTrimmedRight(8),"ALL",sScopeSet,0,false,dim);
        gridScope(g,row,grKeys,sChipKey,0);
        // (a stack's stop has one key more: M, whether the models blend as the knob turns toward it)
        if(mode==0)gridKey(g,R(row.getX()+row.getWidth()/8*7,row.getY()+row.getHeight()/2,row.getWidth()/8,row.getHeight()/2).reduced(2),"M",sChipKey,15,(grKeys&Session::kBlendKey)!=0,yellow);
    }
    r.removeFromTop(12);
    auto foot=r.removeFromBottom(mode==2?0:62);
    if(mode!=2)r.removeFromBottom(10);
    auto pager=r.removeFromBottom(46);r.removeFromBottom(10);
    const int cols=std::max(1,(int)((r.getWidth()+10)/228)),rows=std::max(1,(int)((r.getHeight()+10)/188)),per=cols*rows;
    orgPer=per;
    gridPager(g,pager.withSizeKeepingCentre(std::min(pager.getWidth(),420.f),pager.getHeight()),orgPage,n,per,3);
    if(!n)gridText(g,r,"NO SNAPSHOTS",22,dim);
    const float w=(r.getWidth()+10)/cols,h=(r.getHeight()+10)/rows;
    for(int j=0;j<per&&orgPage*per+j<n;j++){
        const int i=list[(size_t)(orgPage*per+j)];
        const auto& sn=ses.library[(size_t)i];
        R tile(r.getX()+w*(j%cols),r.getY()+h*(j/cols),w-10,h-10);
        if(off(g,tile))continue;
        const bool sel=grChip==sn.id,heard=ses.cueing()==sn.id;
        gridPad(g,tile,sel?gs::mid:black);
        if(sel&&!recording&&vis(g,tile)){g.setColour(yellow);g.drawRoundedRectangle(tile.reduced(1.5f),6,3);}
        hit(tile,hStudio,sSelectChip,i);
        tile.reduce(9,8);
        auto top=tile.removeFromTop(26);
        gridRead(g,top.removeFromRight(top.getWidth()*.42f),sn.time.toMilliseconds()>0?sn.time.formatted("%d %b").toUpperCase():String(),15,1);
        gridText(g,top,sn.name,17,sel?yellow:paper,-1);
        auto keys=tile.removeFromBottom(40);tile.removeFromBottom(6);
        const float kw=keys.getWidth()/(mode==2?2:3);
        gridKey(g,keys.removeFromLeft(kw).reduced(2,1),heard?"STOP":"CUE",sCue,i,heard,green);
        gridKey(g,keys.removeFromLeft(kw).reduced(2,1),"FAV",sFav,i,ses.isFav(sn.id),yellow);
        if(mode!=2)gridKey(g,keys.reduced(2,1),"+",sOrgAdd,i,false,paper);
        tile.removeFromTop(4);
        // how much is going on in it, and how bright it is: two bars beside its picture, each named
        auto bars=tile.removeFromRight(34);tile.removeFromRight(6);
        if(!recording&&vis(g,bars)){
            auto names=bars.removeFromBottom(15);
            for(int b=0;b<2;b++){
                R bar=R(bars.getX()+b*18,bars.getY(),14,bars.getHeight());
                g.setColour(black);g.fillRoundedRectangle(bar,3);g.setColour(gs::line);g.drawRoundedRectangle(bar,3,1);
                if(sn.profile.has){
                    const float v=juce::jlimit(0.f,1.f,b?sn.profile.bright:sn.profile.energy);
                    g.setColour(b?yellow:fire);g.fillRoundedRectangle(bar.withTop(bar.getBottom()-std::max(3.f,bar.getHeight()*v)).reduced(2,2),2);
                }
                gridText(g,R(bar.getX()-2,names.getY(),18,15),b?"B":"E",12,dim);
            }
        }
        gridPattern(g,tile,sn,grKeys&Session::kAllLanes,false);
    }
    if(mode==0){
        const bool stack=Session::isStack(selKnob);
        gridKey(g,foot,stack?"+     STACK "+String(selKnob-Session::kMacroKnobs+1):String("+     STACK"),sStackAppend,1,stack&&ses.findSnap(grChip)!=nullptr,stack?yellow:dim);
    }else if(mode==1)
        gridKey(g,foot,selPart<0?String("+     ARRANGEMENT"):"+     AFTER PART "+two(selPart+1),sAdd,0,ses.findSnap(grChip)!=nullptr,yellow);
}
// The modules and the arrangements that are kept: the one in use, another chosen to load, a new one, a copy.
void Screen::gridSaved(G& g,R area,bool song)
{
    using namespace gs;
    if(off(g,area))return;
    const int active=song?ses.arrsIndex():ses.moduleIndex();
    const int n=song?(int)ses.arrs.size():(int)ses.modules.size();
    auto head=area.removeFromTop(46);
    gridKey(g,head.removeFromRight(104).reduced(3,3),"COPY",sCopySaved,0,false,paper);
    gridKey(g,head.removeFromRight(104).reduced(3,3),"NEW",sNewSaved,0,false,paper);
    if(mini::on&&!song)gridKey(g,head.removeFromRight(130).reduced(3,3),"EXPORT",sExportSaved,0,false,yellow);
    gridText(g,head,"SAVED",18,dim,-1);
    area.removeFromTop(6);
    auto foot=area.removeFromBottom(46);area.removeFromBottom(6);
    savedRows=std::max(1,(int)(area.getHeight()/52));
    gridKey(g,foot.removeFromRight(150).reduced(3,3),"LOAD",sSelectSaved,-1,savedPick>=0&&savedPick<n&&savedPick!=active,yellow);
    gridPager(g,foot.reduced(0,3),savedPage,n,savedRows,1);
    for(int i=savedPage*savedRows;i<std::min(n,(savedPage+1)*savedRows);i++){
        auto q=area.removeFromTop(52).reduced(0,3);
        const auto& id=song?ses.arrs[(size_t)i].id:ses.modules[(size_t)i].id;
        const auto name=song?ses.arrs[(size_t)i].name:ses.modules[(size_t)i].name;
        gridKey(g,q,name+(ses.isArchived(id)?"     /     ARCHIVED":""),sSelectSaved,i,i==active||i==savedPick,i==active?paper:yellow);
    }
}
// MODULES. Left, the module as the PBF4 has it: its four stack knobs (chosen by a press, turned as they are on the deck)
// and its four faders, each with its four macros. Middle, the knob or fader chosen: a stack's stops, or what a macro is
// tied to. Right, the organizer: a snapshot's + puts it on the chosen stack.
void Screen::gridRack(G& g,R r)
{
    using namespace gs;
    gridOrganizer(g,r.removeFromRight(kOrgW),0);r.removeFromRight(12);
    auto left=r.removeFromLeft(560);r.removeFromLeft(12);
    if(!off(g,left)){
        gridPad(g,left,gs::base);left.reduce(18,16);
        auto head=left.removeFromTop(48);
        gridKey(g,head.removeFromRight(116).reduced(3,3),"RENAME",sRename,5,false,paper);
        gridText(g,head.removeFromLeft(112),"MODULE",18,dim,-1);
        gridText(g,head,ses.moduleName(),26,yellow,-1);nameAt(5,0,-1,ses.moduleAt,head);
        left.removeFromTop(12);
        gridText(g,left.removeFromTop(30),"STACKS",18,dim,-1);
        auto knobs=left.removeFromTop(148);
        const float cw=knobs.getWidth()/4;
        auto chosen=[&](R q){
            if(recording||!vis(g,q))return;
            g.setColour(yellow.withAlpha(.10f));g.fillRoundedRectangle(q,8);
            g.setColour(yellow);g.drawRoundedRectangle(q.reduced(1),8,2);
        };
        for(int i=0;i<4;i++){
            const int k=Session::kMacroKnobs+i;
            R top=knobs.withWidth(cw).translated(cw*i,0).reduced(5,2);
            const bool assigned=ses.knobLive(k);
            if(selKnob==k)chosen(top);
            if(seen(g,top))lastShown[(size_t)(cx::kSnap+k)]=shownOf(cx::kSnap+k);
            const auto name=ses.knobs[(size_t)k].name;
            knobCtl=assigned?cx::kSnap+k:-1;knobLight=assigned?yellow:dim;
            jumboDial(g,top.withTrimmedTop(18),assigned?eng.shown(cx::kSnap+k):0,name.isEmpty()?"S "+String(i+1):name,assigned?yellow:dim,false);
            knobCtl=-1;
            if(assigned)hit(top,hSnapKnob,k,0);else hit(top,hStudio,sKnob,k);
        }
        left.removeFromTop(16);
        gridText(g,left.removeFromTop(30),"FADERS",18,dim,-1);
        auto fad=left.removeFromTop(292);left.removeFromTop(8);
        auto keys=left.removeFromTop(4*54);
        for(int i=0;i<4;i++){
            R strip=fad.withWidth(cw).translated(cw*i,0).reduced(5,0);
            const int slot=ses.bankUp[(size_t)i];
            const bool live=ses.knobLive(i);
            if(selKnob==i)chosen(strip);
            strip.reduce(2,6);
            if(seen(g,strip))lastShown[(size_t)(cx::kSnap+i)]=shownOf(cx::kSnap+i);
            const auto value=gridMacroValue(i);
            if(collect)gridMacros[(size_t)i]=strip;
            if(collect&&(!recording||sheetAll))gridMacroWas[(size_t)i]=value;
            gridFader(g,strip,value,live?gs::slots[slot]:dim);
            if(live)hit(strip,hSnapKnob,i,0);else hit(strip,hStudio,sKnob,i);
            for(int j=0;j<4;j++){
                R q=R(keys.getX()+cw*i,keys.getY()+54*j,cw,54).reduced(5,3);
                const auto& mk=ses.slotKnob(i,j);
                gridKey(g,q,mk.name.isEmpty()?"M "+String(j+1):mk.name,sSlot,i*4+j,slot==j,gs::slots[j]);
            }
        }
        left.removeFromTop(18);
        gridSaved(g,left,false);
    }
    if(off(g,r))return;
    gridPad(g,r,gs::base);r.reduce(18,16);
    const bool stack=Session::isStack(selKnob);
    if(!stack&&!Session::isMacro(selKnob))return;
    const auto& kn=ses.knobs[(size_t)selKnob];
    auto head=r.removeFromTop(48);
    gridKey(g,head.removeFromRight(116).reduced(3,3),"RENAME",sRename,2,false,paper);
    const auto what=stack?"STACK "+String(selKnob-Session::kMacroKnobs+1):"FADER "+String(selKnob+1)+"     M "+String(ses.bankUp[(size_t)selKnob]+1);
    gridText(g,head.removeFromLeft(stack?124:176),what,18,dim,-1);
    gridText(g,head,kn.name.isEmpty()?String("UNTITLED"):kn.name,26,stack?yellow:gs::slots[ses.bankUp[(size_t)selKnob]],-1);nameAt(2,0,selKnob,{},head);
    r.removeFromTop(10);
    auto actions=r.removeFromTop(52);
    {
        const float w=actions.getWidth()/5;
        if(stack){
            gridKey(g,actions.removeFromLeft(w).reduced(3,3),"SAVE STACK",sMacroOp,1,false,yellow);
            gridKey(g,actions.removeFromLeft(w).reduced(3,3),"SAVE KNOB",sMacroOp,0,false,paper);
            if(mini::on)gridKey(g,actions.removeFromLeft(w).reduced(3,3),"TRAVEL",sTab,rackTab==3?0:3,rackTab==3||ses.travels(selKnob),green);
        }else{
            gridKey(g,actions.removeFromLeft(w).reduced(3,3),ses.learning==selKnob?"KEEP LEARN":"LEARN",sControl,aLearn,ses.learning==selKnob,fire);
            gridKey(g,actions.removeFromLeft(w).reduced(3,3),"SAVE KNOB",sMacroOp,0,false,paper);
            gridKey(g,actions.removeFromLeft(w).reduced(3,3),"UPDATE SAVED",sMacroOp,3,false,paper);
            gridKey(g,actions.removeFromLeft(w).reduced(3,3),"HOLD TO CLEAR",aClearKnob,0,false,red,hAct);
        }
        gridKey(g,actions.removeFromRight(w).reduced(3,3),"SAVED",sTab,rackTab==1||rackTab==2?0:(stack?2:1),rackTab==1||rackTab==2,ice);
    }
    r.removeFromTop(12);
    if(rackTab==4){if(!stack&&shapeAt>=0&&shapeAt<kn.ties()&&shapeOf==shapeName(shapeAt)){gridShape(g,r);return;}rackTab=0;shapeAt=-1;}
    if(rackTab==3){if(stack){gridTravel(g,r);return;}rackTab=0;}
    if(rackTab){
        // what is kept apart from any module: knobs to load into an empty place, stacks to put on the end of the chosen one
        auto tabs=r.removeFromTop(50);
        gridKey(g,tabs.removeFromLeft(tabs.getWidth()*.5f).reduced(3,3),"KNOBS",sTab,1,rackTab==1,ice);
        gridKey(g,tabs.reduced(3,3),"STACKS",sTab,2,rackTab==2,yellow);
        const bool pile=rackTab==2;
        const int n=pile?(int)ses.stacks.size():(int)ses.keptKnobs.size();
        auto pager=r.removeFromBottom(46);r.removeFromBottom(8);r.removeFromTop(8);
        gridPager(g,pager.withSizeKeepingCentre(420,46),rackOffset,n,10,2);
        if(!n)gridText(g,r,"NOTHING SAVED",22,dim);
        const float rowHeight=r.getHeight()/10.f;
        for(int i=rackOffset*10;i<std::min(n,rackOffset*10+10);i++){
            auto line=r.removeFromTop(rowHeight).reduced(0,4);
            gridPad(g,line,black);line.reduce(12,7);
            gridKey(g,line.removeFromRight(130).reduced(2,5),pile?"APPEND":"LOAD",sPaste,i,false,pile?yellow:ice);
            gridText(g,line.removeFromTop(line.getHeight()*.55f),pile?ses.stacks[(size_t)i].name:ses.keptKnobs[(size_t)i].name(),22,paper,-1);
            gridText(g,line,pile?String((int)ses.stacks[(size_t)i].snaps.size())+"   SNAPSHOTS":ses.keptSays(i),16,dim,-1);
        }
        return;
    }
    const int count=stack?(int)kn.snaps.size():(int)(kn.links.size()+kn.cfg.size());
    if(stack){
        gridRibbon(g,r.removeFromTop(58));r.removeFromTop(10);
        auto info=r.removeFromTop(46);r.removeFromTop(8);
        gridPager(g,info.removeFromRight(330),deskPage,count,kStopRows);
        gridRead(g,info.removeFromLeft(70),String(count),24,-1);
        gridText(g,info,"STOPS",18,dim,-1);
        const float rowHeight=r.getHeight()/(float)kStopRows;
        for(int i=deskPage*kStopRows;i<std::min(count,(deskPage+1)*kStopRows);i++){
            auto tile=r.removeFromTop(rowHeight).reduced(0,5);
            if(off(g,tile))continue;
            const auto id=kn.snaps[(size_t)i];
            const auto* sn=ses.findSnap(id);
            gridPad(g,tile,black);tile.reduce(10,9);
            gridText(g,tile.removeFromLeft(48),two(i+1),22,yellow);
            auto pic=tile.removeFromLeft(250);tile.removeFromLeft(14);
            if(sn)gridPattern(g,pic,*sn,kn.keysAt((size_t)i)&Session::kAllLanes,false);
            auto line=tile.removeFromTop(48);
            gridKey(g,line.removeFromRight(128).reduced(3,2),"TAKE OUT",sStackDelete,i,false,red);
            for(int d=1;d>=0;--d)gridKey(g,line.removeFromRight(56).reduced(3,2),d?">":"<",sStackMove,2*i+d,false,dim);
            const bool heard=ses.cueing()==id&&id!=0;
            gridKey(g,line.removeFromRight(96).reduced(3,2),heard?"STOP":"CUE",sStopPick,i,heard,green);
            gridText(g,line,sn?sn->name:String("MISSING"),22,paper,-1);
            tile.removeFromTop(8);
            gridScope(g,tile.withHeight(std::min(tile.getHeight(),92.f)),kn.keysAt((size_t)i),sStackKey,i);
        }
        return;
    }
    auto info=r.removeFromTop(46);r.removeFromTop(8);
    gridPager(g,info.removeFromRight(330),deskPage,count,12);
    gridRead(g,info.removeFromLeft(70),String(count),24,-1);
    gridText(g,info,"TARGETS",18,dim,-1);
    const float rowHeight=r.getHeight()/12.f;
    for(int i=deskPage*12;i<std::min(count,deskPage*12+12);i++){
        auto line=r.removeFromTop(rowHeight).reduced(0,4);if(off(g,line))continue;
        gridPad(g,line,black);line.reduce(10,7);
        String label,loc;float amount=0;
        if(i<(int)kn.links.size()){
            const auto& link=kn.links[(size_t)i];const char* whatIs=nullptr;
            describe(link.ctl,loc,label,whatIs);amount=link.amount;
        }else{
            const auto& link=kn.cfg[(size_t)i-kn.links.size()];Engine::Target t;
            label=ses.cfgName(link);amount=link.amount;
            loc=!ses.cfgTarget(link,t)?"WAITING":t.kind==0?gs::title(t.lane):"CONFIG";
        }
        gridKey(g,line.removeFromRight(57).reduced(2,2),"X",i,1,false,red,hTieEd);
        gridKey(g,line.removeFromRight(88).reduced(2,2),"SHAPE",i,2,!ses.ties({3,ses.moduleIndex(),selKnob})[(size_t)i].shape.plain(),yellow,hTieEd);
        auto control=line.removeFromRight(300).reduced(4,2);auto num=control.removeFromRight(104);
        gridKey(g,num,(amount>0?"+":"")+String(juce::roundToInt(amount*100))+" %",i,0,false,amount>=0?ice:fire,hTieEd);
        hit(control,hTieEd,i,0);control.reduce(12,17);
        if(!recording&&vis(g,control)){
            g.setColour(gs::mid);g.fillRect(control);
            const float mid=control.getCentreX(),value=mid+control.getWidth()*.5f*juce::jlimit(-1.f,1.f,amount);
            g.setColour(amount>0?ice:fire);g.fillRect(R(std::min(mid,value),control.getY(),std::abs(mid-value),control.getHeight()));
            g.setColour(paper);g.fillRect(R(mid-1,control.getY()-4,2,control.getHeight()+8));
        }
        gridText(g,line.removeFromLeft(196),loc,18,dim,-1);gridText(g,line,label,22,paper,-1);
    }
}
// A macro's assignment opened: which stretch of the macro's travel it answers to, what it adds at either end, and the way between.
String Screen::shapeName(int i) const
{
    const auto& kn=ses.knobs[(size_t)selKnob];const int n=(int)kn.links.size();if(i<0||i>=kn.ties()||!Session::isMacro(selKnob))return {};
    return String(selKnob)+"/"+String(ses.bankUp[(size_t)selKnob])+"/"+String(ses.moduleIndex())+"/"+String(i)+"/"+(i<n?eng.control(kn.links[(size_t)i].ctl).id:ses.cfgName(kn.cfg[(size_t)(i-n)]));
}
// where a handle is: the macro's place across, what is added there up. (Points: each of them; else the start and the end.)
std::pair<float,float> Screen::shapeHandle(const MacroKnob::Link& t,int i) const
{
    const auto& s=t.shape;
    if(s.curve!=MacroShape::points)return i?std::pair<float,float>{s.in1,t.amount}:std::pair<float,float>{s.in0,s.from};
    return {s.in0+(s.in1-s.in0)*s.px[(size_t)i],s.from+(t.amount-s.from)*s.py[(size_t)i]};
}
void Screen::gridShape(G& g,R r)
{
    using namespace gs;
    const auto& kn=ses.knobs[(size_t)selKnob];
    const auto t=ses.ties({3,ses.moduleIndex(),selKnob})[(size_t)shapeAt];const auto& s=t.shape;
    if(collect)shapeArea=r;
    const auto pct=[](float v,bool sign){return (sign&&v>=.0005f?String("+"):String())+String(v*100,std::abs(v*1000-std::round(v*100)*10)<.5f?0:1)+" %";};
    const int nl=(int)kn.links.size();const bool panel=shapeAt<nl;
    String loc,label;const char* whatIs=nullptr;
    if(panel)describe(kn.links[(size_t)shapeAt].ctl,loc,label,whatIs);else label=ses.cfgName(kn.cfg[(size_t)(shapeAt-nl)]);
    auto top=r.removeFromTop(50);gridKey(g,top.removeFromLeft(104).reduced(3,3),"BACK",0,3,false,paper,hTieEd);top.removeFromLeft(10);
    static const char* const ops[]={"RESET","COPY","PASTE","UNDO","REDO"};
    for(int i=4;i>=0;--i){const bool can=i==0?!s.plain():i==1||(i==2?shapeHas:i==3?!shapeUndo.empty():!shapeRedo.empty());gridKey(g,top.removeFromRight(84).reduced(3,3),ops[i],i,8,false,can?i==0?red:paper:line,hTieEd);}
    gridText(g,top,loc.isEmpty()?label:loc+"   "+label,20,paper,-1);
    r.removeFromTop(8);
    auto curves=r.removeFromTop(48);static const char* const cn[]={"LINEAR","SLOW START","SLOW END","SMOOTH","POINTS"};
    for(int i=0;i<MacroShape::kCurves;++i)gridKey(g,curves.withWidth(curves.getWidth()/5).translated(i*curves.getWidth()/5,0).reduced(3,3),cn[i],i,4,s.curve==i,yellow,hTieEd);
    r.removeFromTop(8);
    auto low=r.removeFromBottom(54);r.removeFromBottom(8);auto nums=r.removeFromBottom(84);r.removeFromBottom(8);
    // the numbers: each is dragged up or down
    const bool pts=s.curve==MacroShape::points;const int count=pts?s.count:0;if(shapePoint>=count)shapePoint=-1;
    const bool picked=shapePoint>=0;const int n=pts?6:4;
    const char* const names[]={"FADER FROM","FADER TO","ADDS AT START","ADDS AT END","POINT ACROSS","POINT UP"};
    const float nv[]={s.in0,s.in1,s.from,t.amount,picked?s.px[(size_t)shapePoint]:0,picked?s.py[(size_t)shapePoint]:0};
    for(int i=0;i<n;++i){
        auto q=nums.withWidth(nums.getWidth()/n).translated(i*nums.getWidth()/n,0).reduced(3,0);gridText(g,q.removeFromTop(26),names[i],16,dim);
        gridKey(g,q.reduced(0,3),i>3&&!picked?String("-"):pct(nv[i],i==2||i==3),i,5,false,i>3?picked?yellow:line:i<2?paper:nv[i]<0?fire:ice,i>3&&!picked?0:hTieEd);
    }
    // the picture of it: the fader's travel across, what is added up and down
    if(collect)shapeGraph=r;
    gridPad(g,r,black);hit(r,hTieEd,0,7);
    const auto in=r.reduced(16,14);
    const auto at=[&](float v,float y){return juce::Point<float>(in.getX()+in.getWidth()*v,in.getCentreY()-in.getHeight()*.5f*y);};
    if(!recording&&vis(g,r)){
        g.setColour(mid);for(int i=0;i<=4;++i)g.fillRect(R(at(i*.25f,0).x-.5f,in.getY(),1,in.getHeight()));
        for(int i=-2;i<=2;++i)g.fillRect(R(in.getX(),at(0,i*.5f).y-.5f,in.getWidth(),i?1.f:2.f));
        juce::Path p;for(int i=0;i<=200;++i){const auto q=at(i/200.f,s.push(t.amount,i/200.f));if(i)p.lineTo(q);else p.startNewSubPath(q);}
        g.setColour(slots[ses.bankUp[(size_t)selKnob]]);g.strokePath(p,juce::PathStrokeType(3.f,juce::PathStrokeType::curved));
        const float v=eng.target(cx::kSnap+selKnob);const auto now=at(v,s.push(t.amount,v));
        g.setColour(paper.withAlpha(.35f));g.fillRect(R(now.x-.75f,in.getY(),1.5f,in.getHeight()));g.setColour(paper);g.fillEllipse(now.x-5,now.y-5,10,10);
    }
    for(int i=0;i<(pts?count:2);++i){
        const auto h=shapeHandle(t,i);const auto c=at(h.first,h.second);const R q(c.x-9,c.y-9,18,18);
        if(!recording&&vis(g,q)){g.setColour(black);g.fillEllipse(q);g.setColour(pts&&i==shapePoint?yellow:paper);g.drawEllipse(q.reduced(3),3);}
        hit(q.expanded(7),hTieEd,i,6);
    }
    if(pts&&picked&&shapePoint>0&&shapePoint<count-1)gridKey(g,R(r.getRight()-150,r.getY()+8,142,38),"TAKE POINT OUT",5,8,false,red,hTieEd);
    // what it is doing now
    if(!recording){
        const float v=eng.target(cx::kSnap+selKnob),adds=kn.depth*s.push(t.amount,v);if(collect)shapeShown=v;
        String is;
        if(panel){const int c=kn.links[(size_t)shapeAt].ctl;is=eng.valueText(c);is=is.containsOnly("0123456789")?pct(eng.target(c),false):is+"   ("+pct(eng.target(c),false)+")";}
        else{const auto& c=kn.cfg[(size_t)(shapeAt-nl)];Engine::Target at2;if(!ses.cfgTarget(c,at2))is="WAITING";else is=pct(c.kind==MacroKnob::kStepVel?ses.stepVelPlayed(at2.lane,c.slot):juce::jlimit(0.f,1.f,eng.cfgGet(at2,c.id)+eng.cfgPush(at2,c.id)),false);}
        const float w=low.getWidth()/3;
        gridText(g,low.removeFromLeft(w),"FADER   "+pct(v,false),20,dim,-1);gridText(g,low.removeFromLeft(w),"ADDS   "+pct(adds,true),20,adds<0?fire:ice,0);gridText(g,low,"NOW   "+is,20,paper,1);
    }
}
void Screen::shapeWatch()
{
    if(desk!=dRack||rackTab!=4||!Session::isMacro(selKnob))return;
    if(const float v=eng.target(cx::kSnap+selKnob);v!=shapeShown){shapeShown=v;dirty(shapeArea);}
}
void Screen::shapeAction(int a,int b)
{
    const Session::PileAt pile{3,ses.moduleIndex(),selKnob};
    if(b==2){shapeAt=a;shapePoint=-1;shapeOf=shapeName(a);shapeUndo.clear();shapeRedo.clear();rackTab=4;pageStale=true;repaint();return;}
    if(b==3){rackTab=0;shapeAt=-1;pageStale=true;repaint();return;}
    const auto ties=ses.ties(pile);if(shapeAt<0||shapeAt>=(int)ties.size()||shapeOf!=shapeName(shapeAt))return;
    const auto was=ties[(size_t)shapeAt];auto t=was;auto& s=t.shape;
    const auto put=[&](const MacroKnob::Link& to){if(!ses.tieShape(pile,shapeAt,to.shape,to.amount)){if(ses.learning==selKnob)gridNotice("KEEP OR DROP WHAT IS BEING TAUGHT FIRST");return false;}return true;};
    const auto points=[&]{       // (as it is, in five points)
        if(s.curve==MacroShape::points)return;
        MacroShape way=s;way.in0=0;way.in1=1;s.count=5;for(int i=0;i<5;++i){s.px[(size_t)i]=i*.25f;s.py[(size_t)i]=way.way(i*.25f);}s.curve=MacroShape::points;
    };
    if(b==4){if(a==MacroShape::points)points();else{s.curve=(juce::uint8)a;s.count=0;}shapePoint=-1;}
    else if(b==5||b==6){       // (a number, or a handle, taken hold of: it is dragged)
        if(b==6&&s.curve==MacroShape::points)shapePoint=a;
        shapeUndo.push_back(was);shapeRedo.clear();if(shapeUndo.size()>64)shapeUndo.erase(shapeUndo.begin());repaint();return;
    }
    else if(b==7){
        // a press on the picture: a point there, if it is made of points
        if(s.curve!=MacroShape::points||s.count>=MacroShape::kPointsMost)return;
        const auto in=shapeGraph.reduced(16,14);const float x=juce::jlimit(0.f,1.f,((drag.start.x-in.getX())/in.getWidth()-s.in0)/std::max(.001f,s.in1-s.in0)),y=(in.getCentreY()-drag.start.y)/(in.getHeight()*.5f),span=t.amount-s.from;
        int at=1;while(at<s.count-1&&s.px[(size_t)at]<x)++at;
        if(x-s.px[(size_t)at-1]<.01f||s.px[(size_t)at]-x<.01f)return;
        for(int i=s.count;i>at;--i){s.px[(size_t)i]=s.px[(size_t)i-1];s.py[(size_t)i]=s.py[(size_t)i-1];}
        s.px[(size_t)at]=x;s.py[(size_t)at]=std::abs(span)<1e-4f?.5f:juce::jlimit(0.f,1.f,(y-s.from)/span);++s.count;shapePoint=at;
    }
    else if(b==8)switch(a){
        case 0:s={};if(std::abs(t.amount)<.01f)t.amount=was.shape.from<0?-.01f:.01f;shapePoint=-1;break;
        case 1:shapeCopied=was;shapeHas=true;gridNotice("SHAPE COPIED");repaint();return;
        case 2:if(!shapeHas)return;t.shape=shapeCopied.shape;t.amount=shapeCopied.amount;shapePoint=-1;break;
        case 3:case 4:{auto& from=a==3?shapeUndo:shapeRedo;auto& to=a==3?shapeRedo:shapeUndo;if(from.empty())return;const auto back=from.back();if(put(back)){from.pop_back();to.push_back(was);}shapePoint=-1;repaint();return;}
        case 5:if(shapePoint<1||shapePoint>=s.count-1)return;for(int i=shapePoint;i<s.count-1;++i){s.px[(size_t)i]=s.px[(size_t)i+1];s.py[(size_t)i]=s.py[(size_t)i+1];}--s.count;shapePoint=-1;break;
        default:return;
    }
    if(put(t)){shapeUndo.push_back(was);shapeRedo.clear();}
    repaint();
}
void Screen::shapeDrag(float dx,float dy,bool fine)
{
    if((drag.b!=5&&drag.b!=6)||shapeUndo.empty()||shapeOf!=shapeName(shapeAt))return;
    auto t=shapeUndo.back();auto& s=t.shape;const auto in=shapeGraph.reduced(16,14);const float k=fine?.2f:1.f;
    const auto hold=[](float v,float lo,float hi){return juce::jlimit(lo,std::max(lo,hi),std::round(v*1000)/1000);};
    const auto point=[&](int i,float x,float y){
        if(i<0||i>=s.count)return;
        s.px[(size_t)i]=i==0?0.f:i==s.count-1?1.f:hold(x,s.px[(size_t)i-1]+.01f,s.px[(size_t)i+1]-.01f);s.py[(size_t)i]=hold(y,0,1);
    };
    const int a=drag.a;
    if(drag.b==5){
        const float d=k*dy/300;
        if(a==0)s.in0=hold(s.in0+d,0,s.in1-.01f);else if(a==1)s.in1=hold(s.in1+d,s.in0+.01f,1);else if(a==2)s.from=hold(s.from+2*d,-1,1);else if(a==3)t.amount=hold(t.amount+2*d,-1,1);
        else if(shapePoint>=0&&shapePoint<s.count)point(shapePoint,s.px[(size_t)shapePoint]+(a==4?d:0),s.py[(size_t)shapePoint]+(a==5?d:0));
    }else{
        const float x=k*dx/std::max(1.f,in.getWidth()),y=k*dy/std::max(1.f,in.getHeight()*.5f);
        if(s.curve==MacroShape::points){const float span=t.amount-s.from;if(a<s.count)point(a,s.px[(size_t)a]+x/std::max(.001f,s.in1-s.in0),s.py[(size_t)a]+(std::abs(span)<1e-4f?0:y/span));}
        else if(a==0){s.in0=hold(s.in0+x,0,s.in1-.01f);s.from=hold(s.from+y,-1,1);}
        else{s.in1=hold(s.in1+x,s.in0+.01f,1);t.amount=hold(t.amount+y,-1,1);}
    }
    drag.moved=true;if(ses.tieShape({3,ses.moduleIndex(),selKnob},shapeAt,t.shape,t.amount))repaint();
}
// A stack knob's turn: OFF at the left end, its stops evenly along it (the last at the right end), and where it stands.
// While it travels, the part it goes between and what is left of it.
String Screen::travelSays() const
{
    if(!Session::isStack(selKnob))return {};
    const auto& t=ses.knobs[(size_t)selKnob].travel;const int st=ses.travelState(selKnob);
    if(!t.set)return "NO TRAVEL";
    const int own=ses.travelOwn(selKnob);
    if(own==TravelRun::manual)return "MANUAL";
    if(own==TravelRun::returning){const double l=ses.travelLeft(selKnob);return "RETURNING   "+(t.bars?String(l,l<100?1:0)+" BARS":travelTime(l));}
    if(st==TravelRun::done)return "THERE";
    if(st==TravelRun::taken)return "YOURS";
    if(st!=TravelRun::going)return t.on?"STARTS WITH RUN":"WAITING";
    const double left=ses.travelLeft(selKnob);
    return (eng.isRunning()?"":"HELD   ")+(t.bars?String(left,left<100?1:0)+" BARS LEFT":travelTime(left)+" LEFT");
}
String Screen::travelTime(double s)
{
    const int n=juce::roundToInt(s);
    return n>=3600?String(n/3600)+":"+String(n/60%60).paddedLeft('0',2)+":"+String(n%60).paddedLeft('0',2):String(n/60)+":"+String(n%60).paddedLeft('0',2);
}
void Screen::gridRibbon(G& g,R travel)
{
    using namespace gs;
    if(collect)travelRect=travel;
    if(recording||!vis(g,travel))return;
    const auto& kn=ses.knobs[(size_t)selKnob];const int count=(int)kn.snaps.size();
    g.setColour(black);g.fillRoundedRectangle(travel,6);g.setColour(gs::line);g.drawRoundedRectangle(travel,6,1);
    auto in=travel.reduced(26,0);
    if(rackTab==3){
        auto says=in.removeFromRight(250);in.removeFromRight(26);
        gridText(g,says,travelSays(),20,ses.travels(selKnob)?green:dim,1);
        if(kn.travel.set){
            const float a=(float)(kn.travel.from<0?ses.stackAt(selKnob):kn.travel.from),b=(float)kn.travel.to;
            g.setColour(green.withAlpha(.28f));g.fillRect(R(in.getX()+in.getWidth()*std::min(a,b),in.getY()+4,std::max(2.f,in.getWidth()*std::abs(b-a)),24));
        }
    }
    for(int i=0;i<=count;i++){
        const float x=in.getX()+in.getWidth()*i/(float)std::max(1,count);
        g.setColour(i?yellow.withAlpha(.85f):dim);g.fillRect(R(x-1.5f,in.getY()+8,3,20));
        gridText(g,R(x-24,in.getY()+30,48,22),i?two(i):String("OFF"),15,dim);
    }
    if(ses.knobLive(selKnob)){
        const float v=juce::jlimit(0.f,1.f,eng.shown(cx::kSnap+selKnob)),x=in.getX()+in.getWidth()*v;
        g.setColour(paper);g.fillRoundedRectangle(R(x-4,travel.getY()+3,8,travel.getHeight()-6),3);
    }
}
// TRAVEL. The chosen stack knob turned by itself: where to, over how long, which way, and what a hand on it means; what
// goes between two snapshots besides their sound and their velocities; and which of the rig this stack reaches.
void Screen::gridTravel(G& g,R r)
{
    using namespace gs;
    const auto& kn=ses.knobs[(size_t)selKnob];const auto& t=kn.travel;
    const int count=(int)kn.snaps.size();
    gridRibbon(g,r.removeFromTop(58));r.removeFromTop(8);
    const float h=std::min(62.f,r.getHeight()/14.f);
    auto row=[&](const String& name){auto q=r.removeFromTop(h).reduced(0,3);if(name.isNotEmpty())gridText(g,q.removeFromLeft(128),name,18,dim,-1);return q;};
    auto keys=[&](R q,std::initializer_list<const char*> names,int first,auto lit,Colour c){
        const float w=q.getWidth()/(float)names.size();int i=0;
        for(auto* n:names){gridKey(g,q.removeFromLeft(w).reduced(3,2),n,sTravel,first+i,lit(i),c);i++;}
    };
    {
        auto q=row({});const float w=q.getWidth()/4;const bool go=ses.travels(selKnob)||ses.travelOwn(selKnob)!=TravelRun::itself;
        gridKey(g,q.removeFromLeft(w).reduced(3,2),go?"STOP TRAVEL":"START TRAVEL",sTravel,0,go,green);
        gridKey(g,q.removeFromLeft(w).reduced(3,2),"START WITH RUN",sTravel,1,t.set&&t.on,green);
        gridKey(g,q.removeFromLeft(w).reduced(3,2),"ALL FOUR",sTravel,2,false,green);
        gridKey(g,q.reduced(3,2),"NO TRAVEL",sTravel,3,!t.set,red);
    }
    keys(row("WAY"),{"ONCE","BACK AND FORTH","LOOP","DRIFT"},10,[&](int i){return t.set&&t.mode==i;},yellow);
    keys(row("CURVE"),{"EVEN","SMOOTH","SLOW START","SLOW END"},20,[&](int i){return t.set&&t.curve==i;},yellow);
    auto places=[&](const String& name,int first,double at,bool stands){
        auto q=row(name);const int more=stands?2:1,shown=std::min(count,24);
        const float w=q.getWidth()/(float)(shown+1+more*2);
        if(stands)gridKey(g,q.removeFromLeft(w*2).reduced(3,2),"AS IT STANDS",sTravel,first+90,t.set&&at<0,ice);
        const double now=ses.stackAt(selKnob);bool onStop=false;
        for(int i=0;i<=shown;i++){
            const bool is=t.set&&at>=0&&std::abs(at-(count?i/(double)count:0.0))<1e-6;onStop=onStop||is;
            gridKey(g,q.removeFromLeft(w).reduced(2,2),i?two(i):String("OFF"),sTravel,first+i,is,ice);
        }
        gridKey(g,q.reduced(3,2),t.set&&at>=0&&!onStop?String(juce::roundToInt(at*1000)/10.0,1)+" %":"HERE   "+String(now*100,1)+" %",sTravel,first+91,t.set&&at>=0&&!onStop,ice);
    };
    places("FROM",200,t.from,true);
    places("TO",300,t.to,false);
    auto length=[&](const String& name,double v,int first,bool unit){
        auto q=row(name);const float w=q.getWidth()/7;
        gridKey(g,q.removeFromLeft(w).reduced(3,2),"/ 2",sTravel,first,false,paper);gridKey(g,q.removeFromLeft(w).reduced(3,2),"-",sTravel,first+1,false,paper);
        gridRead(g,q.removeFromLeft(w*2).reduced(3,2),t.bars?String(v,v==std::floor(v)?0:2)+(v==1?" BAR":" BARS"):travelTime(v),22,0);
        gridKey(g,q.removeFromLeft(w).reduced(3,2),"+",sTravel,first+2,false,paper);gridKey(g,q.removeFromLeft(w).reduced(3,2),"X 2",sTravel,first+3,false,paper);
        if(unit)gridKey(g,q.reduced(3,2),t.bars?"BARS":"TIME",sTravel,110,!t.bars,ice);
    };
    length("OVER",t.length,100,true);
    keys(row("YOUR HAND"),{"TAKES IT","MOVES IT","AND IT RETURNS"},30,[&](int i){return t.set&&t.hand==i;},yellow);
    keys(row("LET GO, IT"),{"REJOINS ITS TIME","GOES ON FROM HERE"},150,[&](int i){return t.set&&t.fromHere==(i==1);},yellow);
    if(t.hand==Travel::back||!t.fromHere)length("RETURNS IN",t.backOver,104,false);else row({});
    keys(row("ALSO BLENDS"),{"GATES (STOPS WITH N)","LOCKS (STOPS WITH N)"},120,[&](int i){return (kn.between>>i&1u)!=0;},fire);
    {
        auto q=row("REACHES");auto low=row(" ");
        keys(q,{"SOUND","FILTER","LEVEL","SENDS"},130,[&](int i){return (kn.reach>>i&1u)!=0;},ice);
        keys(low,{"EQ","EFFECTS","STEPS","INSTRUMENT"},134,[&](int i){return (kn.reach>>(i+4)&1u)!=0;},ice);
    }
    keys(row("ALL STACKS"),{"EACH TAKES OVER","ADDED TOGETHER"},140,[&](int i){return ses.stacksTogether==(i==1);},yellow);
}
void Screen::travelAction(int b)
{
    if(!Session::isStack(selKnob))return;
    const auto& kn=ses.knobs[(size_t)selKnob];auto t=kn.travel;
    const int count=std::max(1,(int)kn.snaps.size());
    // (a length: halved, doubled, or one step of its size)
    auto longer=[&](double& v,int k){
        if(k==0)v*=.5;else if(k==3)v*=2;
        else{const double d=k==1?-1:1,ref=v+(d<0?-1e-6:0),unit=t.bars?(ref<2?.25:ref<64?1:ref<512?4:ref<4096?16:64):(ref<60?1:ref<600?10:60);v=std::round(v/unit)*unit+d*unit;}
        v=juce::jlimit(t.least(),t.most(),v);
    };
    if(b==0){
        if(ses.travels(selKnob)||ses.travelOwn(selKnob)!=TravelRun::itself){ses.travelStop(selKnob);return;}
        if(!ses.knobLive(selKnob)){gridNotice("PUT SNAPSHOTS ON THIS STACK FIRST");return;}
        if(!t.set){t.set=true;t.on=false;ses.travelSet(selKnob,t);}
        ses.travelStart(selKnob);if(!eng.isRunning())gridNotice("IT TRAVELS WHILE THE MUSIC RUNS");return;
    }
    if(b==2){
        bool any=false;for(int i=0;i<4;i++)any=any||ses.travels(Session::kMacroKnobs+i)||ses.travelOwn(Session::kMacroKnobs+i)!=TravelRun::itself;
        for(int i=0;i<4;i++){const int k=Session::kMacroKnobs+i;if(any)ses.travelStop(k);else ses.travelStart(k);}
        return;
    }
    if(b==3){ses.travelSet(selKnob,Travel());return;}
    if(b==120||b==121){ses.stackBetween(selKnob,kn.between^(1u<<(b-120)));return;}
    if(b>=130&&b<138){ses.stackReach(selKnob,kn.reach^(1u<<(b-130)));return;}
    if(b==140||b==141){ses.setStacksTogether(b==141);return;}
    if(!t.set){t.set=true;t.on=true;}
    if(b==1)t.on=!t.on||!kn.travel.set;
    else if(b>=10&&b<14){if(b==13&&t.mode==Travel::drift)t.seed=t.seed*1664525u+1013904223u;t.mode=b-10;}
    else if(b>=20&&b<24)t.curve=b-20;
    else if(b>=30&&b<33)t.hand=b-30;
    else if(b==150||b==151)t.fromHere=b==151;
    else if(b>=100&&b<104)longer(t.length,b-100);
    else if(b>=104&&b<108)longer(t.backOver,b-104);
    else if(b==110){
        // (the same length in the other unit, at the tempo now)
        const double bar=240.0/std::max(20.0,eng.tempo()),by=t.bars?bar:1/bar;t.bars=!t.bars;
        auto neat=[&](double v){return juce::jlimit(t.least(),t.most(),std::max(t.bars?.25:1.0,std::round(v)));};
        t.length=neat(t.length*by);t.backOver=neat(t.backOver*by);
    }
    else if(b>=200&&b<400){
        double& at=b<300?t.from:t.to;const int i=b%100;
        at=i==90?-1.0:i==91?ses.stackAt(selKnob):std::min(1.0,i/(double)count);
    }
    ses.travelSet(selKnob,t);
}
// ARRANGE. The arrangement as rows of bars, each part as long as it lasts, with its snapshot's picture and how much is
// going on in it; under it the part chosen; right, the organizer: a snapshot's + puts it after the chosen part.
void Screen::gridSong(G& g,R r)
{
    using namespace gs;
    gridOrganizer(g,r.removeFromRight(kOrgW),1);r.removeFromRight(12);
    const int n=(int)ses.arrangement.size(),playing=ses.arrPart();
    if(selPart>=n)selPart=n-1;
    auto low=r.removeFromBottom(372);r.removeFromBottom(12);
    if(!off(g,r)){
        gridPad(g,r,gs::base);r.reduce(18,16);
        auto head=r.removeFromTop(48);
        gridKey(g,head.removeFromRight(116).reduced(3,3),"RENAME",sRename,6,false,paper);
        gridRead(g,head.removeFromRight(330),String(ses.arrBars())+" BARS     "+String(juce::roundToInt(ses.arrSeconds()))+" S",22,1);
        head.removeFromRight(14);
        gridText(g,head.removeFromLeft(168),"ARRANGEMENT",18,dim,-1);
        gridText(g,head,ses.arrsName(),26,yellow,-1);nameAt(6,0,-1,ses.arrAtId,head);
        r.removeFromTop(10);
        auto bar=r.removeFromTop(52);
        gridPager(g,bar.removeFromRight(330).reduced(0,3),deskPage,std::max(1,ses.arrBars()),kArrRowBars*kArrRows);
        gridKey(g,bar.removeFromLeft(130).reduced(3,3),ses.arrPlaying()?"STOP":"PLAY",aArrPlay,0,ses.arrPlaying(),green,hAct);
        gridKey(g,bar.removeFromLeft(196).reduced(3,3),selPart>=0?"PLAY FROM "+two(selPart+1):String("PLAY FROM"),aArrHere,0,false,green,hAct);
        gridKey(g,bar.removeFromLeft(130).reduced(3,3),"FOLLOW",sFocusPart,0,followPart,green);
        gridKey(g,bar.removeFromLeft(130).reduced(3,3),"+ BREAK",aArrBreak,0,false,paper,hAct);
        gridKey(g,bar.removeFromLeft(140).reduced(3,3),"TO STACK",aArrStack,0,false,paper,hAct);
        gridKey(g,bar.removeFromLeft(110).reduced(3,3),"PRINT",aArrPrint,0,false,paper,hAct);
        r.removeFromTop(10);
        // the whole of it in one line, and where it is playing
        auto ruler=r.removeFromTop(30);r.removeFromTop(10);
        if(!recording&&vis(g,ruler.expanded(0,8))){g.setColour(black);g.fillRoundedRectangle(ruler,4);}
        ruler.reduce(4,4);
        if(collect)songTrack=ruler;
        const float unit=ruler.getWidth()/std::max(1,ses.arrBars());
        for(int i=0;i<n;i++){
            const float x=ruler.getX()+unit*ses.arrBarsBefore(i),w=unit*(ses.arrBarsBefore(i+1)-ses.arrBarsBefore(i));
            R piece(x,ruler.getY(),std::max(2.f,w),ruler.getHeight());
            if(!recording&&vis(g,piece)){
                g.setColour(playing==i?green:selPart==i?yellow:ses.arrangement[(size_t)i].isBreak()?gs::line:i%2==0?dim.withAlpha(.55f):dim.withAlpha(.3f));
                g.fillRect(piece.reduced(std::min(w*.15f,1.2f),0));
            }
            hit(piece.expanded(0,8),hStudio,sGoPart,i);
        }
        if(playing>=0){
            const float live=ruler.getX()+juce::jlimit(0.f,ruler.getWidth(),unit*(float)ses.arrPos()/4);
            if((collect&&(!recording||sheetAll))||songCursor<0)songCursor=live;
            if(!recording){g.setColour(paper);g.fillRect(R(songCursor-2,ruler.getY()-6,4,ruler.getHeight()+12));}
        }
        if(!n)gridText(g,r,"NO PARTS",22,dim);
        // the rows: so many bars across each, the parts on them as long as they last
        const float rowHeight=r.getHeight()/(float)kArrRows,per=r.getWidth()/(float)kArrRowBars;
        for(int j=0;j<kArrRows;j++){
            const int b0=(deskPage*kArrRows+j)*kArrRowBars,b1=b0+kArrRowBars;
            R line=r.removeFromTop(rowHeight).reduced(0,5);
            if(off(g,line))continue;
            if(!recording&&vis(g,line)){
                g.setColour(black.withAlpha(.6f));g.fillRoundedRectangle(line,5);
                for(int b=0;b<=kArrRowBars;b+=8){g.setColour(gs::line.withAlpha(b%16==0?.8f:.4f));g.fillRect(R(line.getX()+per*b-.5f,line.getY(),1,line.getHeight()));}
            }
            gridRead(g,R(line.getX()+6,line.getY()+2,80,18),String(b0+1),13,-1);
            for(int i=0;i<n;i++){
                const int s=ses.arrBarsBefore(i),e=ses.arrBarsBefore(i+1);
                if(e<=b0||s>=b1){if(!(e==s&&s>=b0&&s<b1))continue;}
                const auto& p=ses.arrangement[(size_t)i];
                const float x0=line.getX()+per*(std::max(s,b0)-b0),x1=line.getX()+per*(std::min(std::max(e,s),b1)-b0);
                R block=R(x0,line.getY(),std::max(12.f,x1-x0),line.getHeight()).reduced(2,4);
                const bool sel=selPart==i,now=playing==i;
                gridPad(g,block,sel?gs::mid:black);
                if((sel||now)&&!recording&&vis(g,block)){g.setColour(now?green:yellow);g.drawRoundedRectangle(block.reduced(1.5f),6,3);}
                hit(block,hStudio,sGoPart,i);
                if(block.getWidth()<44)continue;
                block.reduce(8,7);
                auto top=block.removeFromTop(26);
                gridText(g,top.removeFromLeft(40),two(i+1),20,now?green:sel?yellow:paper,-1);
                if(top.getWidth()>70)gridRead(g,top.removeFromRight(64),p.isBreak()?String():String(p.bars),15,1);
                const auto* sn=p.isBreak()?nullptr:ses.findSnap(p.snap);
                if(top.getWidth()>90)gridText(g,top,p.isBreak()?String("BREAK"):sn?sn->name:String("MISSING"),16,dim,-1);
                if(p.isBreak()||!sn)continue;
                auto under=block.removeFromBottom(22);
                if(i>0&&under.getWidth()>90)gridText(g,under,Session::morphName(p.morph),14,p.morph?yellow:dim,-1);
                block.removeFromTop(3);block.removeFromBottom(3);
                // how much is going on in it: a bar up its left edge
                auto energy=block.removeFromLeft(10);block.removeFromLeft(5);
                if(!recording&&vis(g,energy)){
                    g.setColour(gs::line.withAlpha(.5f));g.fillRoundedRectangle(energy,2);
                    if(sn->profile.has){g.setColour(fire);g.fillRoundedRectangle(energy.withTop(energy.getBottom()-std::max(3.f,energy.getHeight()*juce::jlimit(0.f,1.f,sn->profile.energy))),2);}
                }
                if(block.getWidth()>40)gridPattern(g,block,*sn,p.lanes,false);
            }
        }
    }
    // under the rows: the arrangements kept, and the part chosen
    auto kept=low.removeFromLeft(400);low.removeFromLeft(12);
    if(!off(g,kept)){gridPad(g,kept,gs::base);gridSaved(g,kept.reduced(18,16),true);}
    if(off(g,low))return;
    gridPad(g,low,gs::base);low.reduce(18,16);
    auto head=low.removeFromTop(48);
    if(selPart<0||selPart>=n){gridText(g,head,"PART",18,dim,-1);return;}
    const auto& p=ses.arrangement[(size_t)selPart];
    const auto* sn=p.isBreak()?nullptr:ses.findSnap(p.snap);
    gridText(g,head.removeFromLeft(124),"PART "+two(selPart+1),22,paper,-1);
    gridRead(g,head.removeFromRight(170),"BAR "+String(ses.arrBarsBefore(selPart)+1),22,1);
    gridText(g,head,p.isBreak()?String("BREAK"):sn?sn->name:String("MISSING"),26,yellow,-1);
    low.removeFromTop(8);
    auto fields=low.removeFromTop(78);
    {
        const float w=fields.getWidth()/5;
        auto field=[&](const String& name,const String& val,int kind,int arg){
            auto q=fields.removeFromLeft(w).reduced(4,0);
            gridText(g,q.removeFromTop(26),name,16,dim,-1);
            gridKey(g,q.reduced(0,2),val,selPart,arg,false,paper,kind);
        };
        field("LENGTH",p.isBreak()?Session::breakName(p.breakQ):String(p.bars)+" BARS",hArrBars,0);
        if(!p.isBreak()){
            if(selPart>0){
                field("ENTERS",Session::morphName(p.morph),hArrMorph,0);
                field("FILL",!p.fillQ?String("OFF"):Session::breakName(p.fillQ),hArrFill,0);
            }
            field("LEAD",String(p.transIn==0?"OFF":p.transIn==1?"ON":"FILE")+"   "+String(p.inDb)+" dB",hArrTrans,0);
            field("HIT",String(p.transHit==0?"OFF":p.transHit==1?"ON":"FILE")+"   "+String(p.hitDb)+" dB",hArrTrans,1);
        }
    }
    low.removeFromTop(10);
    auto take=low.removeFromTop(92);
    if(!p.isBreak()){
        gridText(g,take.removeFromLeft(92).withHeight(46),"TAKE",18,dim,-1);
        gridScope(g,take.withWidth(std::min(take.getWidth(),640.f)),p.lanes|(p.notes?Session::kNotesKey:0),hArrKey,selPart);
    }
    low.removeFromTop(10);
    auto keys=low.removeFromTop(54);
    {
        const float w=keys.getWidth()/7;
        const bool cue=!p.isBreak()&&ses.cueing()==p.snap&&p.snap!=0;
        if(!p.isBreak()){
            gridKey(g,keys.removeFromLeft(w).reduced(3,3),cue?"STOP":"CUE",selPart,0,cue,green,hArrPart);
            gridKey(g,keys.removeFromLeft(w).reduced(3,3),"EDIT PART",sEdit,aArrEdit,false,yellow);
            gridKey(g,keys.removeFromLeft(w).reduced(3,3),"COPY BEFORE",sEdit,aArrCopyBefore,false,yellow);
            gridKey(g,keys.removeFromLeft(w).reduced(3,3),"COPY AFTER",sEdit,aArrCopyAfter,false,yellow);
        }else keys.removeFromLeft(w*4);
        gridKey(g,keys.removeFromLeft(w).reduced(3,3),"EARLIER",aArrEarlier,0,false,paper,hAct);
        gridKey(g,keys.removeFromLeft(w).reduced(3,3),"LATER",aArrLater,0,false,paper,hAct);
        gridKey(g,keys.reduced(3,3),"TAKE OUT",aArrRemove,0,false,red,hAct);
    }
}
// LIBRARY. Left, which snapshots are shown: when they were taken, where they are used, where they fall on the map of
// energy by brightness. Middle, the organizer. Right, the snapshot chosen: its picture, its sound in seven measures,
// where it is used, and what can be done with it.
void Screen::gridBrowser(G& g,R r)
{
    using namespace gs;
    auto show=r.removeFromLeft(430);r.removeFromLeft(12);
    auto detail=r.removeFromRight(640);r.removeFromRight(12);
    gridOrganizer(g,r,2);
    if(!off(g,show)){
        gridPad(g,show,gs::base);show.reduce(18,16);
        gridText(g,show.removeFromTop(44),"SHOW",26,paper,-1);
        show.removeFromTop(14);
        gridText(g,show.removeFromTop(30),"TAKEN",18,dim,-1);
        auto row=show.removeFromTop(50);
        {
            static const char* const names[]={"ANY TIME","TODAY","THIS WEEK"};
            const float w=row.getWidth()/3;
            for(int i=0;i<3;i++)gridKey(g,row.removeFromLeft(w).reduced(3,2),names[i],sLibTaken,i,libTaken==i,yellow);
        }
        show.removeFromTop(18);
        gridText(g,show.removeFromTop(30),"USED",18,dim,-1);
        {
            static const char* const names[]={"ANYWHERE","STACK","ARRANGEMENT","NOWHERE YET"};
            auto grid=show.removeFromTop(100);
            for(int i=0;i<4;i++)gridKey(g,R(grid.getX()+grid.getWidth()/2*(i%2),grid.getY()+50*(i/2),grid.getWidth()/2,50).reduced(3,2),names[i],sLibUsed,i,libUsed==i,yellow);
        }
        show.removeFromTop(18);
        auto mapHead=show.removeFromTop(30);
        gridKey(g,mapHead.removeFromRight(110).reduced(0,0),"CLEAR",sLibCell,-1,false,dim);
        gridText(g,mapHead,"MAP",18,dim,-1);
        show.removeFromTop(10);
        // the map: energy up, brightness across; each square says how many it holds
        auto map=show.removeFromTop(std::min(show.getHeight()-40,394.f));
        auto side=map.removeFromLeft(64);
        const float cw=map.getWidth()/4,ch=map.getHeight()/4;
        gridText(g,side.withHeight(ch),"PEAK",14,dim,-1);
        gridText(g,side.withTop(side.getBottom()-ch),"CALM",14,dim,-1);
        for(int e=0;e<4;e++)for(int b=0;b<4;b++){
            const int count=(int)ses.mapCell(e,b).size(),cell=e*4+b;
            R q(map.getX()+cw*b,map.getY()+ch*(3-e),cw,ch);
            gridKey(g,q.reduced(3,3),count?String(count):String(),sLibCell,cell,libCell==cell,count?yellow:dim);
        }
        auto under=show.removeFromTop(30);under.removeFromLeft(64);
        gridText(g,under,"DARK",14,dim,-1);
        gridText(g,under,"BRIGHT",14,dim,1);
    }
    if(off(g,detail))return;
    gridPad(g,detail,gs::base);detail.reduce(18,16);
    const auto* sn=ses.findSnap(grChip);
    if(!sn){gridText(g,detail.removeFromTop(44),"SNAPSHOT",26,paper,-1);return;}
    auto head=detail.removeFromTop(48);
    gridKey(g,head.removeFromRight(116).reduced(3,3),"RENAME",sRename,1,false,paper);
    gridText(g,head,sn->name,26,yellow,-1);nameAt(1,grChip,-1,{},head);
    auto when=detail.removeFromTop(34);
    gridRead(g,when,sn->time.toMilliseconds()>0?sn->time.formatted("%d %b %Y     %H:%M").toUpperCase():String(),17,-1);
    detail.removeFromTop(8);
    gridPattern(g,detail.removeFromTop(318),*sn,grKeys,true);
    detail.removeFromTop(14);
    {
        static const char* const names[]={"ENERGY","BRIGHT","WEIGHT","DENSITY","TONE","MOVEMENT","WET"};
        const float vals[]={sn->profile.energy,sn->profile.bright,sn->profile.weight,sn->profile.density,sn->profile.tone,sn->profile.movement,sn->profile.wet};
        for(int i=0;i<7;i++){
            auto line=detail.removeFromTop(27);
            gridText(g,line.removeFromLeft(132),names[i],15,dim,-1);
            auto bar=line.reduced(0,8);
            if(!recording&&vis(g,bar)){
                g.setColour(black);g.fillRoundedRectangle(bar,3);
                if(sn->profile.has){g.setColour(i==0?fire:i==1?yellow:dim);g.fillRoundedRectangle(bar.withWidth(std::max(4.f,bar.getWidth()*juce::jlimit(0.f,1.f,vals[i]))),3);}
            }
        }
    }
    detail.removeFromTop(14);
    gridText(g,detail.removeFromTop(28),"USED",18,dim,-1);
    {
        const auto says=usedSays(grChip,3);
        auto used=detail.removeFromTop(84);
        if(says.isEmpty())gridText(g,used.removeFromTop(28),"NOWHERE YET",17,dim,-1);
        for(auto& s:says)gridText(g,used.removeFromTop(28),s,17,paper,-1);
    }
    auto keys=detail.removeFromBottom(3*60);
    const bool cue=ses.cueing()==grChip;
    auto pair=keys.removeFromTop(60);
    gridKey(g,pair.removeFromLeft(pair.getWidth()*.5f).reduced(3,4),cue?"STOP CUE":"CUE",sCue,-1,cue,green);
    gridKey(g,pair.reduced(3,4),"RECALL",sRecall,0,false,fire);
    pair=keys.removeFromTop(60);
    gridKey(g,pair.removeFromLeft(pair.getWidth()*.5f).reduced(3,4),"FAVORITE",sFav,ses.indexOf(grChip),ses.isFav(grChip),yellow);
    gridKey(g,pair.reduced(3,4),ses.isArchived(grChip)?"RESTORE":"ARCHIVE",sArchive,0,false,dim);
    pair=keys.removeFromTop(60);
    const bool stack=Session::isStack(selKnob);
    gridKey(g,pair.removeFromLeft(pair.getWidth()*.5f).reduced(3,4),stack?"+     STACK "+String(selKnob-Session::kMacroKnobs+1):String("+     STACK"),sStackAppend,1,false,stack?yellow:dim);
    if(!mini::on)gridKey(g,pair.reduced(3,4),selPart<0?String("+     ARRANGEMENT"):"+     AFTER PART "+two(selPart+1),sAdd,0,false,yellow);
}
