#pragma once
// AZIMOTH LINK: every copy of AZIMOTH in the DAW's process joins a shared board. Copies with the same ROOM number
// (1-8) share one room: its settings follow whoever changed them last, so every linked track sits in the same space.
// Each copy publishes its track's name, colour, position and level, so any copy can draw the whole stage, and asks
// another copy to move (a drag on the stage) through a request the owner applies on its message thread.
// No audio crosses between tracks: each copy renders its own track's direct sound, reflections and tail.
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace az
{
constexpr int kSlots = 64, kRooms = 8;

// the room settings every linked copy shares (parameter IDs, in this order): the room, its EQs (both band pools) and its output
constexpr int kDecayPool = 6, kPostPool = 8;
// PRE-DELAY SYNC's note values (as Pro-R's: 1/64 of a bar to a half note, with dotted and triplet steps), in beats
inline juce::StringArray preNoteNames() { return { "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2" }; }
inline double preNoteBeats (int i)
{
    static const double b[] = { 1.0 / 16, 1.0 / 12, 1.0 / 8, 1.0 / 6, 1.0 / 4, 3.0 / 8, 1.0 / 3, 1.0 / 2, 3.0 / 4, 2.0 / 3, 1.0, 1.5, 2.0 };
    return b[juce::jlimit (0, 12, i)];
}
constexpr int kShared = 41 + 5 * kDecayPool + 5 * kPostPool;
inline const char* const* sharedIds()
{
    static const std::vector<std::string> names = []
    {
        std::vector<std::string> v { "mode", "size", "decay", "predelay", "walls", "floor", "ceiling", "wallL", "wallR", "wallB", "wallF", "era", "twang", "width",
                                     "diffusion", "heat", "mono", "tree", "treeAmt", "tail", "bright", "lowcut", "hicut", "mod", "shape", "rlevel", "preSync", "preNote", "lisX", "lisY", "lisTurn", "micSetup", "micSpace", "micHeight", "render", "micType", "micMain", "micOut", "micAmb", "micClose", "eco" };   // (ECO goes with the room: one switch for the whole session)
        for (int i = 1; i <= kDecayPool; ++i) for (auto* k : { "on", "type", "f", "m", "q" }) v.push_back ("d" + std::to_string (i) + k);
        for (int i = 1; i <= kPostPool; ++i) for (auto* k : { "on", "type", "f", "g", "q" }) v.push_back ("p" + std::to_string (i) + k);
        return v;
    }();
    static const std::vector<const char*> ptrs = [] { std::vector<const char*> p; for (auto& n : names) p.push_back (n.c_str()); return p; }();
    return ptrs.data();
}

inline std::uint32_t nowMs() { return (std::uint32_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count(); }

struct Board
{
    struct Slot
    {
        std::atomic<int> used { 0 }, room { 0 }, classic { 0 };    // room 0: not linked; classic: a CLASSIC copy (no place on the stage)
        std::atomic<std::uint64_t> uid { 0 };
        std::atomic<std::uint32_t> stamp { 0 }, colour { 0xffffc56b };
        std::array<std::atomic<std::uint64_t>, 3> name {};
        std::atomic<float> az { 0 }, el { 0 }, dist { 2 }, levelDb { -120 }, send { 0 };
        std::atomic<float> reqAz { -999 }, reqEl { -999 }, reqDist { -999 }, reqSend { -999 };   // a change asked for by another copy
    };
    static constexpr int kShapeFloats = 4 * 16;                // a drawn room: x, y, material, bend per corner
    struct RoomRec
    {
        std::atomic<std::uint32_t> version { 0 };
        std::atomic<std::uint64_t> writer { 0 };
        std::array<std::atomic<float>, kShared> v {};
        std::atomic<int> nPts { 0 }; std::array<std::atomic<float>, kShapeFloats> pts {}; std::array<std::atomic<float>, 3> box { 1.0f, 1.0f, 1.0f };
        std::array<std::atomic<std::uint64_t>, 64> ir {};          // IR mode: the impulse response's file (UTF-8, up to 511 bytes)
        void setIr (const juce::String& p) { char b[512] = {}; p.copyToUTF8 (b, 512); for (int k = 0; k < 64; ++k) { std::uint64_t v = 0; std::memcpy (&v, b + 8 * k, 8); ir[(size_t) k] = v; } }
        juce::String getIr() const { char b[513] = {}; for (int k = 0; k < 64; ++k) { const std::uint64_t v = ir[(size_t) k].load(); std::memcpy (b + 8 * k, &v, 8); } return juce::String::fromUTF8 (b); }
    };
    std::array<Slot, kSlots> slots;
    std::array<RoomRec, kRooms + 1> rooms;                      // index 1..8

    static Board& get() { static Board b; return b; }

    int claim (std::uint64_t uid)
    {
        for (int i = 0; i < kSlots; ++i)
        {
            int z = 0;
            if (slots[(size_t) i].used.compare_exchange_strong (z, 1))
            {
                auto& s = slots[(size_t) i]; s.uid = uid; s.stamp = nowMs(); s.room = 0; s.classic = 0; for (auto& n : s.name) n = 0;
                s.reqAz = -999; s.reqEl = -999; s.reqDist = -999; s.reqSend = -999;
                return i;
            }
        }
        return -1;
    }
    void release (int i) { if (i >= 0) { slots[(size_t) i].room = 0; slots[(size_t) i].used = 0; } }
    static bool fresh (const Slot& s, std::uint32_t now) { return s.used.load() && now - s.stamp.load() <= 500; }

    // how many other live copies are in a room
    int others (int room, int self) const
    {
        if (room < 1) return 0;
        int n = 0; const auto now = nowMs();
        for (int i = 0; i < kSlots; ++i) if (i != self && fresh (slots[(size_t) i], now) && slots[(size_t) i].room.load() == room) ++n;
        return n;
    }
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
};
} // namespace az
