#pragma once
// AZIMOTH room shapes: the floor plan of the room (walls standing straight up, a flat floor and ceiling).
// SHOEBOX is the plain box (the classic Vienna / Boston hall shape). The others follow how halls and venues are built:
//   FAN        : a fan-shaped auditorium, narrow at the stage, widening to the back (many 20th-century halls)
//   HORSESHOE  : the opera house: a curved back, straight sides, narrowing to the stage
//   VINEYARD   : the "vineyard" hall (Berlin Philharmonie and after): no two walls parallel, angled terraces
//   ARENA      : an oval: curved walls that gather the sound in places
// and the odd ones:
//   DOME       : a round room under a high ceiling (a rotunda): the curve focuses sound; the ceiling is flat in this version
//   L-SHAPE    : a room round a corner: a track in the other arm is heard through the room, dulled, not straight
//   CROSS      : a cruciform church: a long nave, a wide transept, high
//   HALLWAY    : long, narrow and low: the side walls flutter
//   TUNNEL     : longer and wider, a concrete tube (its arch is flat here)
//   STAIRWELL  : a small square footprint and very tall: the sound climbs
//   HEXAGON    : six equal walls, none facing the listener square on
//   PARKING GARAGE : wide and very low (its pillars aren't modelled)
// (the last five set their own size from the mode's: a HALLWAY in a HALL is still a hallway, only a grander one)
// Outlines are in a unit square (x right, y toward the FRONT, where azimuth 0 points), counter-clockwise; the listener sits at
// (0.5, 0.42). They're scaled to the mode's width and length (DOME: a circle of the same area).
#include <array>
#include <cmath>
#include <vector>
#include <string>
#include <cstdio>
#include <algorithm>

namespace az
{
enum Shape { ShoeBox = 0, Fan, Horseshoe, Vineyard, Arena, Dome, LShape, Cross, Hallway, Tunnel, Stairwell, Hexagon, Parking, Custom, kShapes };
inline const char* shapeName (int s)
{
    static const char* n[] = { "SHOEBOX", "FAN", "HORSESHOE", "VINEYARD", "ARENA", "DOME", "L-SHAPE", "CROSS", "HALLWAY", "TUNNEL", "STAIRWELL", "HEXAGON", "PARKING GARAGE", "CUSTOM" };
    return n[s];
}
constexpr int kMaxCorners = 16;

struct P2 { double x = 0, y = 0; bool operator== (const P2& o) const { return x == o.x && y == o.y; } };
// a drawn room (CUSTOM): its corners in the unit square (counter-clockwise), and each wall's material (the wall from corner i
// to corner i + 1; -1 = by the way it faces, as the factory shapes)
constexpr int kMaxPieces = 32, kCurvePieces = 6;
struct Outline
{
    // bends: how far each wall bows, as a share of its length: + outward (away from the room: a curved back wall, an apse;
    // it focuses), - inward (a convex bay or column face; it spreads the sound), 0 straight. At most +-0.5 (a half circle).
    std::vector<P2> pts; std::vector<int> mats; std::vector<float> bends;
    // the box it's drawn in, against the mode's (width, length, height): a drawing started from the DOME keeps the dome's
    // round, high box; one started from the HALLWAY its long, narrow one
    double sw = 1, sl = 1, sh = 1;
    bool operator== (const Outline& o) const { return pts == o.pts && mats == o.mats && bendsOr0() == o.bendsOr0() && sw == o.sw && sl == o.sl && sh == o.sh; }
    std::vector<float> bendsOr0() const { auto b = bends; b.resize (pts.size(), 0.0f); return b; }
    float bend (int i) const { return i < (int) bends.size() ? bends[(size_t) i] : 0.0f; }
    const char* problem() const;                       // why it can't be built (nullptr: it can)
    bool valid() const { return problem() == nullptr; }
};

inline std::vector<P2> shapeOutline (int s)
{
    constexpr double pi = 3.14159265358979323846;
    std::vector<P2> p;
    auto arc = [&] (double cx, double cy, double rx, double ry, double a0, double a1, int n)
    { for (int i = 0; i <= n; ++i) { const double a = a0 + (a1 - a0) * i / n; p.push_back ({ cx + rx * std::cos (a), cy + ry * std::sin (a) }); } };
    switch (s)
    {
        case Fan:       p = { { 0, 0 }, { 1, 0 }, { 0.78, 1 }, { 0.22, 1 } }; break;
        case Horseshoe: arc (0.5, 0.45, 0.5, 0.45, pi, 2 * pi, 8); p.push_back ({ 1, 0.85 }); p.push_back ({ 0.78, 1 }); p.push_back ({ 0.22, 1 }); p.push_back ({ 0, 0.85 }); break;
        case Vineyard:  p = { { 0.12, 0 }, { 0.86, 0.06 }, { 1, 0.52 }, { 0.8, 1 }, { 0.26, 0.94 }, { 0, 0.5 } }; break;
        case Arena:     arc (0.5, 0.5, 0.5, 0.5, -pi / 2, 1.5 * pi - 2 * pi / 14, 13); break;
        case Dome:      arc (0.5, 0.5, 0.5, 0.5, -pi / 2, 1.5 * pi - 2 * pi / 16, 15); break;
        case LShape:    p = { { 0, 0 }, { 1, 0 }, { 1, 0.55 }, { 0.42, 0.55 }, { 0.42, 1 }, { 0, 1 } }; break;
        case Hexagon:   arc (0.5, 0.5, 0.5, 0.5, -pi / 2, 1.5 * pi - pi / 3, 5); break;
        case Cross:     p = { { 0.32, 0 }, { 0.68, 0 }, { 0.68, 0.6 }, { 1, 0.6 }, { 1, 0.8 }, { 0.68, 0.8 }, { 0.68, 1 }, { 0.32, 1 },
                              { 0.32, 0.8 }, { 0, 0.8 }, { 0, 0.6 }, { 0.32, 0.6 } }; break;
        default:        p = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } }; break;
    }
    return p;
}
// ---- checks for a drawn room
inline bool segsCross (P2 a, P2 b, P2 c, P2 d)
{
    auto orient = [] (P2 p, P2 q, P2 r) { const double v = (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); return (v > 1e-12) - (v < -1e-12); };
    const int o1 = orient (a, b, c), o2 = orient (a, b, d), o3 = orient (c, d, a), o4 = orient (c, d, b);
    return o1 * o2 < 0 && o3 * o4 < 0;
}
inline double signedArea (const std::vector<P2>& p) { double a = 0; for (size_t i = 0; i < p.size(); ++i) { const auto& q = p[(i + 1) % p.size()]; a += p[i].x * q.y - q.x * p[i].y; } return 0.5 * a; }
inline bool insidePts (P2 p, const std::vector<P2>& o)
{
    bool in = false;
    for (size_t i = 0; i < o.size(); ++i) { const auto& a = o[i]; const auto& b = o[(i + 1) % o.size()]; if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) in = ! in; }
    return in;
}
// a room that can be built: 3..16 corners in the unit square, walls at least 2 % of the box long, no wall crossing another,
// the listener inside with room round it, and some floor (at least 4 % of the box)
// a wall's curve: the arc through its ends that bows `bend` x its length out (+) or in (-); its points from a to b, ends included
inline std::vector<P2> wallCurve (P2 a, P2 b, float bend, int pieces = kCurvePieces)
{
    std::vector<P2> v;
    const double dx = b.x - a.x, dy = b.y - a.y, len = std::hypot (dx, dy);
    if (std::abs (bend) < 1e-4 || len < 1e-9) { v.push_back (a); v.push_back (b); return v; }
    const double ox = dy / len, oy = -dx / len;                                  // outward: right of a -> b (the room is on the left)
    const double half = len / 2, as = std::abs (bend) * len, sg = bend > 0 ? 1.0 : -1.0;
    const double r = (half * half + as * as) / (2 * as);                           // the circle through both ends and the bulge
    for (int i = 0; i <= pieces; ++i)
    {   // along the chord, and out by the circle's height there
        const double t = (double) i / pieces, x = len * t;
        const double h = i == 0 || i == pieces ? 0.0 : std::sqrt (std::max (0.0, r * r - (x - half) * (x - half))) - (r - as);
        v.push_back ({ a.x + dx * t + ox * h * sg, a.y + dy * t + oy * h * sg });
    }
    return v;
}
// the room as the engine sees it: every curve as its pieces (each piece keeps its wall's material; straight walls as they are)
inline std::vector<P2> piecePoints (const Outline& o, std::vector<int>* mats = nullptr)
{
    std::vector<P2> v; const int n = (int) o.pts.size();
    for (int i = 0; i < n; ++i)
    {
        const auto c = wallCurve (o.pts[(size_t) i], o.pts[(size_t) ((i + 1) % n)], o.bend (i));
        for (size_t k = 0; k + 1 < c.size(); ++k) { v.push_back (c[k]); if (mats) mats->push_back (i < (int) o.mats.size() ? o.mats[(size_t) i] : -1); }
    }
    return v;
}
inline Outline pieces (const Outline& o) { Outline e; e.pts = piecePoints (o, &e.mats); return e; }
// a room that can be built: 3..16 corners (32 pieces with the curves) in the unit square, no wall crossing another, the
// listener inside with room round it, and some floor (at least 4 % of the box)
inline const char* Outline::problem() const
{
    const int n = (int) pts.size();
    if (n < 3) return "a room needs at least 3 corners";
    if (n > kMaxCorners) return "16 corners at most";
    if ((int) mats.size() != n) return "damaged drawing";
    for (int i = 0; i < n; ++i) { const auto& a = pts[(size_t) i]; const auto& b = pts[(size_t) ((i + 1) % n)]; if (std::hypot (b.x - a.x, b.y - a.y) < 0.02) return "two corners too close together"; }
    for (auto& b : bends) if (std::abs (b) > 0.5f + 1e-6f) return "a wall bends half a circle at most";
    std::vector<P2> p = piecePoints (*this);
    if ((int) p.size() > kMaxPieces) return "too many curves: 32 pieces at most (each curve is 6)";
    for (auto& q : p) if (q.x < -1e-6 || q.x > 1 + 1e-6 || q.y < -1e-6 || q.y > 1 + 1e-6) return "the room has to stay inside its box";
    const int m = (int) p.size();
    for (int i = 0; i < m; ++i)
        for (int j = i + 2; j < m; ++j)
        {
            if (i == 0 && j == m - 1) continue;
            if (segsCross (p[(size_t) i], p[(size_t) ((i + 1) % m)], p[(size_t) j], p[(size_t) ((j + 1) % m)])) return "walls can't cross";
        }
    if (signedArea (p) <= 0.04) return "the room is too small (or drawn inside out)";
    const P2 lis { 0.5, 0.42 };
    if (! insidePts (lis, p)) return "the listener has to stay inside";
    for (int i = 0; i < m; ++i)
    {   // the listener at least 3 % of the box from every wall
        const auto& a = p[(size_t) i]; const auto& b = p[(size_t) ((i + 1) % m)];
        const double sx = b.x - a.x, sy = b.y - a.y, u = std::max (0.0, std::min (1.0, ((lis.x - a.x) * sx + (lis.y - a.y) * sy) / std::max (1e-12, sx * sx + sy * sy)));
        if (std::hypot (lis.x - (a.x + u * sx), lis.y - (a.y + u * sy)) < 0.03) return "too close to the listener";
    }
    return nullptr;
}
// a factory shape as corners and curves (what EDIT starts from). The round ones are built from curved walls, so a DOME is
// 4 corners and 4 quarter circles (24 pieces), not 16 corners: a few drags reshape it.
inline Outline factoryOutline (int s)
{
    Outline o;
    auto add = [&] (double x, double y, float b) { o.pts.push_back ({ x, y }); o.mats.push_back (-1); o.bends.push_back (b); };
    const double r = 0.499, k = r * std::sqrt (0.5);                                 // (a hair inside the box)
    const float quarter = (float) ((r - k) / (2 * k));                               // a quarter circle's bend: its bulge over its chord
    switch (s)
    {
        case Dome: case Arena:                                                         // (ARENA: the same in an oval box)
            add (0.5 + k, 0.5 - k, quarter); add (0.5 + k, 0.5 + k, quarter); add (0.5 - k, 0.5 + k, quarter); add (0.5 - k, 0.5 - k, quarter); break;
        case Horseshoe:                                                                // the curved back in two, straight sides, the splay to the stage
            add (0.0, 0.45, 0.2f); add (0.5, 0.002, 0.2f); add (1.0, 0.45, 0); add (1.0, 0.85, 0); add (0.78, 1.0, 0); add (0.22, 1.0, 0); add (0.0, 0.85, 0); break;
        case Fan:                                                                      // a curved back wall, as most fan-shaped halls have
            add (0.0, 0.08, 0.075f); add (1.0, 0.08, 0); add (0.78, 1.0, 0); add (0.22, 1.0, 0); break;
        default:
            for (auto& p : shapeOutline (s)) add (p.x, p.y, 0);
            break;
    }
    return o;
}

// the outline a room uses: a factory shape's, or the drawn one (CUSTOM; a shoebox until one is drawn)
inline Outline outlineOf (int shape, const Outline& custom)
{
    if (shape == Custom && custom.valid()) return pieces (custom);
    return pieces (factoryOutline (shape == Custom ? ShoeBox : shape));
}
// written in a session / preset as "x,y,m;x,y,m;..."
inline std::string outlineText (const Outline& o)
{
    std::string s;
    if (o.sw != 1 || o.sl != 1 || o.sh != 1) { char b[80]; std::snprintf (b, sizeof b, "box=%.6f,%.6f,%.6f|", o.sw, o.sl, o.sh); s += b; }
    for (size_t i = 0; i < o.pts.size(); ++i) { char b[80]; std::snprintf (b, sizeof b, "%s%.6f,%.6f,%d,%.5f", i ? ";" : "", o.pts[i].x, o.pts[i].y, o.mats[i], o.bend ((int) i)); s += b; }
    return s;
}
inline Outline outlineFrom (const std::string& s)
{   // (x,y,m from 0.6's first drawings read as straight walls)
    Outline o; size_t i = 0;
    if (s.compare (0, 4, "box=") == 0)
    {
        double a = 1, b = 1, c = 1;
        if (std::sscanf (s.c_str() + 4, "%lf,%lf,%lf", &a, &b, &c) == 3 && a > 0.05 && b > 0.05 && c > 0.05 && a < 20 && b < 20 && c < 20) { o.sw = a; o.sl = b; o.sh = c; }
        const auto k = s.find ('|'); i = k == std::string::npos ? s.size() : k + 1;
    }
    while (i < s.size() && (int) o.pts.size() < kMaxCorners)
    {
        double x, y, b = 0; int m;
        const int got = std::sscanf (s.c_str() + i, "%lf,%lf,%d,%lf", &x, &y, &m, &b);
        if (got < 3) break;
        o.pts.push_back ({ x, y }); o.mats.push_back (m); o.bends.push_back ((float) b);
        const auto k = s.find (';', i); if (k == std::string::npos) break; i = k + 1;
    }
    return o;
}

// how a shape changes the mode's box (a drawing: by its own box) DOME is a circle of the same floor area and half again as high; CROSS a third higher
inline void shapeDims (int s, double& W, double& L, double& H)
{
    if (s == Dome) { const double d = std::sqrt (W * L); W = L = d; H *= 1.5; }
    if (s == Arena) { const double d = std::sqrt (W * L); W = d * 1.15; L = d / 1.15; }
    if (s == Cross) H *= 1.3;
    if (s == Hexagon) { const double d = std::sqrt (W * L); W = L = d; }
    if (s == Hallway) { const double k = L / 7.0; W = std::max (2.2, std::min (5.0, 2.4 * std::sqrt (k))); L = std::max (12.0, L * 1.3); H = std::min (H, 2.8 + 0.4 * std::sqrt (k)); }
    if (s == Tunnel) { W = std::max (4.0, std::min (10.0, W * 0.3)); L = std::max (30.0, L * 2.2); H = std::max (4.5, std::min (H, 7.0)); }
    if (s == Stairwell) { const double d = std::max (3.0, std::min (7.0, 0.3 * std::sqrt (W * L))); W = L = d; H = std::max (12.0, H * 2.5); }
    if (s == Parking) { W = std::max (30.0, W * 1.6); L = std::max (36.0, L * 1.5); H = 2.6; }
}

// ---- plan geometry
struct Wall { P2 a, b; double nx = 0, ny = 0; int side = 0; double len = 0; int mat = -1; };     // side: 0 left 1 right 2 back 3 front (for its material, unless mat)

inline P2 reflect (P2 p, const Wall& w)
{
    const double d = (p.x - w.a.x) * w.nx + (p.y - w.a.y) * w.ny;            // (n points into the room)
    return { p.x - 2 * d * w.nx, p.y - 2 * d * w.ny };
}
inline bool inFront (P2 p, const Wall& w) { return (p.x - w.a.x) * w.nx + (p.y - w.a.y) * w.ny > 1e-6; }
// segment p->q crosses wall w (strictly inside both); t: where along p->q
inline bool crosses (P2 p, P2 q, const Wall& w, double& t, double eps = 1e-7)
{
    const double rx = q.x - p.x, ry = q.y - p.y, sx = w.b.x - w.a.x, sy = w.b.y - w.a.y;
    const double den = rx * sy - ry * sx;
    if (std::abs (den) < 1e-12) return false;
    const double qx = w.a.x - p.x, qy = w.a.y - p.y;
    t = (qx * sy - qy * sx) / den;
    const double u = (qx * ry - qy * rx) / den;
    return t > eps && t < 1 - eps && u > -1e-9 && u < 1 + 1e-9;
}
inline bool blocked (P2 p, P2 q, const std::vector<Wall>& ws, int skipA, int skipB)
{
    double t;
    for (int i = 0; i < (int) ws.size(); ++i) if (i != skipA && i != skipB && crosses (p, q, ws[(size_t) i], t, 1e-6)) return true;
    return false;
}
inline bool inside (P2 p, const std::vector<Wall>& ws)
{
    bool in = false;
    for (auto& w : ws)
        if ((w.a.y > p.y) != (w.b.y > p.y) && p.x < (w.b.x - w.a.x) * (p.y - w.a.y) / (w.b.y - w.a.y) + w.a.x) in = ! in;
    return in;
}
// a point kept inside the room (at least `m` metres from every wall): outside, it goes to the nearest spot just inside
inline P2 keepInside (P2 p, const std::vector<Wall>& ws, double m)
{
    if (inside (p, ws))
    {
        for (int it = 0; it < 3; ++it)
            for (auto& w : ws)
            {
                const double sx = w.b.x - w.a.x, sy = w.b.y - w.a.y, u = std::max (0.0, std::min (1.0, ((p.x - w.a.x) * sx + (p.y - w.a.y) * sy) / (sx * sx + sy * sy)));
                const double cx = w.a.x + u * sx, cy = w.a.y + u * sy, d = (p.x - cx) * w.nx + (p.y - cy) * w.ny;
                if (u > 0 && u < 1 && d < m && d > -1e-9) { p.x += (m - d) * w.nx; p.y += (m - d) * w.ny; }
            }
        return p;
    }
    double best = 1e30; P2 q = p;
    for (auto& w : ws)
    {
        const double sx = w.b.x - w.a.x, sy = w.b.y - w.a.y, u = std::max (0.02, std::min (0.98, ((p.x - w.a.x) * sx + (p.y - w.a.y) * sy) / (sx * sx + sy * sy)));
        const P2 c { w.a.x + u * sx + m * w.nx, w.a.y + u * sy + m * w.ny };
        const double d = (c.x - p.x) * (c.x - p.x) + (c.y - p.y) * (c.y - p.y);
        if (d < best && inside (c, ws)) { best = d; q = c; }
    }
    return q;
}
// the walls of a plan scaled to W x L (counter-clockwise: the room is on each wall's left)
inline std::vector<Wall> planWalls (const Outline& ol, double W, double L)
{
    const auto& o = ol.pts;
    std::vector<Wall> ws;
    for (size_t i = 0; i < o.size(); ++i)
    {
        Wall w; w.a = { o[i].x * W, o[i].y * L }; const auto& n = o[(i + 1) % o.size()]; w.b = { n.x * W, n.y * L }; w.mat = i < ol.mats.size() ? ol.mats[i] : -1;
        const double dx = w.b.x - w.a.x, dy = w.b.y - w.a.y; w.len = std::sqrt (dx * dx + dy * dy);
        w.nx = -dy / w.len; w.ny = dx / w.len;                                   // inward normal (left of a -> b)
        // its material side: by where it faces (the normal points into the room, so a left wall's normal points right)
        w.side = std::abs (w.nx) >= std::abs (w.ny) ? (w.nx > 0 ? 0 : 1) : (w.ny > 0 ? 2 : 3);
        ws.push_back (w);
    }
    return ws;
}
inline double planArea (const std::vector<Wall>& ws) { double a = 0; for (auto& w : ws) a += w.a.x * w.b.y - w.b.x * w.a.y; return std::abs (a) * 0.5; }

// does a reflection path exist from source s off walls seq[0..n-1] to listener l? (each bounce on the wall itself, nothing in
// the way on any leg). The image is built source-side; the path is traced back from the listener.
inline bool pathOk (P2 s, P2 l, const int* seq, int n, const std::vector<Wall>& ws, P2* imageOut = nullptr)
{
    P2 im[4]; im[0] = s;
    for (int k = 0; k < n; ++k)
    {
        if (! inFront (im[k], ws[(size_t) seq[k]])) return false;
        im[k + 1] = reflect (im[k], ws[(size_t) seq[k]]);
    }
    if (imageOut != nullptr) *imageOut = im[n];
    P2 p = l; int from = -1;
    for (int k = n; k >= 1; --k)
    {
        const auto& w = ws[(size_t) seq[k - 1]];
        double t;
        if (! crosses (p, im[k], w, t, 1e-9)) return false;
        const P2 q { p.x + t * (im[k].x - p.x), p.y + t * (im[k].y - p.y) };
        if (blocked (p, q, ws, seq[k - 1], from)) return false;
        p = q; from = seq[k - 1];
    }
    return ! blocked (p, s, ws, from, -1);
}
} // namespace az
