// BRUNT's wordmark as outlines (traced from the logo artwork), so it is sharp at every window size.
// Generated: do not edit by hand.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace tui
{
inline constexpr float kLogoW = 801.0f, kLogoH = 278.0f;
inline juce::Path logoPath()
{
    static const float pts[] = {
        726.83f, 187.67f, 725.67f, 187.00f, 640.33f, 231.00f, 556.17f, 271.67f, 708.33f, 219.83f, 726.33f, 219.00f,
        226.50f, 180.67f, 177.00f, 218.50f, 225.50f, 218.83f,
        15.17f, 35.00f, 45.83f, 69.83f, 119.33f, 69.83f, 127.67f, 78.00f, 128.50f, 80.50f, 128.00f, 96.50f, 77.67f, 135.83f, 76.50f, 135.17f, 76.33f, 77.17f, 38.33f, 105.67f, 38.00f, 176.00f, 79.00f, 143.83f, 124.17f, 144.17f, 132.83f, 152.83f, 133.00f, 171.83f, 120.33f, 184.00f, 39.67f, 184.00f, 4.33f, 218.67f, 133.67f, 218.67f, 170.83f, 182.83f, 170.83f, 139.50f, 139.00f, 119.50f, 167.67f, 98.17f, 167.83f, 67.50f, 135.17f, 35.00f,
        796.50f, 34.67f, 664.50f, 35.00f, 639.00f, 68.33f, 639.17f, 69.83f, 720.83f, 70.33f, 686.00f, 101.83f, 686.50f, 194.67f, 711.33f, 176.67f, 726.83f, 163.50f, 726.67f, 70.50f, 769.33f, 69.83f,
        165.50f, 34.67f, 196.83f, 69.83f, 267.50f, 69.83f, 278.00f, 79.50f, 277.50f, 103.50f, 226.67f, 142.83f, 225.67f, 77.00f, 187.00f, 106.33f, 187.17f, 194.83f, 243.50f, 153.00f, 286.00f, 218.67f, 331.67f, 218.67f, 281.67f, 144.33f, 316.83f, 116.00f, 316.83f, 67.50f, 282.33f, 34.67f,
        372.50f, 33.33f, 332.83f, 69.83f, 333.00f, 181.50f, 361.33f, 211.33f, 404.50f, 178.50f, 384.00f, 178.17f, 372.83f, 166.50f,
        469.50f, 33.17f, 430.00f, 70.17f, 429.67f, 167.67f, 373.67f, 219.00f, 430.17f, 218.83f, 469.50f, 180.50f,
        627.50f, 32.67f, 589.00f, 69.33f, 589.17f, 143.33f, 518.00f, 33.50f, 487.83f, 64.67f, 487.50f, 218.83f, 525.83f, 218.67f, 526.17f, 114.33f, 593.67f, 218.33f, 627.83f, 218.33f,
    };
    static const int counts[] = { 6, 3, 25, 11, 16, 7, 6, 10 };
    juce::Path p; p.setUsingNonZeroWinding (false);          // (even-odd: a shape inside a shape is a hole)
    int at = 0;
    for (int n : counts)
    {
        p.startNewSubPath (pts[at * 2], pts[at * 2 + 1]);
        for (int i = 1; i < n; ++i) p.lineTo (pts[(at + i) * 2], pts[(at + i) * 2 + 1]);
        p.closeSubPath(); at += n;
    }
    return p;
}
}
