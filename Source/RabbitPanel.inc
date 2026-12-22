#include "RabbitActions.inc"
void Screen::rabbitInput(int key,int amount){
    const int pair=key/rabbit::Width,l=pair/kLanes,i=pair%kLanes,j=key%rabbit::Width;
    if(l<0||l>=kLanes||l==i||eng.rh[i].source.load()>=0)return;
    for(int k=0;k<kLanes;k++)if(eng.inputsOf(k).row[l].active()){
        gridNotice("REMOVE THIS LANE FROM OTHER RH INPUTS FIRST");return;
    }
    auto m=eng.inputsOf(l);
    if(m.row[i].v[j]==amount)return;
    m.row[i].v[j]=amount;
    if(m.first()<0){gridNotice("KEEP ONE AUDIO INPUT OR USE BYPASS");return;}
    eng.routeRh(l,m,eng.rh[l].source.load());
    ses.touch();repaint();
}
void Screen::rabbitPanel(G& g,R r,int l)
{
    using namespace gs;
    auto& c=eng.rh[l];int from=c.source.load();
    bool compact=studioMode==sPerform, frozen=c.frozen.load()!=nullptr,model=rhMode[l]==1;
    int pattern=c.pattern.load();
    gridPad(g,r,base);r.reduce(10,6);
    auto row=r.removeFromTop(39);
    auto task=[&](R area,int op,String name,bool on=false,Colour ink=gs::paper){
        gridKey(g,area.reduced(2,2),name,sRhTask,l*32+op,on,ink);
    };
    auto cell=[](R a,int i,int n){float w=a.getWidth()/n;return a.withWidth(w).translated(i*w,0);};
    if(compact)task(row.removeFromRight(72),14,"LANE");
    gridKey(g,row.removeFromRight(80).reduced(2),"BYPASS",sRhOff,l,from<0,dim);
    gridText(g,row,"RH "+two(laneNumber(l))+(frozen?"  /  FROZEN":"  /  LIVE"),21,ice,-1);
    row=r.removeFromTop(35);
    gridKey(g,row.removeFromRight(98).reduced(2),"SEQ GATE",sRhGate,l,c.gate.load(),green);
    const auto inputs=eng.inputsOf(l);
    gridKey(g,row.removeFromLeft(79).reduced(2),rhInputs[l]?"PAD":"INPUT",sRhInputs,l,rhInputs[l],ice);
    bool canFuse=!frozen&&pattern!=5&&!rhInputs[l];
    if(canFuse)task(row.removeFromRight(73),20,"FUSE",rhFuse[l],yellow);
    gridText(g,row,from<0?String("AUDIO"):String(inputs.count())+" IN",16,dim);
    if(rhInputs[l]){
        // Same bounds in Perform and in the expanded editor. No change to
        // either pad's coordinates or its gesture handling.
        const float label=compact?76.f:200.f;
        auto head=r.removeFromTop(57);
        gridText(g,head.removeFromLeft(label),"LANE",18,dim,-1);
        const char* titles[]={"AUDIO","RHYTH","PITCH","SHAPE","TONE","TAP"};
        Colour inks[]={ice,fire,yellow,green,ice,paper};
        for(int j=0;j<rabbit::Width;j++)gridText(g,cell(head,j,rabbit::Width),titles[j],compact?13:21,inks[j]);
        const float h=(r.getHeight()-107)/kLanes;
        for(int n=0;n<kLanes;n++){
            int src=laneAtNumber(n+1);
            auto lineArea=r.removeFromTop(h);
            bool ok=src!=l&&eng.rh[src].source.load()<0;
            auto& in=inputs.row[src];
            auto titleArea=lineArea.removeFromLeft(label);
            gridText(g,titleArea,two(n+1)+" "+String(lanes()[src].name).substring(0,5),compact?17:21,!ok?line:in.active()?paper:dim,-1);
            if(!ok){gridText(g,lineArea,src==l?"SELF":"RH",16,line);continue;}
            for(int j=0;j<rabbit::Width;j++){
                int value=in.v[j];
                auto box=cell(lineArea,j,rabbit::Width).reduced(2,6);
                String name=j==rabbit::Pre?String(value?"PRE":"POST"):value?String(value):String("-");
                int id=(l*kLanes+src)*rabbit::Width+j;
                gridKey(g,box,name,sRhCell,id,value>0,inks[j]);
                if(j!=rabbit::Pre&&value&&!recording&&vis(g,box)){
                    g.setColour(black.withAlpha(.55f));
                    g.fillRect(box.reduced(4).withTrimmedTop(box.getHeight()-12).withWidth((box.getWidth()-8)*value*.01f));
                }
            }
        }
        gridText(g,r.removeFromTop(34),"TAP ON / OFF     DRAG FOR AMOUNT",16,paper);
        gridText(g,r.removeFromTop(31),"PRE / POST INSERTS    •    PRE FADER",15,dim);
        gridText(g,r,"RHYTH & PITCH USE NOTES",16,dim);
        return;
    }
    row=r.removeFromTop(38);
    gridKey(g,cell(row,0,2).reduced(2),"EVOLUTION",sRhTab,2*l,!model,ice);
    gridKey(g,cell(row,1,2).reduced(2),"MODEL MORPH",sRhTab,2*l+1,model,yellow);
    float side=std::min(r.getWidth()-48,compact?300.f:442.f);
    auto pad=r.removeFromTop(side+30).withSizeKeepingCentre(side,side);
    float x=c.val[model?2:6].load(),y=c.val[model?3:7].load();
    auto ink=model?yellow:ice;
    if(!recording&&vis(g,pad.expanded(20))){
        g.setColour(Colour(0xff0b101c));g.fillRoundedRectangle(pad.expanded(9),6);
        for(int i=0;i<=8;i++){
            float xx=pad.getX()+i*side/8;
            g.setColour(paper.withAlpha(.10f));g.drawVerticalLine(int(xx),pad.getY(),pad.getBottom());
            if(!model)gridText(g,R(xx-15,pad.getBottom()+2,30,18),i?two(i):String("IN"),13,dim);
        }
        if(model){
            for(int j=0;j<4;j++){
                auto a=cell(pad,j%2,2).reduced(6);
                gridText(g,j<2?a.removeFromTop(35):a.removeFromBottom(35),eng.rhNames[j],17,yellow,j%2?1:-1);
            }
        }else{
            const char* names[]={"AIR","BLOOM","DRIFT","ROLL","LOCK"};
            // (R7) five places in one order: red, orange, yellow, green, blue, as the steps' hues go (Wiley, Dec 13: ROYGBIV, in
            // order, wherever colour says where something is in a cycle). They were teal, blue, violet, orange, red.
            const Colour colors[]={Colour(0xffff3030),Colour(0xffff7a18),Colour(0xffffd400),Colour(0xff28d84a),Colour(0xff2f74ff)};
            float gap=side/4;
            for(int j=0;j<5;j++){
                float yy=pad.getY()+j*gap;
                gridText(g,R(pad.getX()-20,yy-10,60,20),names[j],14,colors[j]);
                for(int k=-4;k<=4;k++){
                    juce::Path path;
                    for(int a=0;a<=192;a++){
                        float u=float(a)/24,s=std::min(u,1.f),f=s*s*(3-2*s),q=std::sin(3.14159265f*u);
                        float v=2+(j-2)*f+(.145f+.025f*u)*q*(k*.25f+.51f*std::sin(u*3+j*1.62f)+.32f*std::sin(.96f*u+j*3)+.19f*std::sin(6*u+k*1.5f+j));
                        float xx=pad.getX()+u*side/8,vv=pad.getY()+std::clamp(v,0.f,4.f)*gap;
                        if(!a)path.startNewSubPath(xx,vv);else path.lineTo(xx,vv);
                    }
                    g.setColour(colors[j].withAlpha(k?.29f:.8f));g.strokePath(path,juce::PathStrokeType(k?.8f:1.45f));
                }
                for(int i=1;i<=8;i++){
                    float xx=pad.getX()+i*side/8;
                    if(auto* bank=c.frozen.load()){
                        int voice=1+5*(i-1)+j;
                        if(j<2 && c.val[8].load()>.5f)voice=41+2*(i-1)+j;
                        float radius=5+11*std::min(1.f,std::sqrt(std::max(0.f,bank->cov[58*voice]))*4);
                        g.setColour(colors[j].withAlpha(.23f));g.fillEllipse(xx-radius,yy-radius,radius*2,radius*2);
                    }
                    g.setColour(colors[j]);g.fillEllipse(xx-2,yy-2,4,4);g.drawEllipse(xx-4,yy-4,8,8,1);
                }
            }
        }
        float px=pad.getX()+x*side,py=pad.getY()+(model?1-y:y)*side;
        g.setColour(paper.withAlpha(.45f));g.drawVerticalLine(int(px),pad.getY(),pad.getBottom());
        g.drawHorizontalLine(int(py),pad.getX(),pad.getRight());
        g.setColour(black);g.fillEllipse(px-10,py-10,20,20);
        g.setColour(paper);g.drawEllipse(px-10,py-10,20,20,2);
        if(from>=0){
            float mx=pad.getX()+side*c.shown[model?2:6].load(),my=c.shown[model?3:7].load();
            float cy=pad.getY()+side*(model?1-my:my);
            g.saveState();g.reduceClipRegion(pad.expanded(9).toNearestInt());
            int head=int(c.phase.load()*64)&63;
            for(int i=0;i<64;i++){
                float a=6.2831853f*(i/64.f-.25f);
                float radius=16+std::min(28.f,52*c.scope[i].load());
                g.setColour(ink.withAlpha(i==head?1.f:.45f));
                g.drawLine(mx+14*std::cos(a),cy+14*std::sin(a),mx+radius*std::cos(a),cy+radius*std::sin(a),i==head?3.f:1.2f);
            }
            g.restoreState();
            g.setColour(ink);g.fillEllipse(mx-4,cy-4,8,8);
        }
    }
    hit(pad,hStudio,sRhPad,l*16+(model?2:6));
    row=r.removeFromTop(32);
    if(!recording && vis(g,row)){
        if(canFuse&&rhFuse[l]&&c.shown[10].load()>0&&from>=0){
            for(auto& packed:c.partial){
                uint32_t p=packed.load(std::memory_order_relaxed);
                if(!(p>>16)||!(p&65535))continue;
                float pos=std::clamp(std::log2((p&65535)/32.f)/9.f,0.f,1.f);
                float h=std::min(28.f,28.f*std::sqrt((p>>16)/5000.f));
                g.setColour(ink);
                g.fillRect(row.getX()+pos*(row.getWidth()-3),row.getBottom()-h,3.f,h);
            }
        }else for(int j=0;j<64;j++){
            float h=std::min(28.f,90*c.scope[j].load());
            g.setColour(j<int(c.phase.load()*64)?ice:dim);
            g.fillRect(cell(row,j,64).reduced(1,0).withSizeKeepingCentre(row.getWidth()/64-2,h));
        }
    }
    auto buttons=[&](std::initializer_list<std::pair<int,const char*>> keys){
        auto a=r.removeFromTop(37);int i=0;
        for(auto key:keys)task(cell(a,i++,int(keys.size())),key.first,key.second,key.first==2&&c.tour.load());
    };
    buttons({{0,"ORIGIN"},{1,"EVOLVE"},{2,"AUTO 16"},{13,"BACK"}});
    auto slider=[&](int j,String title){
        auto a=r.removeFromTop(j>=10?26:33).reduced(2,3);
        float v=c.val[j].load();
        auto label=a.removeFromLeft(98);
        gridText(g,label,gridName(title,label.getWidth(),16,false),16,paper,-1);
        gridText(g,a.removeFromRight(40),String(juce::roundToInt(100*v)),15,ink,1);
        gridPad(g,a,line);
        if(!recording&&vis(g,a)){
            g.setColour(ink);g.fillRoundedRectangle(a.withWidth(v*a.getWidth()),3);
            if(from>=0){g.setColour(paper);g.fillRect(a.withWidth(2).translated(a.getWidth()*c.shown[j].load(),0));}
        }
        hit(a,hStudio,sRhPad,l*16+j);
    };
    gridText(g,r.removeFromTop(21),"ORIG            CLOUD            RET",15,dim);
    slider(0,"CONTINUITY");
    if(frozen)slider(8,"SUSTAIN");else gridText(g,r.removeFromTop(33),"FREEZE FOR SUSTAIN",15,dim);
    slider(9,"MIX");slider(4,"GRAVITY");slider(5,"LEVEL");
    row=r.removeFromTop(37).reduced(2,2);
    const int gain=c.boost.load();
    gridText(g,row.removeFromLeft(67),"GAIN",16,paper,-1);
    gridKey(g,row.removeFromLeft(45).reduced(1),"-",sRhBoost,l*2,false,gain?paper:dim);
    gridText(g,row.removeFromLeft(74),String(gain?"+":"")+String(gain)+" dB",16,gain?yellow:paper);
    gridKey(g,row.removeFromLeft(45).reduced(1),"+",sRhBoost,l*2+1,false,gain<42?paper:dim);
    const float peak=eng.mixDb[l].load();
    gridText(g,row,peak<=-99.f?String("PK --"):"PK "+String(peak,1),16,peak>0?red:peak>-9?yellow:green,1);
    if(pattern==5)slider(1,"R4 VARIANT");
    row=r.removeFromTop(37);
    const char* rhythms[]={"BROKEN","HALF","DRIVE","3:4","MODEL","R4"};
    for(int i=0;i<6;i++)gridKey(g,cell(row,i,6).reduced(1),rhythms[i],sRhPattern,l*6+i,pattern==i,ice);
    buttons({{3,"LIVE"},{4,"FREEZE"},{5,"BRANCH"},{10,"IMPORT"}});
    row=r.removeFromTop(37);
    task(cell(row,0,5),15,"STORE",rhStore,yellow);
    for(int i=0;i<4;i++)task(cell(row,i+1,5),i+16,two(i+1),rhPins[l][i].from>=0,yellow);
    if(canFuse&&rhFuse[l]){
        row=r.removeFromTop(33);
        task(row.removeFromLeft(60),22,"<");
        task(row.removeFromRight(60),21,">");
        gridText(g,row,"PATH  "+two(c.path.load()+1),16,yellow);
        slider(10,"FUSE");slider(11,"SWAP");slider(12,"SPLAY");slider(13,"HOLD");slider(14,"NEXT");
        return;
    }
    row=r.removeFromTop(36);
    for(int i=0;i<4;i++)gridKey(g,cell(row,i,4).reduced(1),String::charToString(juce::juce_wchar('A'+i)),sRhCorner,i,rhCorner==i,yellow);
    gridText(g,r.removeFromTop(26),eng.rhNames[rhCorner],18,yellow);
    row=r.removeFromTop(38);
    task(cell(row,0,4),6,"TRAIN",false,green);
    task(cell(row,1,4),12,rhTiming==0?"AUTO BPM":rhTiming==1?"SF BPM":"FREE");
    gridKey(g,cell(row,2,4).reduced(2),"LOAD",sRhLoad,l*4+rhCorner,false,yellow);
    task(cell(row,3,4),11,"EXPORT");
    buttons({{7,"APPLY"},{8,"KEEP"},{9,"PASS"}});
    gridText(g,r.removeFromTop(30),rhStatus,16,ice);
}
void Screen::rabbitMove(juce::Point<float> p)
{
    int l=rhDrag/16,j=rhDrag%16;
    auto& c=eng.rh[l];
    c.val[j]=juce::jlimit(0.f,1.f,(p.x-rhArea.getX())/rhArea.getWidth());
    if(j==0)c.tour=false;
    if(j==2||j==6){
        float h=juce::jlimit(0.f,1.f,(p.y-rhArea.getY())/rhArea.getHeight());
        c.val[j+1]=j==2?1-h:h;
        if(j==2)c.pattern=4;
        if(j==6&&c.pattern.load()==5)c.pattern=0;
    }
    ses.touch();dirty(rhArea.expanded(24));
}
