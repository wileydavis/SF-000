// Grid R9. A lane's CONFIG on the expanded panel, drawn as the deck is. Wiley, Dec 22: "clean up the config panels so they
// have controls (knobs, menus, etc) that arent quite so small. It's a little hard to read. I like the current division
// with the tabs (setup, spource, etc.) but everything should be brought up the the level of quality and design to match
// the new ui and make it a little easier to work in." The pages, what is on them, where each control stands (eight
// across, four down: Engine::setupPage) and what a hand does to each are as they were; this is only how they are drawn:
// the deck's own knob, keys the deck's size, each name whole, each knob's value under it.

// One of a module's own controls in its cell: the control, its name under it, and under a knob what it stands at.
// kind and a, b: what a hand on it is (hSetup and the control's place in the page's list; hInsSetup, the insert and its).
void Screen::gridCfgCell(G& g,R body,const Engine::SetupParam& sp,int kind,int a,int b,Colour hue,const String& says)
{
    using namespace gs;
    if(off(g,body))return;
    const float cxm=body.getCentreX();
    const R ctl=body.withHeight(60),nameAt=R(body.getX()+3,body.getY()+59,body.getWidth()-6,20),valueAt=R(body.getX()+3,body.getY()+78,body.getWidth()-6,16);
    const int nc=sp.choices.size();
    const int at=nc>1?juce::jlimit(0,nc-1,(int)std::lround(sp.value*(float)(nc-1))):0;
    const float keyW=std::min(body.getWidth()-12.f,(float)sp.w*126.f);
    const R keyAt(cxm-keyW*.5f,body.getY()+8,keyW,44);
    bool knob=false;
    if(sp.kind==Kind::List&&sp.seg&&nc>1){
        // a row of choices: a key each, the chosen one lit
        const float w=(body.getWidth()-12)/(float)nc;
        for(int c=0;c<nc;c++)gridKey(g,R(body.getX()+6+w*c,body.getY()+8,w,44).reduced(2,0),sp.choices[c].toUpperCase(),a,kind==hSetup?c:b,c==at,hue,kind==hSetup?(int)hCfgSeg:kind);
    }else if(sp.kind==Kind::List){
        // a list: what it is set to; pressed, the list (two choices: pressed, the other)
        const bool menu=!(sp.w==1&&nc==2);
        gridKey(g,menu?R(body.getX()+6,body.getY()+8,body.getWidth()-12,44):keyAt,says.isNotEmpty()?says:sp.text.toUpperCase(),a,b,false,paper,kind);
        if(menu&&!recording&&vis(g,ctl)){
            juce::Path chev;const float tx=body.getRight()-27,ty=body.getY()+27;
            chev.startNewSubPath(tx,ty);chev.lineTo(tx+5,ty+5);chev.lineTo(tx+10,ty);
            g.setColour(dim);g.strokePath(chev,juce::PathStrokeType(2.f));
        }
    }else if(sp.kind==Kind::Toggle){
        const bool on=sp.value>.5f;
        gridKey(g,keyAt.withSizeKeepingCentre(std::min(keyW,92.f),44),on?"ON":"OFF",a,b,on,hue,kind);
    }else if(sp.kind==Kind::Hold){
        gridKey(g,keyAt.withSizeKeepingCentre(std::min(keyW,92.f),44),"HOLD",a,b,sp.value>.5f,yellow,kind);
    }else{
        knob=true;
        knobCtl=-1;knobLight=hue;
        jumboDial(g,R(cxm-40,body.getY()-2,80,82),sp.value,{},hue,false);
        hit(R(cxm-34,body.getY(),68,60),kind,a,b);
    }
    gridText(g,nameAt,gridName(sp.name,nameAt.getWidth(),17,false),17,paper);
    if(knob)gridRead(g,valueAt,sp.text.toUpperCase(),14);
}
// What the lane's module says of itself and of its file, and the file's keys: one line under the display.
void Screen::gridCfgStatus(G& g,R row,String status,bool takesFile,bool plain,bool chop,bool chopOn)
{
    using namespace gs;
    if(off(g,row))return;
    if(takesFile){
        gridKey(g,row.removeFromRight(112).reduced(3,2),"LOAD",aLoad,0,loadOpen,yellow,hAct);
        if(cfg.kind==0){
            if(plain)gridKey(g,row.removeFromRight(112).reduced(3,2),"PLAIN",aSamplePlain,0,false,paper,hAct);
            if(chop)gridKey(g,row.removeFromRight(112).reduced(3,2),"CHOP",aChop,0,chopOn,green,hAct);
            gridKey(g,row.removeFromRight(142).reduced(3,2),"RESAMPLE",aResample,0,false,paper,hAct);
            const bool on=takeLane==cfg.lane;
            gridKey(g,row.removeFromRight(126).reduced(3,2),"RECORD",aRecordIn,0,on,red,hAct);
        }
        row.removeFromRight(10);
    }
    status=status.toUpperCase();
    const float most=row.getWidth()-12;
    if(gridTw(17,status)>most){
        while(status.length()>4&&gridTw(17,status+" ...")>most)status=status.dropLastCharacters(1);
        status=status.trimEnd()+" ...";
    }
    gridText(g,row.reduced(6,0),status,17,dim,-1);
}
// A lane's page: its sections named, its graphs, and each control in the cell that is its own on every page that has it.
void Screen::gridLanePage(G& g,R area,int total)
{
    using namespace gs;
    using SP=Engine::SetupPage;
    if(off(g,area))return;
    const int page=cfgViewShown;
    const auto hueNow=hue(juce::jlimit(0,1,cfgSide));
    const float cw=area.getWidth()/(float)SP::kCols,rh=area.getHeight()/(float)SP::kRows,bh=24;
    auto cellR=[&](int row,int col,int w){return R(area.getX()+(float)col*cw,area.getY()+(float)row*rh,(float)w*cw,rh);};
    // the sections: a name, and a rule under it as wide as the cells it spans
    for(const auto& b:cfgPage.bands){
        if(b.page!=page)continue;
        bool any=false;
        for(int i=0;i<total&&!any;i++){const auto& sp=cfgParams[(size_t)i];any=!sp.away&&sp.page==page&&sp.row==b.row&&sp.col>=b.col&&sp.col<b.col+b.w;}
        for(const auto& gr:cfgPage.graphs)any=any||(gr.page==page&&gr.row==b.row&&gr.col>=b.col&&gr.col<b.col+b.w);
        if(!any)continue;
        const R br=cellR(b.row,b.col,b.w).withHeight(bh).reduced(6,0);
        if(!vis(g,br))continue;
        gridText(g,br.withTrimmedBottom(3),b.name,15,hueNow,-1);
        if(!recording){g.setColour(hueNow.withAlpha(.35f));g.fillRect(R(br.getX(),br.getBottom()-2,br.getWidth(),1));}
    }
    // the graphs: an envelope drawn, its points taken by the hand
    cfgGraphRects.assign(cfgPage.graphs.size(),R());
    for(size_t gi=0;gi<cfgPage.graphs.size();gi++){
        const auto& gr=cfgPage.graphs[gi];
        if(gr.page!=page)continue;
        const R cr=cellR(gr.row,gr.col,gr.w);
        const R well(cr.getX()+8,cr.getY()+bh+6,cr.getWidth()-16,rh-bh-14);
        cfgGraphRects[gi]=well;
        hit(well,hCfgGraph,(int)gi,0);
        if(!vis(g,well))continue;
        keepColour(well);
        if(recording){skin.window(g,well,juce::Colours::black);continue;}
        g.setColour(Colour(0xff0b0c0b));g.fillRoundedRectangle(well,5);
        g.setColour(gs::line);g.drawRoundedRectangle(well,5,1);
        const auto pts=graphPoints(gr.kind);
        const R in=well.reduced(10,10);
        auto place=[&](const GraphPoint& q){return juce::Point<float>(in.getX()+q.x*in.getWidth(),in.getBottom()-q.y*in.getHeight());};
        juce::Path path;
        for(size_t k=0;k<pts.size();k++){const auto q=place(pts[k]);if(k==0)path.startNewSubPath(q);else path.lineTo(q);}
        g.setColour(yellow);g.strokePath(path,juce::PathStrokeType(2.2f));
        for(const auto& q:pts)if(q.xParam>=0||q.yParam>=0){
            const auto c=place(q);
            g.setColour(drag.kind==hCfgGraph&&mouseIsDown?yellow:paper);g.fillEllipse(c.x-5,c.y-5,10,10);
        }
    }
    // what the lane's own knobs on the deck have: its cell kept, its name faint (Wiley, Dec 8: "knobs shouldn't be
    // duplicated in config and the main module")
    for(const auto& gh:cfgPage.ghosts){
        if(gh.grid/2!=page)continue;
        const int row=gh.cell/4,c=(gh.grid%2)*4+gh.cell%4;
        const R er=cellR(row,c,1).withTrimmedTop(bh);
        // (Mini-J: its bank has not room for every one of an instrument's own. Those it has not are here, as they were on the deck)
        if(mini::on&&gh.onMain&&cfg.kind==0){
            int ctl=-1;bool there=false;
            for(int k=0;k<kSoundKnobs;k++)if(const auto* id=eng.laneKnob(cfg.lane,k).param;id!=nullptr&&gh.id==id)ctl=cx::lane(cfg.lane,k);
            for(int e=0;e<hand::kCells;e++)there=there||ses.handCell(cfg.lane,e)==ctl;
            if(ctl>=0&&!there){gridDial(g,R(er.getCentreX()-40,er.getY()-2,80,82),ctl,eng.control(ctl).label,hueNow,0);continue;}
        }
        if(!vis(g,er)||recording)continue;
        gridText(g,R(er.getX()+3,er.getY()+18,er.getWidth()-6,20),gridName(gh.name,er.getWidth()-6,15,false),15,dim.withAlpha(.55f));
        gridText(g,R(er.getX()+3,er.getY()+38,er.getWidth()-6,18),"ON DECK",12,dim.withAlpha(.4f));
    }
    // the controls
    for(int i=0;i<total;i++){
        const auto& sp=cfgParams[(size_t)i];
        if(sp.page!=page||sp.inGraph||sp.away)continue;
        const R body=cellR(sp.row,sp.col,sp.w).withTrimmedTop(bh);
        const bool rabbit=cfg.kind==0&&sp.id=="model"&&juce::isPositiveAndBelow(cfg.lane,kLanes)&&eng.rh[cfg.lane].source.load()>=0;
        gridCfgCell(g,body,sp,hSetup,i,0,hueNow,rabbit?String("RABBIT HOLE"):String());
        if(mouseIsDown&&drag.kind==hSetup&&drag.a==i){tagParam=sp.id;tagAt=R(body.getCentreX()-28,body.getY()+2,56,56);}
    }
}
// An insert's own page, in the place of the lane's: what it has past its eight knobs, and its MOTION.
void Screen::gridInsertPage(G& g,R area,int sd,int slot)
{
    using namespace gs;
    if(off(g,area))return;
    const int l=ses.banks[(size_t)sd].target;
    if(!juce::isPositiveAndBelow(l,kLanes))return;
    const int t=eng.insertType(l,slot),tag=sd*4+slot;
    const auto hueNow=hue(sd);
    if(t<0)return;
    const auto ps=eng.setupParams({1,l,slot});
    std::vector<int> own,mot;
    for(int i=0;i<(int)ps.size();i++)(ps[(size_t)i].group.startsWith("MOTION")?mot:own).push_back(i);
    const float cw=area.getWidth()/8,rh=area.getHeight()/4,bh=24;
    auto band=[&](R br,const String& name){
        br=br.withHeight(bh).reduced(6,0);
        if(!vis(g,br))return;
        gridText(g,br.withTrimmedBottom(3),name,15,hueNow,-1);
        if(!recording){g.setColour(hueNow.withAlpha(.35f));g.fillRect(R(br.getX(),br.getBottom()-2,br.getWidth(),1));}
    };
    float y=area.getY();
    if(!own.empty()){
        band(R(area.getX(),y,std::min(8,(int)own.size())*cw,bh),"INS   0"+String(slot+1)+"     "+String(effects()[(size_t)t].name));
        for(size_t k=0;k<own.size();k++){
            if(k&&k%8==0)y+=rh;
            auto sp=ps[(size_t)own[k]];sp.w=1;sp.seg=false;
            gridCfgCell(g,R(area.getX()+cw*(float)(k%8),y+bh,cw,rh-bh),sp,hInsSetup,tag,own[k],hueNow,{});
        }
        y+=rh;
    }
    if(mot.size()>=12){
        // MOTION as the insert has it: two movers (a wave, its speed, what it moves, how far) and the envelope they share
        for(int m=0;m<2;m++){
            band(R(area.getX()+cw*4*m,y,cw*4,bh),"MOTION   "+String(m+1));
            for(int k=0;k<4;k++){
                auto sp=ps[(size_t)mot[(size_t)(m*4+k)]];sp.w=1;sp.seg=false;
                static const char* const names[4]={"WAVE","SPEED","TARGET","AMOUNT"};
                sp.name=names[k];
                if(k==3){const int pc=juce::roundToInt((sp.value*2.f-1.f)*100.f);sp.kind=Kind::Bipolar;sp.text=String(pc>0?"+":"")+String(pc)+" %";}
                gridCfgCell(g,R(area.getX()+cw*(float)(m*4+k),y+bh,cw,rh-bh),sp,hInsSetup,tag,mot[(size_t)(m*4+k)],hueNow,{});
            }
        }
        y+=rh;
        band(R(area.getX(),y,cw*4,bh),"ENVELOPE");
        static const char* const en[4]={"ATTACK","DECAY","SUSTAIN","RELEASE"};
        for(int k=0;k<4;k++){
            auto sp=ps[(size_t)mot[(size_t)(8+k)]];sp.w=1;sp.seg=false;sp.kind=Kind::Knob;sp.name=en[k];
            gridCfgCell(g,R(area.getX()+cw*(float)k,y+bh,cw,rh-bh),sp,hInsSetup,tag,mot[(size_t)(8+k)],hueNow,{});
        }
    }else if(!mot.empty()){
        band(R(area.getX(),y,std::min(8,(int)mot.size())*cw,bh),"MOTION");
        for(size_t k=0;k<mot.size()&&k<16;k++){
            if(k&&k%8==0)y+=rh;
            auto sp=ps[(size_t)mot[k]];sp.w=1;sp.seg=false;
            gridCfgCell(g,R(area.getX()+cw*(float)(k%8),y+bh,cw,rh-bh),sp,hInsSetup,tag,mot[k],hueNow,{});
        }
    }
}
// One of the lane's three inserts under its CONFIG: what it is (pressed, the list of what it can be), M and S, MORE
// (its own page, in the lane's page's place) and its eight knobs, which are the deck's kind.
void Screen::gridInsertCard(G& g,R r,int sd,int slot)
{
    using namespace gs;
    if(off(g,r))return;
    const int l=ses.banks[(size_t)sd].target;
    if(!juce::isPositiveAndBelow(l,kLanes))return;
    const int t=eng.insertType(l,slot);
    const auto c=hue(sd);
    hit(r,hDropFx,1,slot+8*(l+1));
    gridPlate(g,r,gs::base);
    auto inner=r.reduced(12,10),head=inner.removeFromTop(44);
    const int ctls[2]={cx::insMute(l,slot),cx::insSolo(l,slot)};
    for(int k=1;k>=0;--k){
        const R kr=head.removeFromRight(46).reduced(2,2);
        const bool on=eng.shown(ctls[k])>.5f;
        if(seen(g,kr))lastShown[(size_t)ctls[k]]=eng.shown(ctls[k]);
        gridKey(g,kr,k?"S":"M",ctls[k],0,on,k?yellow:red,hToggle);
    }
    gridKey(g,head.removeFromRight(84).reduced(2,2),"MORE",sInsPage,sd*4+slot,insPage[sd]==slot,c);
    gridKey(g,head.reduced(2,2),String(slot+1)+"     "+String(effects()[(size_t)t].name),slot,l+1,false,paper,hInsHead);
    inner.removeFromTop(8);
    const float cw=inner.getWidth()/4,rh=inner.getHeight()/2;
    for(int k=0;k<kCells;k++){
        const int ctl=cx::ins(l,slot,k);
        const auto& p=eng.control(ctl);
        if(!p.used)continue;
        const R cell(inner.getX()+cw*(float)(k%4),inner.getY()+rh*(float)(k/4),cw,rh);
        if(p.kind==Kind::Toggle||p.kind==Kind::Hold){
            const float v=shownOf(ctl);
            if(seen(g,cell))lastShown[(size_t)ctl]=v;
            gridKey(g,cell.withSizeKeepingCentre(std::min(cw-10,92.f),44).translated(0,-12),v>.5f?"ON":"OFF",ctl,0,v>.5f,p.kind==Kind::Hold?yellow:c,p.kind==Kind::Toggle?hToggle:hHold);
            gridText(g,R(cell.getX(),cell.getCentreY()+18,cw,20),gridName(p.label,cw-4,19,true),19,paper);
        }else gridDial(g,cell,ctl,p.label,c,0);
    }
}
