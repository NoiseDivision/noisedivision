#pragma once
// VITALS: the instances in one DAW find each other (same process), so one can compare its track with another's
// (the masking map). Each publishes its live spectrum; while anyone is watching, every instance keeps analysing.
#include <juce_core/juce_core.h>
#include <array>
#include <functional>
#include <map>
#include <mutex>

namespace vt
{
class Engine;
class Link
{
public:
    static constexpr int kBands = 96;
    struct Member { juce::String name; Engine* engine = nullptr; std::array<float, kBands> bands {}; double at = 0; };
    static Link& get();
    int join (Engine* e);                                   // returns the member's id
    void leave (int id);
    void setName (int id, const juce::String& name);
    juce::String nameOf (int id) const;
    void publish (int id, const std::array<float, kBands>& bands, double atMs);
    std::vector<std::pair<int, juce::String>> others (int id) const;   // id, name
    bool read (int id, Member& out) const;
    int idOf (const juce::String& name, int except) const;
    // the masking map is open somewhere: keep every instance analysing
    void watch (bool on);
    bool watched() const { return watchers > 0; }
private:
    mutable std::mutex lock; std::map<int, Member> members; int next = 1, watchers = 0;
};
}
