#pragma once
// VITALS: which renderer draws the windows. On Windows JUCE 8 draws with Direct2D (the GPU) by default; VITALS redraws
// many images and paths 30-60 times a second, and the software renderer is the steadier choice for that. The GPU one
// can be chosen in the ... menu ("Draw with the GPU"). Elsewhere there's only one renderer, and this does nothing.
#include <juce_gui_basics/juce_gui_basics.h>

namespace vt
{
inline void applyRenderer (juce::Component& c, bool gpu)
{
   #if JUCE_WINDOWS
    if (auto* p = c.getPeer())
    {
        const auto names = p->getAvailableRenderingEngines();
        int want = -1;
        for (int i = 0; i < names.size(); ++i) if (names[i].containsIgnoreCase (gpu ? "Direct2D" : "Software")) want = i;
        if (want >= 0 && p->getCurrentRenderingEngine() != want) p->setCurrentRenderingEngine (want);
    }
   #else
    juce::ignoreUnused (c, gpu);
   #endif
}
}
