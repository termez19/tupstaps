#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace tt {

inline constexpr int kLanes = 5;      // tups, taps, percs, tones, texture (dsp.js:7)
inline constexpr int kMaxSteps = 64;  // MAXSTEPS (dsp.js:582)
inline constexpr int kPerc = 2;       // PERC (dsp.js:713)
inline constexpr int kRKeys = 9;      // RK: hit rep var rev rat pit hum acc rol (dsp.js:581)
enum RKey { kHit, kRep, kVar, kRev, kRat, kPit, kHum, kAcc, kRol };

using ForcedGrid = std::array<std::array<int8_t, kMaxSteps>, kLanes>;      // -1 = null, 0, 1
inline constexpr ForcedGrid kNoForced = [] {
    ForcedGrid f{};
    for (auto& lane : f) for (auto& v : lane) v = -1;
    return f;
}();

struct Feat {                         // dsp.js:261
    double lowR = 0, centroid = 0, flat = 0, conf = 0, f0 = 0;
    double attack = 0, rise = 0, decay = 0, dur = 0;      // ms
    std::array<double, 9> low{};      // lowBands
    std::array<double, 5> nb{};       // newBands
    double fresh = 0, lowNew = 1;
};

struct Slice {                        // dsp.js:315, id == the index in the slice array
    int id = 0, start = 0, end = 0;   // samples of the source
    std::vector<float> data, rev;     // peak 0.85; rev = data reversed
    Feat feat;
    int autoLane = 0;                 // auto
    int cls = -1;                     // class set by hand, -1 = null
    bool off = false, fav = false;
    double strength = 0, pre = 0;
    std::array<double, 5> fv{};       // after scoreSlices
    double score = 0;
};

struct CurvePt { double x = 0, y = 0; };
struct Snd { double pitch = 0, decay = 1, tone = 0, space = 0; };          // NEUTRAL (dsp.js:630)
struct LaneState { double db = 0; bool mute = false, lock = false; double busy = 1; };
struct Tape { double amt = 0.6, rev = 0.12, rat = 0.12, pitch = 0;
              std::array<bool, kLanes> lanes{false, true, true, true, false}; };
struct Dirt { double amt = 0; std::string ch = "soft"; };                  // soft | hard | fold
struct Curves { std::vector<CurvePt> density, offbeat, repeat; };

struct State {                        // defaultState (dsp.js:631-642); defaultState() fills curves
    double bpm = 92; int bars = 4; double swing = 0.32; int swingGrid = 16;
    double tight = 1, sens = 0.55, push = 1;
    std::string style = "boom bap"; double skel = 0;
    std::string hat = "straight 8ths";                                     // "free" = no figure
    double rolls = 0.15; bool tempoLock = false; int kitSize = 8;
    std::array<std::vector<int>, kLanes> kit;                              // slice ids
    std::array<Snd, kLanes> snd;
    Tape tape; Dirt dirt;
    std::array<LaneState, kLanes> lanes;
    Curves curves;
    ForcedGrid forced = kNoForced;                                         // any State{} is already "not forced"
};

struct RLane { std::array<std::array<double, kMaxSteps>, kRKeys> k{}; };   // k[RKey][step]
using RSet = std::array<RLane, kLanes>;
using Tables = std::array<std::array<double, 16>, kLanes>;                 // styleTables
using Pools = std::array<std::vector<int>, kLanes>;                        // slice ids per lane

struct Rhythm { int bpm = 0; double fit = 0; Tables base{}; };             // sourceRhythm (dsp.js:533-569)

struct Hit {                          // dsp.js:788-814
    int s = 0; double t = 0; bool rep = false, forced = false;
    int slice = -1;                   // slice id, -1 = null
    double gain = 0; bool rev = false; int rat = 1; double rate = 1; int semis = 0;
    int roll = 0, of = 0;             // a roll note: roll = its number from 1, of = the count; else 0
    int sub = 0;                      // a note of its own grid: 1 on a 16th line, 2 off it; else 0
};
struct LanePattern { std::vector<uint8_t> on, rep; std::vector<Hit> hits; };
struct Pattern { int steps = 0; double sd = 0, dur = 0; std::array<LanePattern, kLanes> lanes; };

}  // namespace tt
