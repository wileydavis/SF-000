// Included in Screen. All persistent musical state remains in Session.
public:
    int gridCheck();
    std::function<void()> onGridFaders;
    std::function<bool(int)> gridGlideOn;       // (R8) GLIDE is taken on that bank's first encoder (the Grid surface's own state)
    bool glideShown[2]{};
    bool studioEnabled() const { return studio; }
    void setStudio (bool, juce::String workspace = {});
    MiniPanel* testMini() { return miniPanel.get(); }
    void testMiniPose();
    void testStackPage(int k,int tab){selKnob=k;rackTab=tab;pageStale=true;if(tab==4)testShape();}
    void testShape();
    int miniScreenCheck();
    juce::Rectangle<float> testMiniHit (int what, int c) const { for (auto& h : hits) if (h.kind == hStudio && h.a == (what == 0 ? sMiniKnob : what == 1 ? sMiniFader : sMiniKey) && h.b == c) return toCase (h.r); return {}; }
private:
    enum StudioOp { sPerform=101,sDesign,sModules,sArrange,sLibrary,sOutput,sOriginal,sWide,sStage,sEq,sGr,
        sGo,sReturn,sControl,sKnob,sSlot,sScroll,sSelectChip,sChipKey,sAdd,sRecall,sInsert,
        sStackKey,sStopPick,sStackMove,sStackDelete,sTarget,sCue,sStackAppend,sDrill,sLock,sStep,sEdit,sExit,
        sVisible,sBoth,sTools,sBackGrid,sDone,sTab,sDrawerPage,sSearch,sClearQuery,sFilter,sFav,
        sArchive,sRename,sSelectSaved,sNewSaved,sCopySaved,sExportSaved,sGoPart,sMacroOp,sRigOption,
        sPaste,sSequenceOp,sScopeSet,sFocusPart,sRhEdit,sRhTab,sRhOff,sRhSource,sRhLoad,sRhGate,sRhTask,sRhPattern,sRhCorner,sRhPad,sAppMenu,sExpand,sKill,sPin,sPinPick,sLamp,sHome,sRhMini,
        sOrgSort,sOrgAdd,sLibTaken,sLibUsed,sLibCell,
        sMiniKnob,sMiniFader,sMiniKey,
        sTravel,
        sInsPage };                                         // (R9: an insert's own page put up in the lane's page's place, or put away)      // (R8: the organizer and the LIBRARY page)
    // (Mini-J) the box beside the deck (MiniFront.inc) and what the mouse has hold of on it
    std::unique_ptr<MiniPanel> miniPanel;
    int miniHand=0,miniCol=0,miniLatch=-1;
    bool miniMoved=false,miniStill=false,miniTwice=false,miniTook=false,miniFore=false;
    float miniStart=0;
    juce::Point<float> miniAt;
    std::array<R,4> miniTracks{};
    std::array<juce::int64,4> miniWas{};
    void miniMake();
    void gridMini(G&,R);
    R miniBox;
    juce::int64 miniSays(int) const;
    void miniTick();
    bool miniDown(const Hit&,juce::Point<float>,int clicks);
    bool miniWheel(juce::Point<float>,const juce::MouseWheelDetails&,bool fine);
    bool miniDrag(juce::Point<float>,bool);
    bool miniUp();
    bool killPressed=false;
    int pinDrag=-1,pinLane=-1;
    float pinY=0,pinStart=0;
    juce::String pinId;
    void gridFrame();
    void gridLaneLabel(G&,int,bool);
    void gridSteps(G&,R,int,bool);
    void gridEncoders(G&,R,int);
    void stepLamp(G&,R,const Pattern&,int,int,bool);
    const Parts::Knob* gridAnchor(int,R) const;
    int flySide=-1,ledFirst[2]{},ledLane[2]{-1,-1},ledPage[2]{-1,-1};
    bool flyingOut=false;
    int gridHead[2]{-1,-1};
    R songTrack;
    float songCursor=-1;
    int lastGridBeat=-1;
    std::array<bool,cx::kCount> gridGliding{};
    R ledArea[2],ledCells[2][256],encCells[2][16];
    float wheelRows[2]{};
    void jumboMenu();
    void jumboFoot(G&);
    void jumboPanel(G&,R,int);
    void jumboPinMenu(int,int);
    void jumboPins(G&,R,int);
    void jumboDial(G&,R,float,juce::String,juce::Colour,bool=true);
    void jumboRead(G&,R,const juce::String&);
    juce::String pinKey(int) const;
    std::thread rhThread;        // (R7) Rabbit Hole's analysis: one at a time (rhBusy), waited for before another and before the screen goes
    int rhCorner=0;bool rhBusy=false;juce::String rhStatus;int rhMode[kLanes]{},rhDrag=-1;
    int rhTiming=0;bool rhStore=false,rhPanelOff[kLanes]{};
    Snapshot::RabbitState rhPins[kLanes][4];
    std::vector<std::string> rhPast[kLanes];
    bool rhOpen[kLanes]{};
    R rhArea;
    std::unique_ptr<juce::FileChooser> rhPicker;
    void rabbitPanel(G&,R,int);
    void rabbitMove(juce::Point<float>);
    void rabbitTask(int,int);
    void rabbitWork(int,int,juce::Array<juce::File>);
    enum Desk { dClosed, dBrowser, dRack, dSong, dSpace, dTools };
    Desk desk=dClosed, afterAdd=dClosed, afterEdit=dClosed;
    bool gridVisited=false, searchFocus=false, followPart=false;
    std::unique_ptr<juce::FileChooser> exportPicker;
    int deskPage=0, savedPage=0, browserFilter=0, rackTab=0, savedPick=-1, rackOffset=0;
    juce::String query;
    void gridOpen(Desk);
    // (R8) the pages (GridPages.inc): the organizer they share, and what it and they keep between paints
    static constexpr int kOrgW=716,kStopRows=5,kArrRowBars=64,kArrRows=3;
    int orgSort=0,orgPage=0,orgPer=12,libTaken=0,libUsed=0,libCell=-1,savedRows=4;
    juce::int64 orgLike=0;
    R travelRect;float travelWas=-1;juce::String travelSaid;
    // a macro's assignment, its shape (MacroShape.h)
    int shapeAt=-1,shapePoint=-1;juce::String shapeOf;R shapeGraph,shapeArea;float shapeShown=-1;bool shapeHas=false;MacroKnob::Link shapeCopied;std::vector<MacroKnob::Link> shapeUndo,shapeRedo;
    void gridShape(G&,R);void shapeAction(int a,int b);void shapeDrag(float dx,float dy,bool fine);void shapeWatch();juce::String shapeName(int i) const;std::pair<float,float> shapeHandle(const MacroKnob::Link&,int) const;
    void gridTravel(G&,R);void gridRibbon(G&,R);void travelAction(int);
    juce::String travelSays() const;static juce::String travelTime(double);
    // (Grid R9) the layout changed and the stage is to draw the way to it; where the controller block (mixer, banks, and the
    // EQ over them) stands in the layout last drawn, for that
    static constexpr int kMoveMs=280,kFadeMs=160;
    bool moveAsk=false;
    R deckBlock,blockShown;
    bool moveSlides=true;       // (for the pictures: false, and a layout only gives way to the next)
    void gridSettle();
    // (Grid R9) a lane's CONFIG on the expanded panel (GridConfig.inc)
    static constexpr float kBigDisplay=236.f,kInsertRow=296.f;
    int insPage[2]={-1,-1};         // the insert whose own page is up in the lane's page's place, a side (-1: none)
    void gridCfgCell(G&,R,const Engine::SetupParam&,int,int,int,juce::Colour,const juce::String&);
    void gridCfgStatus(G&,R,juce::String,bool,bool,bool,bool);
    void gridLanePage(G&,R,int);
    void gridInsertPage(G&,R,int,int);
    void gridInsertCard(G&,R,int,int);
    bool pageStale=false;       // (a page's places are to be found again once the hand is off: what is chosen changed under it)
    void gridOrganizer(G&,R,int);
    std::vector<int> orgList(int);
    void gridRead(G&,R,const juce::String&,float,int=0);
    int arrPageOf(int) const;
    juce::StringArray usedSays(juce::int64,int) const;
    void gridDesk(G&);
    void gridBrowser(G&,R);
    void gridRack(G&,R);
    void gridSong(G&,R);
    void gridPockets(G&,R);
    void gridTools(G&,R);
    void gridSaved(G&,R,bool);
    void gridPager(G&,R,int&,int,int,int=0);
    void gridEditAction(int,int);
    bool gridQueryKey(const juce::KeyPress&);
    void gridKeysLine(G&,R,juce::uint32,int,int);
    void gridPattern(G&,R,const Snapshot&,juce::uint32,bool);
    void gridWatchFaders();
    void gridFaderChange(R,float,float);
    float gridMixValue(int) const;
    float gridMacroValue(int) const;
    struct FaderWatch : private juce::Timer {
        explicit FaderWatch(Screen& screen):owner(screen){}
        Screen& owner;
        void timerCallback() override {
            if(owner.onGridFaders)owner.onGridFaders();
            owner.gridWatchFaders();
            owner.gridFrame();
        }
        void enable(bool on){if(on)startTimerHz(60);else stopTimer();}
    };
    std::array<float,Engine::kMixFaders+1> gridMixWas {};
    std::array<float,4> gridMacroWas {};
    std::array<R,Engine::kMixFaders+1> gridTracks {};
    std::array<R,4> gridMacros {};
    FaderWatch faderWatch{*this};
    bool studio = false;
    bool studioOn() const { return studio && rig(); }
    int studioMode = sPerform, previousWorkspace = sPerform, wideSide = -1;
    int formerRight = -1, prevFocus = 0, gridScroll[4] = {}, gridTick = 0;
    int pinnedBank = 0;      // 0 follows focus, 1 and 2 hold left and right
    bool masterInspector = false;
    bool masterVisible() const { return ses.banks[1].target==kLanes && (studioMode==sPerform || studioMode==sDesign || masterInspector); }
    bool pairedColumns() const { return false; }       // (R8: ARRANGE is a page; the deck no longer puts two columns side by side for it)
    float spread = 0.0f, spreadFrom = 0.0f;
    juce::uint32 spreadBegan = 0;
    bool dualMeter = false;
    juce::int64 grChip = 0;
    juce::uint32 grKeys = Session::kAllLanes | Session::kNotesKey;
    R studioEq, studioSidebar[2], studioDeck;
    float slideNow = 0, slideStart = 0, slideEnd = 0;
    juce::uint32 slideBegan = 0;
    void gridAction (int, int=0);
    void gridBar (G&);
    void gridDraw (G&);
    void gridBank (G&, R, int);
    void gridMix (G&, R);
    void gridCenter (G&, R);
    void gridPerform (G&, R, int);
    void gridDesign (G&, R, int);
    void gridOutput (G&, R);
    void gridScope (G&, R, juce::uint32, int, int);
    void gridLevel (G&, R, float, juce::Colour);
    void gridFader (G&, R, float, juce::Colour);
    juce::String gridName (const juce::String& label, float width, float ht, bool knob) const;      // (R7) the name a place shows: five letters on a knob, whole elsewhere where it fits
    float gridTw (float ht, const juce::String&) const;      // (R7) a name's width in the deck's face at that size, measured once
    mutable std::unordered_map<std::string, float> gridWidths;
    void gridPad (G&, R, juce::Colour);
    void gridPlate (G&, R, juce::Colour);       // (R7) a pad on a plate: the plate for the stage, the pad for the flat screen
    void gridText (G&, R, const juce::String&, float, juce::Colour, int = 0);
    void gridKey (G&, R, const juce::String&, int, int=0, bool=false, juce::Colour=juce::Colour(0xfff0eee6), int=hStudio);
    void gridDial (G&, R, int, const juce::String&, juce::Colour, int);
    // (Mini-J: a track's sixteen, in the order its encoder steps through; which of them it is on, or -1; and what is drawn of a bank)
    void miniBank (G&, R body, int side);
    int miniChosen (int side) const;
    std::array<int, 2> miniChose { -1, -1 };
    std::array<std::array<float, Session::kHandCfgs>, 2> miniCfgWas {};
    juce::Colour dialMark;                                  // (not clear: the lamp over a dial is this, whatever its light is)
    void gridTickUI();
    void gridChoose (int);
    void gridNotice (const juce::String&);
    void gridMaster (bool);
    juce::String gridNote;
    juce::uint32 gridNoteAt=0;
