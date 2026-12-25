#pragma once
// Mini-J: four of the lanes, the module's four stacks and four faders, and nothing else. The same engine, snapshots and
// modules as Jumbo-J: which of the two this program is, is settled once, before anything is made (Main.cpp, initialise).
namespace sf0
{
namespace mini
{
    inline bool on = false;
    constexpr int kLanesUp = 4;
    // the lanes it has, left to right (by slug, as snapshots keep them), and what each is called on it
    constexpr const char* kSlug[kLanesUp] = { "kick", "closed_hat", "bass", "lead" };
    constexpr const char* kName[kLanesUp] = { "TRACK 1", "TRACK 2", "TRACK 3", "TRACK 4" };
    // where it keeps its library and its recordings: folders of its own, never Jumbo-J's
    inline const char* folder()   { return on ? "Mini-J" : "SF-000 Grid"; }
}
}
