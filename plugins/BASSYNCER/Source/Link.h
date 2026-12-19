#pragma once
// BASSYNCER LINK: an instance on each bass track instead of sidechains. The instances share a board (inside the DAW's
// process): MAIN publishes the note and the stack's settings; every instance filters its own bass to its moving band,
// and publishes its bass's phase at the handovers' shared harmonics, read against the song position (so readings from
// different tracks can be compared). No audio crosses between tracks: only these readings.
//
// Several tracks may share a role (layered basses): they are one layer. The first of them (the leader) aligns to the
// neighbour nearer MAIN; the others align to the leader at the strongest harmonic of their band; neighbours align to
// their combined sound. MATCH levels them toward the role's average energy; BEST lets each keep the harmonics where it
// is the strongest and step back where another carries more.
#include "Engine.h"
#include <chrono>
#include <memory>
#include <cstring>
#include <string>
#include <vector>

namespace bs
{
constexpr int kLinkSlots = 32, kGroups = 8, kHarm = 16, kFree = 4;

// a track's own tuning in its layer (TUNE): its balance, its EQ at each harmonic of the note (gain, width) and free bands
struct TuneParams
{
    float bal = 0;
    std::array<float, kHarm> heq {}, hw {};                                   // dB; width x (1 = the harmonic alone)
    std::array<bool, kFree> fbOn {}; std::array<float, kFree> fbF {}, fbG {}, fbQ {};
    TuneParams() { hw.fill (1.0f); fbF = { 60, 120, 250, 500 }; fbQ.fill (1.0f); }
};
// the parameters another track's TUNE view may ask this track to change (request index -> parameter ID)
inline const std::vector<std::string>& tuneRequestIds()
{
    static const std::vector<std::string> ids = []
    {
        std::vector<std::string> v { "bal", "mute" };
        for (int h = 1; h <= kHarm; ++h) { v.push_back ("heq" + std::to_string (h)); v.push_back ("hw" + std::to_string (h)); }
        for (int b = 1; b <= kFree; ++b) for (const char* p : { "fbOn", "fbF", "fbG", "fbQ" }) v.push_back (p + std::to_string (b));
        return v;
    }();
    return ids;
}
constexpr int kRequests = 2 + 2 * kHarm + 4 * kFree;
// the roles, bottom to top; MAIN is the reference (the TOP layer)
inline int roleLayer (int role) { static const int l[] = { kTop, 0, 1, 2, 4 }; return l[role]; }   // role: 0 MAIN, 1 SUB, 2 LOW, 3 BODY, 4 AIR
inline const char* roleName (int role) { static const char* n[] = { "MAIN", "SUB", "LOW", "BODY", "AIR" }; return n[role]; }

inline std::uint32_t nowMs() { return (std::uint32_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count(); }

struct LinkBoard
{
    struct Slot
    {
        std::atomic<int> used { 0 }, group { 0 }, layer { -1 };
        std::atomic<std::uint64_t> uid { 0 };
        std::atomic<std::uint32_t> stamp { 0 };
        std::array<std::atomic<std::uint64_t>, 3> name {};
        // what every instance publishes
        std::atomic<float> pitchHz { 0 }, levelDb { -120 }, thetaDeg { 0 }, residualDeg { 0 }, envTop { 0 }, bandDb { -120 };
        std::atomic<bool> on { false }, pitchMidi { false }, synced { false };
        std::atomic<float> lvlParam { 0 }, folParam { 0 };
        std::array<std::atomic<float>, kHandovers> zr {}, zi {}, zq {};      // its phasor at each handover it meets, and its steadiness 0..1
        std::atomic<float> cr { 0 }, ci { 0 }, cq { 0 };                       // its phasor at its band's centre harmonic (shared roles)
        std::atomic<int> centreH { -1 };                                        // (a leader's) the harmonic its role aligns at
        std::array<std::atomic<float>, kHarm> harmDb {};                        // its level at harmonics 1..16 (BEST; the TUNE view's bars)
        std::array<std::atomic<float>, kHarm> heq {}, bestCut {};               // its own EQ at each harmonic (dB), and BEST's cut there
        std::atomic<float> bal { 0 }, matchDb { 0 }; std::atomic<bool> muted { false }, follows { false };   // follows: a shared role's track turning with its leader
        std::atomic<int> hLo { -1 }, hHi { -1 };                                 // the harmonics (0-based) inside its band
        // edits asked for from another track's TUNE view: the owner applies them on its message thread (< -900: none)
        std::array<std::atomic<float>, kRequests> req {};
        std::array<std::atomic<float>, kHarm> hw {};
        std::array<std::atomic<bool>, kFree> fbOn {}; std::array<std::atomic<float>, kFree> fbF {}, fbG {}, fbQ {};
        // what MAIN publishes: the stack's settings
        std::array<std::atomic<float>, kHandovers> ratio {};
        std::atomic<float> glide { 8 }, monoHz { 62 }, even { 0.6f }, match { 1 }, best { 0.5f }, glue { 0 };
        std::atomic<int> glueStyle { 1 };
        // GLUE across the tracks: each publishes its level each block; MAIN works out the stack's gain and publishes it
        std::atomic<float> blockDb { -120 }, glueOut { 0 }, glueGr { 0 };
        std::atomic<bool> phaseAuto { true }, evenOn { false };
        std::atomic<int> pitchSrc { 0 };
        ScopeRing<16384> scope;                                               // its band, for the display
        Slot()
        {
            for (auto& n : name) n = 0;
            for (int k = 0; k < kHandovers; ++k) { zr[(size_t) k] = 0; zi[(size_t) k] = 0; zq[(size_t) k] = 0; ratio[(size_t) k] = 1; }
            for (auto& h : harmDb) h = -120;
            for (auto& h : heq) h = 0; for (auto& h : bestCut) h = 0; for (auto& q : req) q = -999; for (auto& h : hw) h = 1;
            for (int b = 0; b < kFree; ++b) { fbOn[(size_t) b] = false; fbF[(size_t) b] = 100; fbG[(size_t) b] = 0; fbQ[(size_t) b] = 1; }
        }
    };
    // the DAW-wide board (LINK) has kLinkSlots; a plugin's private one (SIDECHAIN: one per input) fewer
    explicit LinkBoard (int n = kLinkSlots) : count (n), store (new Slot[(size_t) n]) {}
    struct SlotView { Slot* p; Slot& operator[] (size_t i) const { return p[i]; } };
    const int count; std::unique_ptr<Slot[]> store; SlotView slots { store.get() };
    static LinkBoard& get() { static LinkBoard b; return b; }

    int claim (std::uint64_t uid)
    {
        for (int i = 0; i < count; ++i)
        {
            int z = 0;
            if (slots[(size_t) i].used.compare_exchange_strong (z, 1))
            {
                auto& s = slots[(size_t) i]; s.uid = uid; s.stamp = 0; s.layer = -1; s.on = false; for (auto& n : s.name) n = 0;
                for (auto& q : s.req) q = -999;
                return i;
            }
        }
        return -1;
    }
    void release (int i) { if (i >= 0) { slots[(size_t) i].layer = -1; slots[(size_t) i].used = 0; } }
    // ms without news before a linked copy counts as gone: longer in a bounce, where a block can take longer than real time
    static std::atomic<std::uint32_t>& patience() { static std::atomic<std::uint32_t> p { 400 }; return p; }
    static bool fresh (const Slot& s, std::uint32_t now) { return s.used.load() && s.layer.load() >= 0 && now - s.stamp.load() <= patience().load (std::memory_order_relaxed); }

    void setName (int i, const char* utf8)
    {
        if (i < 0) return;
        char buf[24] = {}; std::strncpy (buf, utf8, 23);
        for (int k = 0; k < 3; ++k) { std::uint64_t v = 0; std::memcpy (&v, buf + 8 * k, 8); slots[(size_t) i].name[(size_t) k] = v; }
    }
    void nameOf (int i, char* out24) const
    {
        for (int k = 0; k < 3; ++k) { const std::uint64_t v = slots[(size_t) i].name[(size_t) k].load(); std::memcpy (out24 + 8 * k, &v, 8); }
        out24[23] = 0;
    }
    int firstSlot = -1;                                                         // (SIDECHAIN: the main input's slot, listed first)
    // the group: for each layer (SUB, LOW, BODY, TOP, AIR) the tracks playing it, in slot order (the first leads)
    struct Members { std::array<std::array<int, 8>, kLayers> s; std::array<int, kLayers> n {}; int lead (int l) const { return n[(size_t) l] > 0 ? s[(size_t) l][0] : -1; } };
    Members members (int group, int self, int selfLayer) const
    {
        Members m; for (auto& r : m.s) r.fill (-1); const auto now = nowMs();
        for (int k = -1; k < count; ++k)
        {
            const int i = k < 0 ? firstSlot : k;                                 // (a private board's main input leads its role)
            if (i < 0 || (k >= 0 && i == firstSlot)) continue;
            const auto& sl = slots[(size_t) i];
            const bool mine = i == self;
            if (! mine && (! fresh (sl, now) || sl.group.load() != group)) continue;
            const int l = mine ? selfLayer : sl.layer.load();
            if (l >= 0 && l < kLayers && m.n[(size_t) l] < 8) m.s[(size_t) l][(size_t) m.n[(size_t) l]++] = i;
        }
        return m;
    }
};

// one bass on its own track, as one layer of a linked stack
class LinkEngine
{
public:
    ~LinkEngine() { if (boardPtr != nullptr) boardPtr->release (slot); }
    void useBoard (LinkBoard* b) { boardPtr = b; }                          // (before claim: a plugin's private board, for SIDECHAIN)
    void claim (std::uint64_t uid) { if (slot < 0) slot = boardPtr->claim (uid); }
    int slotIndex() const { return slot; }

    void prepare (double rate, int lookahead)
    {
        fs = rate; look = lookahead;
        for (int c = 0; c < 2; ++c) { hil[c].prepare (fs); dly[c].prepare ((int) (0.06 * fs)); dly[c].setDelay (look); }
        presence.set (0.002, 0.8, fs); env.set (0.003, 0.06, fs); rms.setTime (0.05, fs); gEven.setTime (0.04, fs); gFollow.setTime (0.003, fs); gFollow.y = 1; logRatio.setTime (2.0, fs);
        for (auto& m : meas) prepMeas (m);
        prepMeas (centre);
        for (auto& h : harm) { h.e.setTime (0.15, fs); h.g.setTime (0.1, fs); h.g.y = 0; }
        for (auto& f : fb) { f.g.setTime (0.05, fs); f.g.y = 0; }
        bandMs.setTime (0.5, fs); gMatch.setTime (0.5, fs); gMatch.y = 0;
        glue.prepare (fs); glueGain.setTime (0.003, fs); glueGain.y = 1; glueSelf = 0; blockAcc = 0;
        tracker.prepare (fs); mono.prepare (fs); outGain.setTime (0.02, fs); outGain.y = 1; topEnv.set (0.003, 0.06, fs);
        mu = std::min (0.05, 16.0 / (0.1 * fs)); table.reset();
        histEvery = std::max (1, (int) (0.01 * fs)); peakFall = std::exp (-1.0 / (0.3 * fs));
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { hil[c].reset(); dly[c].reset(); hp[c].reset(); lp[c].reset(); for (auto& h : harm) h.bell[c].reset(); for (auto& f : fb) f.bell[c].reset(); }
        for (auto& m : meas) resetMeas (m);
        resetMeas (centre);
        for (auto& h : harm) { h.bp.reset(); h.e.y = 0; h.g.y = 0; }
        tracker.reset(); mono.sideLp.reset(); theta = 0; c0 = 1; s0 = 0; f0Smooth = 0; fLog = 0; gMatch.y = 0; bandMs.y = 0;
    }
    void setLookahead (int n) { look = n; for (int c = 0; c < 2; ++c) { dly[c].setDelay (n); dly[c].reset(); } }
    void unpublish() { if (slot >= 0) boardPtr->slots[(size_t) slot].layer = -1; }
    void setName (const char* utf8) { boardPtr->setName (slot, utf8); }
    int latency() const { return look; }

    // role 0 MAIN .. 4 AIR; group 0..7. songPos: the song position of this block's first sample, or < 0 when the song
    // isn't playing (the turns then hold: readings from different tracks can only be compared against the song).
    // match, best: 0..1 (this instance's own settings; MAIN's are used when the group has one)
    void process (const float* inL, const float* inR, int n, float* outL, float* outR, double midiHz, int role, int group,
                  const MixParams& own, float ownMatch, float ownBest, const TuneParams& tp, double songPos, Telemetry& t)
    {
        auto& board = *boardPtr;
        if (slot < 0) { for (int i = 0; i < n; ++i) { outL[i] = inL[i]; outR[i] = inR != nullptr ? inR[i] : inL[i]; } return; }
        auto& me = board.slots[(size_t) slot];
        const int layer = roleLayer (role);
        // the group as it stands (read once a block)
        const auto M = board.members (group, slot, layer);
        auto onAt = [&] (int s) { return s == slot ? isOn : board.slots[(size_t) s].on.load(); };
        auto layerOn = [&] (int l) { for (int j = 0; j < M.n[(size_t) l]; ++j) if (onAt (M.s[(size_t) l][(size_t) j])) return true; return false; };
        const int mainSlot = M.lead (kTop);
        leader = M.lead (layer) == slot;
        leadCentre = leader ? -1 : board.slots[(size_t) M.lead (layer)].centreH.load();
        sharedCentre = -1;
        if (leader && M.n[(size_t) layer] > 1)
        {
            // the harmonic every track of the role really has: each track's level there against its own strongest
            // (so a loud track's leakage or a MATCH boost can't fake it), a little in favour of the lower ones
            auto lvl = [&] (int s, int h) { return s == slot ? (harm[(size_t) h].inBand ? 10 * std::log10 (harm[(size_t) h].e.y + 1e-14) : -120.0) : (double) board.slots[(size_t) s].harmDb[(size_t) h].load(); };
            double peak[8]; for (auto& v : peak) v = -1e9;
            for (int j = 0; j < M.n[(size_t) layer]; ++j)
            {
                const int s = M.s[(size_t) layer][(size_t) j]; if (s != slot && ! onAt (s)) continue;
                for (int h = 0; h < kHarm; ++h) if (harm[(size_t) h].inBand) peak[j] = std::max (peak[j], lvl (s, h));
            }
            double bestMin = -1e9, bestAbs = -1e9;
            for (int h = 0; h < kHarm; ++h)
            {
                if (! harm[(size_t) h].inBand) continue;
                double mn = 1e9, ab = 1e9;
                for (int j = 0; j < M.n[(size_t) layer]; ++j)
                {
                    const int s = M.s[(size_t) layer][(size_t) j]; if (s != slot && ! onAt (s)) continue;
                    const double v = lvl (s, h); mn = std::min (mn, v - peak[j]); ab = std::min (ab, v);
                }
                mn -= 0.3 * h;
                if (mn > bestMin) { bestMin = mn; bestAbs = ab; sharedCentre = h; }
            }
            if (bestAbs < -80 || bestMin < -40) sharedCentre = -1;                               // (nothing in common)
        }
        shared = M.n[(size_t) layer] > 1;
        // the stack's settings: MAIN's (or this instance's own while the group has no MAIN)
        MixParams p = own; double match = ownMatch, best = ownBest;
        if (mainSlot >= 0 && mainSlot != slot)
        {
            auto& m = board.slots[(size_t) mainSlot];
            for (int k = 0; k < kHandovers; ++k) p.ratio[(size_t) k] = m.ratio[(size_t) k].load();
            p.glideMs = m.glide; p.monoHz = m.monoHz; p.even = m.even; p.phaseAuto = m.phaseAuto; p.evenOn = m.evenOn; p.pitchSource = m.pitchSrc;
            p.glue = m.glue; p.glueStyle = m.glueStyle;
            match = m.match; best = m.best;
        }
        // the note: MIDI from any track in the group (the lowest layer first), else the pitch tracked on the lowest layer playing
        double target = 0; bool midiNote = false; int lowestOn = -1;
        for (int l = 0; l < kLayers; ++l)
            for (int j = 0; j < M.n[(size_t) l]; ++j)
            {
                const int s = M.s[(size_t) l][(size_t) j];
                if (onAt (s) && lowestOn < 0) lowestOn = l;
                const bool midiThere = s == slot ? (midiHz > 0) : board.slots[(size_t) s].pitchMidi.load();
                if (! midiNote && midiThere && p.pitchSource != 2) { target = s == slot ? midiHz : board.slots[(size_t) s].pitchHz.load(); midiNote = target > 0; }
            }
        if (! midiNote && p.pitchSource != 1 && lowestOn >= 0)
        {
            const int s = M.lead (lowestOn);
            target = s == slot ? tracker.hz : board.slots[(size_t) s].pitchHz.load();
        }
        if (target > 0) f0Target = target;
        from = midiNote ? 1 : (target > 0 ? 2 : (f0Target > 0 ? from : 0));
        // its neighbours in the stack (layers playing), and the handovers it meets
        lowerN = -1; upperN = -1;
        for (int l = layer - 1; l >= 0; --l) if (layerOn (l)) { lowerN = l; break; }
        for (int l = layer + 1; l < kLayers; ++l) if (layerOn (l)) { upperN = l; break; }
        kLow = lowerN >= 0 ? std::min (lowerN, kHandovers - 1) : -1; kHigh = upperN >= 0 ? std::min (layer, kHandovers - 1) : -1;
        // a layer's combined phasor at handover k: its tracks' readings summed (what its neighbour actually meets)
        auto layerZ = [&] (int l, int k, double& re, double& im, double& q, bool followersOnly = false)
        {
            re = im = 0; double qs = 0, wsum = 0;
            for (int j = 0; j < M.n[(size_t) l]; ++j)
            {
                const int s = M.s[(size_t) l][(size_t) j]; double r, i2, qq;
                if (followersOnly && j > 0 && s != slot && ! board.slots[(size_t) s].follows.load()) continue;   // (a track that can't follow the leader can't be steered by it)
                if (s == slot) { r = meas[(size_t) k].zr; i2 = meas[(size_t) k].zi; qq = meas[(size_t) k].q; }
                else { auto& o = board.slots[(size_t) s]; if (! o.synced.load()) continue; r = o.zr[(size_t) k]; i2 = o.zi[(size_t) k]; qq = o.zq[(size_t) k]; }
                re += r; im += i2; const double w = std::hypot (r, i2); qs += qq * w; wsum += w;
            }
            q = wsum > 0 ? qs / wsum : 0;
        };
        // the turn. The leader of a role: toward the neighbour nearer MAIN (its combined sound). Another track in a
        // shared role: toward its leader, at the strongest harmonic of their band
        havePair = false;
        if (p.phaseAuto && songPos >= 0)
        {
            following = false;
            if (! leader)
            {
                auto& L = board.slots[(size_t) M.lead (layer)];
                const double orr = L.cr, oi = L.ci, oq = L.cq;
                if (oq > 0.5 && centre.q > 0.5 && L.synced.load()) { d = std::atan2 (oi * centre.zr - orr * centre.zi, orr * centre.zr + oi * centre.zi); havePair = true; following = true; }
            }
            if (! havePair && (leader || layer != kTop) && layer != kTop && mainSlot >= 0)
            {
                const bool towardUpper = layer < kTop; const int nb = towardUpper ? upperN : lowerN; const int k = towardUpper ? kHigh : kLow;
                if (nb >= 0 && k >= 0)
                {
                    // the whole layer (all its tracks, which follow this leader) against the neighbour's whole layer
                    // (a track of a shared role that can't follow its leader aligns its own sound to the neighbour instead)
                    double orr, oi, oq, mr, mi, mq; layerZ (nb, k, orr, oi, oq);
                    if (leader) layerZ (layer, k, mr, mi, mq, true); else { mr = meas[(size_t) k].zr; mi = meas[(size_t) k].zi; mq = meas[(size_t) k].q; }
                    if (oq > 0.5 && mq > 0.5) { d = std::atan2 (oi * mr - orr * mi, orr * mr + oi * mi); havePair = true; }
                }
            }
        }
        if (! p.phaseAuto || (layer == kTop && leader)) theta = 0;
        // MATCH: the role's tracks toward equal energy in the band, by the amount, keeping the role's total energy the
        // same (so the layer as a whole doesn't get louder or quieter: only the balance inside it changes)
        matchTarget = 0;
        if (shared)
        {
            // (BALANCE: each track's own blend offset on top, in dB; the layer's total still kept)
            double es[8] {}, bals[8] {}; int cnt = 0, mine = -1;
            for (int j = 0; j < M.n[(size_t) layer]; ++j)
            {
                const int s = M.s[(size_t) layer][(size_t) j]; if (! onAt (s)) continue;
                const double b = s == slot ? 10 * std::log10 (bandMs.y + 1e-12) : (double) board.slots[(size_t) s].bandDb.load();
                if (b <= -90) continue;
                if (s == slot) mine = cnt;
                bals[cnt] = s == slot ? tp.bal : (double) board.slots[(size_t) s].bal.load();
                es[cnt++] = std::pow (10.0, b / 10.0);
            }
            if (cnt > 1 && mine >= 0)
            {
                double logMean = 0; for (int i = 0; i < cnt; ++i) logMean += std::log (es[i]); logMean /= cnt;
                double total = 0, after = 0;
                auto gpOf = [&] (int i) { return std::exp (match * (logMean - std::log (es[i]))) * std::pow (10.0, bals[i] / 10.0); };
                for (int i = 0; i < cnt; ++i) { total += es[i]; after += gpOf (i) * es[i]; }
                const double gpMine = gpOf (mine) * total / after;   // (power gain)
                matchTarget = std::clamp (10 * std::log10 (gpMine), -12.0, 12.0);
            }
        }
        // BEST: at each harmonic in the band, how far this track is under the strongest of the role (after MATCH)
        double deepest = 0;
        for (int h = 0; h < kHarm; ++h)
        {
            auto& H = harm[(size_t) h]; H.target = 0; H.bestCut = 0;
            if (! H.inBand) continue;
            H.target = tp.heq[(size_t) h]; H.width = tp.hw[(size_t) h];       // the track's own EQ at this harmonic (TUNE)
            if (! shared || best <= 0.001) continue;
            const double mine = 10 * std::log10 (H.e.y + 1e-14) + gMatch.y;
            double top = mine;
            for (int j = 0; j < M.n[(size_t) layer]; ++j)
            {
                const int s = M.s[(size_t) layer][(size_t) j]; if (s == slot || ! onAt (s)) continue;
                top = std::max (top, (double) board.slots[(size_t) s].harmDb[(size_t) h].load());
            }
            if (mine > -100) H.bestCut = std::clamp (best * (mine - top), -18.0, 0.0);   // the weaker gets out of the way (up to -18 dB)
            H.target = std::clamp (H.target + H.bestCut, -24.0, 12.0);
            deepest = std::min (deepest, H.bestCut);
        }
        const double topEnvShared = mainSlot >= 0 && mainSlot != slot ? (double) board.slots[(size_t) mainSlot].envTop.load() : 0.0;

        tune = tp;
        const double glueTarget = mainSlot >= 0 ? (double) board.slots[(size_t) mainSlot].glueOut.load() : glueSelf;
        mono.set (p.monoHz);
        const double glideA = p.glideMs <= 0.05f ? 1.0 : 1.0 - std::exp (-1.0 / (p.glideMs * 0.001 * fs));
        const double gLevel = dbToGain (own.levelDb[(size_t) layer]) * (own.flip[(size_t) layer] ? -1.0 : 1.0);
        const bool turns = p.phaseAuto && ! (layer == kTop && leader);
        for (int s = 0; s < n; ++s)
        {
            const double l0 = inL[s], r0 = inR != nullptr ? inR[s] : inL[s], m0 = 0.5 * (l0 + r0);
            presence.run (std::abs (m0)); isOn = layer == kTop || presence.y > 3.0e-4;
            if (p.pitchSource != 1) tracker.push (m0);
            if (f0Target > 0) { const double lt = std::log2 (f0Target); fLog = f0Smooth <= 0 ? lt : fLog + glideA * (lt - fLog); f0Smooth = std::exp2 (fLog); }
            if ((ctrl++ & 15) == 0) control (p, layer);
            double x[2]; double bandM = 0;
            for (int c = 0; c < 2; ++c)
            {
                double v = dly[c].run ((float) (c == 0 ? l0 : r0));
                if (kLow >= 0) v = hp[c].hp (v);
                if (kHigh >= 0) v = lp[c].lp (v);
                bandM += 0.5 * v;
                // BEST: a bell at each harmonic where this track steps back
                for (auto& H : harm) if (H.active) v += (H.gain - 1.0) * H.bell[c].k * H.bell[c].bp (v);
                for (auto& F : fb) if (F.active) v += (F.gain - 1.0) * F.bell[c].k * F.bell[c].bp (v);
                if (! turns) x[c] = v;
                else { double a, b; hil[c].run (v, a, b); x[c] = a * c0 - b * s0; }
            }
            bandMs.run (bandM * bandM);
            for (auto& H : harm) if (H.inBand) { const double y = H.bp.bp (bandM) * H.bp.k; H.e.run (y * y); }   // (k: unity peak, so a harmonic reads its own level whatever the Q)
            const double outM = 0.5 * (x[0] + x[1]);
            // the readings: this track's output at each handover's shared harmonic and at its band's centre, against the song
            const double pos = songPos >= 0 ? songPos + s : (double) (localPos + s);
            for (int k : { kLow, kHigh }) if (k >= 0) readMeas (meas[(size_t) k], outM, pos);
            if (shared) readMeas (centre, outM, pos);
            // even notes (the lowest layer playing), follow (MAIN's envelope), MATCH, level
            double g = gLevel * dbToGain (gMatch.run (matchTarget));
            meter = rms.run (outM * outM);
            if (layer == lowestOn && layer != kTop && p.evenOn) g *= dbToGain (gEven.run (evenGainDb)); else gEven.run (0.0);
            if (layer == kTop && leader) topEnvNow = topEnv.run (std::abs (m0));
            else if (own.follow[(size_t) layer] > 0.001f && topEnvShared > 0)
            {
                const double e = env.run (std::abs (outM));
                if (topEnvShared > 1e-4 && e > 1e-4) logRatio.run (std::log (topEnvShared / e));
                g *= gFollow.run (std::clamp (std::exp (own.follow[(size_t) layer] * (std::log ((topEnvShared + 1e-7) / (e + 1e-7)) - logRatio.y)), 0.06, 2.0));
            }
            if (own.mute[(size_t) layer]) g = 0;
            double oL = x[0] * g, oR = x[1] * g;
            blockAcc += 0.5 * (oL * oL + oR * oR);                              // (its level before GLUE: what MAIN hears)
            const double gg = glueGain.run (dbToGain (p.glue > 0.001f ? glueTarget : 0.0)); oL *= gg; oR *= gg;
            mono.run (oL, oR);
            const double og = outGain.run (dbToGain (own.outDb)); oL *= og; oR *= og;
            outL[s] = (float) oL; outR[s] = (float) oR;
            pkL = std::max (std::abs (oL), pkL * peakFall); pkR = std::max (std::abs (oR), pkR * peakFall);
            me.scope.push ((float) (outM * std::abs (g))); t.layerScope[(size_t) layer].push ((float) (outM * std::abs (g)));
            if (++histCnt >= histEvery) { histCnt = 0; t.noteHist.push ((float) (voiced() ? f0Smooth : 0.0)); t.fcHist.push ((float) firstFc); }
        }
        localPos += n;
        // GLUE: this track's level this block; MAIN (or a track with no MAIN) sums the group's and computes the gain
        me.blockDb = (float) (10 * std::log10 (blockAcc / std::max (1, n) + 1e-12)); blockAcc = 0;
        if ((layer == kTop && leader) || mainSlot < 0)
        {
            double sum = 0;
            for (int l2 = 0; l2 < kLayers; ++l2) for (int j = 0; j < M.n[(size_t) l2]; ++j)
            { const int s = M.s[(size_t) l2][(size_t) j]; sum += std::pow (10.0, (s == slot ? (double) me.blockDb.load() : (double) board.slots[(size_t) s].blockDb.load()) / 10.0); }
            glueSelf = glue.run (10 * std::log10 (sum + 1e-12), n, p.glue, p.glueStyle);
            me.glueOut = (float) glueSelf; me.glueGr = (float) glue.gr;
        }
        for (auto& mm : meas) finishMeas (mm);
        finishMeas (centre);
        // publish
        me.group = group; me.layer = layer; me.on = isOn; me.synced = songPos >= 0;
        me.pitchHz = (float) (midiHz > 0 ? midiHz : tracker.hz); me.pitchMidi = midiHz > 0;
        me.levelDb = (float) (10 * std::log10 (meter + 1e-12)); me.thetaDeg = (float) (wrapPi (theta) * 180 / kPi); me.residualDeg = (float) (havePair ? d * 180 / kPi : 0.0);
        me.lvlParam = own.levelDb[(size_t) layer]; me.folParam = own.follow[(size_t) layer] * 100.0f;
        me.bandDb = (float) (10 * std::log10 (bandMs.y + 1e-12));
        for (int h = 0; h < kHarm; ++h) me.harmDb[(size_t) h] = (float) (harm[(size_t) h].inBand ? 10 * std::log10 (harm[(size_t) h].e.y + 1e-14) + gMatch.y : -120.0);
        for (int k = 0; k < kHandovers; ++k) { me.zr[(size_t) k] = (float) meas[(size_t) k].zr; me.zi[(size_t) k] = (float) meas[(size_t) k].zi; me.zq[(size_t) k] = (float) ((k == kLow || k == kHigh) ? meas[(size_t) k].q : 0.0); }
        for (int b = 0; b < kFree; ++b) { me.fbOn[(size_t) b] = tp.fbOn[(size_t) b]; me.fbF[(size_t) b] = tp.fbF[(size_t) b]; me.fbG[(size_t) b] = tp.fbG[(size_t) b]; me.fbQ[(size_t) b] = tp.fbQ[(size_t) b]; }
        me.bal = tp.bal; me.muted = own.mute[(size_t) layer]; me.matchDb = (float) gMatch.y; me.follows = following;
        { int lo2 = -1, hi2 = -1; for (int h = 0; h < kHarm; ++h) { me.heq[(size_t) h] = tp.heq[(size_t) h]; me.hw[(size_t) h] = tp.hw[(size_t) h]; me.bestCut[(size_t) h] = (float) harm[(size_t) h].bestCut; if (harm[(size_t) h].inBand) { if (lo2 < 0) lo2 = h; hi2 = h; } } me.hLo = lo2; me.hHi = hi2; }
        me.centreH = centreIdx; me.cr = (float) centre.zr; me.ci = (float) centre.zi; me.cq = (float) (shared ? centre.q : 0.0);
        if (layer == kTop && leader)
        {
            me.envTop = (float) topEnvNow;
            for (int k = 0; k < kHandovers; ++k) me.ratio[(size_t) k] = own.ratio[(size_t) k];
            me.glide = own.glideMs; me.monoHz = own.monoHz; me.even = own.even; me.phaseAuto = own.phaseAuto; me.evenOn = own.evenOn; me.pitchSrc = own.pitchSource;
            me.match = ownMatch; me.best = ownBest; me.glue = own.glue; me.glueStyle = own.glueStyle;
        }
        me.stamp = nowMs();

        // what this instance's editor shows: the whole group
        t.f0 = (float) (voiced() ? f0Smooth : 0.0); t.pitchFrom = from; t.fsNow = (float) fs; t.peakL = (float) pkL; t.peakR = (float) pkR;
        t.glueGrDb = mainSlot >= 0 ? board.slots[(size_t) mainSlot].glueGr.load() : (float) glue.gr;
        t.linkSynced = songPos >= 0; t.linkHasMain = mainSlot >= 0; t.linkSlot = slot; t.linkIsLeader = leader;
        t.linkMatchDb = (float) gMatch.y; t.linkBestDb = (float) deepest; t.linkMemberRes = (float) (! leader && havePair ? d * 180 / kPi : 0.0);
        const double f0 = f0Smooth > 0 ? f0Smooth : 55.0;
        std::array<int, kLayers> order {}; int m = 0;
        for (int l = 0; l < kLayers; ++l)
        {
            const int s = M.lead (l); const bool on = layerOn (l);
            t.active[(size_t) l] = on; t.linkSlotOf[(size_t) l] = s;
            for (int j = 0; j < Telemetry::kMaxMembers; ++j) t.linkMembers[(size_t) l][(size_t) j] = j < M.n[(size_t) l] ? M.s[(size_t) l][(size_t) j] : -1;
            const int own2 = M.n[(size_t) l] > 0 && l == layer ? slot : s;       // (this track's own values on its own layer)
            if (own2 >= 0 && own2 != slot)
            {
                auto& o = board.slots[(size_t) own2];
                t.levelDb[(size_t) l] = o.levelDb.load(); t.thetaDeg[(size_t) l] = o.thetaDeg.load();
                t.linkLvl[(size_t) l] = o.lvlParam.load(); t.linkFol[(size_t) l] = o.folParam.load();
            }
            else if (own2 == slot) { t.levelDb[(size_t) l] = (float) (10 * std::log10 (meter + 1e-12)); t.thetaDeg[(size_t) l] = (float) (wrapPi (theta) * 180 / kPi); }
            if (on) order[(size_t) m++] = l;
        }
        for (auto& h : t.hoActive) h = false;
        for (int j = 0; j + 1 < m; ++j)
        {
            const int lo = order[(size_t) j], hi = order[(size_t) j + 1], k = std::min (lo, kHandovers - 1);
            t.hoActive[(size_t) k] = true; t.fc[(size_t) k] = (float) std::clamp (p.ratio[(size_t) k] * f0, 20.0, 0.45 * fs);
            t.measHz[(size_t) k] = (float) (std::max (1.0, std::floor (p.ratio[(size_t) k] + 1e-6)) * f0);
            double ar, ai, aq, br, bi, bq; layerZ (lo, k, ar, ai, aq); layerZ (hi, k, br, bi, bq);
            t.residualDeg[(size_t) k] = (float) (std::atan2 (bi * ar - br * ai, br * ar + bi * ai) * 180 / kPi); t.coherence[(size_t) k] = (float) std::min (aq, bq);
            t.linkZ[(size_t) k][0] = (float) ar; t.linkZ[(size_t) k][1] = (float) ai; t.linkZ[(size_t) k][2] = (float) br; t.linkZ[(size_t) k][3] = (float) bi;
        }
        firstFc = 0; for (int k = 0; k < kHandovers; ++k) if (t.hoActive[(size_t) k]) { firstFc = t.fc[(size_t) k]; break; }
    }

private:
    struct Meas { Svf bp; Hilbert hil; OnePole re, im, e; double hz = 0, zr = 0, zi = 0, q = 0; };
    struct Harm { Svf bp, bell[2]; OnePole e, g; double hz = 0, target = 0, bestCut = 0, gain = 1, width = 1; bool inBand = false, active = false; };
    struct Free { Svf bell[2]; OnePole g; double gain = 1; bool active = false; };
    std::array<Free, kFree> fb; TuneParams tune;
    LinkBoard* boardPtr = &LinkBoard::get();
    int slot = -1, look = 0, ctrl = 0, from = 0, lowerN = -1, upperN = -1, kLow = -1, kHigh = -1, histEvery = 480, histCnt = 0, stable = 0, lastNote = -1;
    double fs = 48000, f0Target = 0, f0Smooth = 0, fLog = 0, theta = 0, c0 = 1, s0 = 0, d = 0, mu = 0.003, meter = 0, evenGainDb = 0, topEnvNow = 0, pkL = 0, pkR = 0, peakFall = 0.999, matchTarget = 0;
    int leadCentre = -1, centreIdx = -1, lastCentre = -2, sharedCentre = -1; bool following = false; bool isOn = false, havePair = false, leader = true, shared = false; std::int64_t localPos = 0; double firstFc = 0;
    Hilbert hil[2]; Delay dly[2]; LR4 hp[2], lp[2]; std::array<Meas, kHandovers> meas; Meas centre; std::array<Harm, kHarm> harm;
    Env presence, env, topEnv; OnePole rms, gEven, gFollow, logRatio, outGain, bandMs, gMatch, glueGain; Glue glue; double glueSelf = 0, blockAcc = 0; PitchTracker tracker; MonoBelow mono; NoteTable table;

    bool voiced() const { return f0Smooth > 0 && from > 0; }
    void prepMeas (Meas& m) { m.hil.prepare (fs); m.re.setTime (0.04, fs); m.im.setTime (0.04, fs); m.e.setTime (0.04, fs); }
    static void resetMeas (Meas& m) { m.bp.reset(); m.hil.reset(); m.re.y = m.im.y = m.e.y = 0; }
    void readMeas (Meas& mm, double outM, double pos)
    {
        double ar, ai; mm.hil.run (mm.bp.bp (outM), ar, ai);
        const double w = std::fmod (mm.hz / fs * pos, 1.0) * 2 * kPi, cw = std::cos (w), sw = std::sin (w);   // (the song position, wrapped first: exact over hours)
        mm.re.run (ar * cw + ai * sw); mm.im.run (ai * cw - ar * sw); mm.e.run (ar * ar + ai * ai);
    }
    static void finishMeas (Meas& mm) { const double mag = std::hypot (mm.re.y, mm.im.y); mm.zr = mm.re.y; mm.zi = mm.im.y; mm.q = mag / std::sqrt (mm.e.y + 1e-30); }

    void control (const MixParams& p, int layer)
    {
        const double f0 = f0Smooth > 0 ? f0Smooth : 55.0;
        double lo = 0, hi = 0.45 * fs;
        for (int k : { kLow, kHigh })
        {
            if (k < 0) continue;
            const double fc = std::clamp (p.ratio[(size_t) k] * f0, 20.0, 0.45 * fs);
            if (k == kLow) { for (int c = 0; c < 2; ++c) hp[c].set (fc, fs); lo = fc; }
            if (k == kHigh) { for (int c = 0; c < 2; ++c) lp[c].set (fc, fs); hi = fc; }
            meas[(size_t) k].hz = std::max (1.0, std::floor (p.ratio[(size_t) k] + 1e-6)) * f0;
            meas[(size_t) k].bp.set (meas[(size_t) k].hz, 6.0, fs);
        }
        {
            // the harmonics in this band (BEST, the TUNE view), and the strongest of them: where a shared role's tracks align
            int strongest = -1; double se = -1;
            for (int h = 0; h < kHarm; ++h)
            {
                auto& H = harm[(size_t) h]; H.hz = (h + 1) * f0;
                H.inBand = H.hz > lo * 0.8 && H.hz < hi * 1.25 && H.hz < 0.45 * fs;
                if (! H.inBand) { H.active = false; continue; }
                const double q = std::max (2.0, (h + 1) / 0.8);
                H.bp.set (H.hz, std::max (4.0, (h + 1) / 0.25), fs);           // (the reading: a quarter of f0 wide, so the neighbours stay out) for (int c = 0; c < 2; ++c) H.bell[c].set (H.hz, std::max (0.3, q / std::max (0.1, H.width)), fs);   // (width: wider = lower Q)
                for (int r = 0; r < 16; ++r) H.g.run (H.target);
                H.gain = dbToGain (H.g.y); H.active = std::abs (H.g.y) > 0.05;
                if (H.e.y > se) { se = H.e.y; strongest = h; }
            }
            if (leader && sharedCentre >= 0) strongest = sharedCentre;         // (the harmonic all the role's tracks share most)
            if (! leader && leadCentre >= 0) strongest = leadCentre;           // (the role aligns where its leader says)
            centreIdx = strongest;
            const double ch = strongest >= 0 ? harm[(size_t) strongest].hz : (lo > 0 ? lo : f0);
            if (strongest != lastCentre) { centre.re.y = centre.im.y = 0; lastCentre = strongest; }   // (a new harmonic: a fresh reading)
            centre.hz = ch; centre.bp.set (ch, std::max (6.0, 2.0 * (strongest + 1)), fs);   // (narrower up high: the neighbouring harmonics stay out of the reading)
        }
        // the free bands (TUNE): fixed frequencies, not following the note
        for (int b = 0; b < kFree; ++b)
        {
            auto& F = fb[(size_t) b];
            const double target = tune.fbOn[(size_t) b] ? (double) tune.fbG[(size_t) b] : 0.0;
            for (int r2 = 0; r2 < 16; ++r2) F.g.run (target);
            F.gain = dbToGain (F.g.y); F.active = std::abs (F.g.y) > 0.05;
            if (F.active) for (int c = 0; c < 2; ++c) F.bell[c].set (tune.fbF[(size_t) b], tune.fbQ[(size_t) b], fs);
        }
        if (havePair && p.phaseAuto && ! (layer == kTop && leader)) theta = wrapPi (theta + mu * d);   // (the reading is a block old: small steps keep it steady)
        c0 = std::cos (theta); s0 = std::sin (theta);
        const int note = voiced() ? (int) std::lround (hzToMidi (f0Smooth)) : -1;
        stable = note == lastNote ? stable + 16 : 0; lastNote = note;
        if (note >= 0)
        {
            const double lvl = 10.0 * std::log10 (meter + 1e-12);
            if (stable > (int) (0.06 * fs) && lvl > -60) table.update (note, lvl, 16.0 / fs);
            evenGainDb = table.known (note) ? std::clamp ((table.target() - table.db[(size_t) note]) * p.even, -9.0, 4.0) : 0.0;
        }
        else evenGainDb = 0;
    }
};
}
