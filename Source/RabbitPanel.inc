// Design page. Opening the editor never changes routing.
void Screen::rabbitPanel(G& g,R r,int l)
{
    using namespace gs;
    auto& voice=eng.rh[l];
    int from=voice.source.load();
    gridPad(g,r,base);r.reduce(14,12);
    auto row=r.removeFromTop(46);
    gridText(g,row.removeFromLeft(192),"RABBIT HOLE",26,ice,-1);
    gridKey(g,row.removeFromRight(110),"BYPASS",sRhOff,l,from<0,dim);
    gridText(g,row,from<0?String("PICK INPUT"):"IN   "+two(laneNumber(from)),21,paper);
    row=r.removeFromTop(42);
    gridText(g,row.removeFromLeft(260),"SOURCE    /    PRE FADER",18,dim,-1);
    gridKey(g,row.reduced(4,3),"SEQ GATE",sRhGate,l,voice.gate.load(),green);
    row=r.removeFromTop(50);
    for(int i=0;i<kLanes;i++){
        int src=laneAtNumber(i+1);
        bool ok=src!=l && eng.rh[src].source.load()<0;
        auto cell=row.withWidth(row.getWidth()/kLanes).translated(i*row.getWidth()/kLanes,0).reduced(2,1);
        if(ok)gridKey(g,cell,two(i+1),sRhSource,l*kLanes+src,src==from,ice);
        else gridText(g,cell,"-",19,line);
    }
    r.removeFromTop(16);
    row=r.removeFromTop(44);
    int mode=rhMode[l];
    for(int i=0;i<2;i++)gridKey(g,row.withWidth(row.getWidth()*.5f).translated(i*row.getWidth()*.5f,0).reduced(2,0),
        i?"MODEL MORPH":"PASSAGE",sRhTab,2*l+i,i==mode,i?yellow:ice);
    float side=std::min(r.getWidth()-12,640.f);
    auto pad=r.removeFromTop(side+32).withSizeKeepingCentre(side,side);
    float x=voice.val[mode*2].load(),y=voice.val[mode*2+1].load();
    auto ink=mode?yellow:ice;
    if(!recording && vis(g,pad)){
        g.setColour(black);g.fillRoundedRectangle(pad,8);
        for(int i=1;i<16;i++){
            g.setColour(ink.withAlpha(i%4?.075f:.22f));
            g.fillRect(pad.withWidth(1).translated(i*side/16,0));
            g.fillRect(pad.withHeight(1).translated(0,i*side/16));
        }
        auto centre=pad.getCentre();
        for(int k=1;k<8;k++){
            g.setColour(ink.withAlpha(.12f));
            g.drawEllipse(pad.withSizeKeepingCentre(k*side/9,k*side/9),1.f);
        }
        auto top=pad.reduced(12).removeFromTop(33),btm=pad.reduced(12).removeFromBottom(33);
        if(mode){
            gridText(g,top.removeFromLeft(top.getWidth()*.5f),eng.rhNames[0],20,yellow,-1);
            gridText(g,top,eng.rhNames[1],20,yellow,1);
            gridText(g,btm.removeFromLeft(btm.getWidth()*.5f),eng.rhNames[2],20,yellow,-1);
            gridText(g,btm,eng.rhNames[3],20,yellow,1);
        }else{
            gridText(g,top,"VARIANT   +",17,dim);
            gridText(g,btm,"VARIANT   -",17,dim);
            auto band=pad.reduced(12).withSizeKeepingCentre(side-24,30);
            gridText(g,band,"ORIGIN",17,dim,-1);
            gridText(g,band,"CLOUD",17,paper);
            gridText(g,band,"RETURN",17,dim,1);
        }
        auto pos=centre.translated((x-.5f)*side,(.5f-y)*side);
        g.setColour(ink.withAlpha(.55f));
        g.fillRect(pad.withWidth(2).withX(pos.x-1));g.fillRect(pad.withHeight(2).withY(pos.y-1));
        g.setColour(ink);g.drawEllipse(pos.x-14,pos.y-14,28,28,2);
        g.fillEllipse(pos.x-7,pos.y-7,14,14);
    }
    hit(pad,hStudio,sRhPad,l*6+mode*2);
    for(int j=4;j<=5;j++){
        row=r.removeFromTop(62).reduced(0,6);
        float v=voice.val[j].load();
        gridText(g,row.removeFromLeft(122),j==4?"GRAVITY":"LEVEL",19,paper,-1);
        gridText(g,row.removeFromRight(63),String(juce::roundToInt(v*100)),19,ink,1);
        gridPad(g,row,line);
        if(!recording && vis(g,row)){g.setColour(ink);g.fillRoundedRectangle(row.withWidth(v*row.getWidth()),4);}
        hit(row,hStudio,sRhPad,l*6+j);
    }
    gridText(g,r.removeFromTop(44),"LOAD PROFILE    /    SHARED CORNERS",17,dim,-1);
    for(int i=0;i<2;i++){
        row=r.removeFromTop(52);
        for(int j=0;j<2;j++){
            int p=2*i+j;
            gridKey(g,row.withWidth(row.getWidth()/2).translated(j*row.getWidth()/2,0).reduced(3),
                String::charToString(juce::juce_wchar('A'+p))+"   "+eng.rhNames[p],sRhLoad,p,false,yellow);
        }
    }
    gridText(g,r.removeFromTop(36),"SF CLOCK   /   4 BARS     +     SESSION ROUTING",16,dim);
}

void Screen::rabbitMove(juce::Point<float> p)
{
    int l=rhDrag/6,j=rhDrag%6;
    auto area=rhArea;
    auto& v=eng.rh[l].val;
    v[j]=juce::jlimit(0.f,1.f,(p.x-area.getX())/area.getWidth());
    if(j<4)v[j+1]=juce::jlimit(0.f,1.f,(area.getBottom()-p.y)/area.getHeight());
    ses.touch();dirty(area.expanded(22));
}
