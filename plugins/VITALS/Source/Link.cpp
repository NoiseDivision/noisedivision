#include "Link.h"
#include "Engine.h"

namespace vt
{
Link& Link::get() { static Link l; return l; }

int Link::join (Engine* e)
{
    std::lock_guard<std::mutex> g (lock);
    const int id = next++;
    auto& m = members[id]; m.engine = e; m.name = "VITALS " + juce::String (id);
    if (watchers > 0) e->keepRunning (true);
    return id;
}
void Link::leave (int id) { std::lock_guard<std::mutex> g (lock); members.erase (id); }
void Link::setName (int id, const juce::String& n) { std::lock_guard<std::mutex> g (lock); auto it = members.find (id); if (it != members.end() && n.isNotEmpty()) it->second.name = n; }
juce::String Link::nameOf (int id) const { std::lock_guard<std::mutex> g (lock); auto it = members.find (id); return it != members.end() ? it->second.name : juce::String(); }
void Link::publish (int id, const std::array<float, kBands>& b, double atMs)
{
    std::lock_guard<std::mutex> g (lock); auto it = members.find (id);
    if (it != members.end()) { it->second.bands = b; it->second.at = atMs; }
}
std::vector<std::pair<int, juce::String>> Link::others (int id) const
{
    std::lock_guard<std::mutex> g (lock); std::vector<std::pair<int, juce::String>> o;
    for (auto& [k, m] : members) if (k != id) o.push_back ({ k, m.name });
    return o;
}
bool Link::read (int id, Member& out) const { std::lock_guard<std::mutex> g (lock); auto it = members.find (id); if (it == members.end()) return false; out = it->second; return true; }
int Link::idOf (const juce::String& n, int except) const { std::lock_guard<std::mutex> g (lock); for (auto& [k, m] : members) if (k != except && m.name == n) return k; return -1; }
void Link::watch (bool on)
{
    std::lock_guard<std::mutex> g (lock);
    watchers = std::max (0, watchers + (on ? 1 : -1));
    for (auto& [k, m] : members) if (m.engine != nullptr) m.engine->keepRunning (watchers > 0);
}
}
