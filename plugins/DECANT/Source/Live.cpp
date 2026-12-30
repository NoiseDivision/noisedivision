#include "Live.h"
#include <Eigen/Dense>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>

namespace dc::live
{
// ================================================================ reading the model files
// A small pickle reader for what PyTorch writes for a dictionary of tensors. It never runs anything from the file:
// the only "calls" it knows build a dictionary or a tensor description; anything else is kept as an opaque value.
namespace
{
struct Val;
using P = std::shared_ptr<Val>;
struct Val
{
    enum T { none, boolean, integer, real, str, tuple, list, dict, global, storage, tensor, mark, other } t = none;
    long long i = 0; double f = 0; std::string s, s2;               // global: module, name. storage: key, type
    std::vector<P> items; std::vector<std::pair<P, P>> kv;
    long long off = 0; std::vector<long long> size, stride;          // tensor (items[0] = its storage)
};
P mk (Val::T t) { auto v = std::make_shared<Val>(); v->t = t; return v; }

struct Pickle
{
    const unsigned char* p; size_t n, at = 0; std::string err;
    std::vector<P> stack; std::vector<size_t> marks; std::map<long long, P> memo;
    std::map<std::string, std::string> storageType;                 // key -> storage type, as the file names them
    bool need (size_t k) { if (at + k > n) { err = "the file ends early"; return false; } return true; }
    long long le (int bytes) { long long v = 0; for (int b = 0; b < bytes; ++b) v |= (long long) p[at + (size_t) b] << (8 * b); at += (size_t) bytes; return v; }
    P pop() { if (stack.empty()) { err = "bad pickle (stack)"; return mk (Val::none); } auto v = stack.back(); stack.pop_back(); return v; }
    std::vector<P> popMark()
    {   if (marks.empty()) { err = "bad pickle (mark)"; return {}; }
        const size_t m = marks.back(); marks.pop_back();
        std::vector<P> v (stack.begin() + (long) m, stack.end()); stack.resize (m); return v; }
    std::string line() { std::string s; while (at < n && p[at] != '\n') s += (char) p[at++]; ++at; return s; }

    P call (const P& fn, const P& args)
    {
        if (fn->t != Val::global) return mk (Val::other);
        const std::string f = fn->s + "." + fn->s2;
        if (f == "collections.OrderedDict" || f == "builtins.dict" || f == "__builtin__.dict") return mk (Val::dict);
        if ((f == "torch._utils._rebuild_tensor_v2" || f == "torch._utils._rebuild_tensor") && args->items.size() >= 4)
        {   auto t = mk (Val::tensor); t->items.push_back (args->items[0]); t->off = args->items[1]->i;
            for (auto& x : args->items[2]->items) t->size.push_back (x->i);
            for (auto& x : args->items[3]->items) t->stride.push_back (x->i);
            return t; }
        if (f == "torch._utils._rebuild_parameter" && ! args->items.empty()) return args->items[0];
        return mk (Val::other);
    }

    P run()
    {
        while (err.empty())
        {
            if (! need (1)) break;
            const unsigned char op = p[at++];
            switch (op)
            {
                case 0x80: if (need (1)) ++at; break;                                     // PROTO
                case 0x95: if (need (8)) at += 8; break;                                  // FRAME
                case '.': return stack.empty() ? mk (Val::none) : pop();                   // STOP
                case '(': marks.push_back (stack.size()); break;
                case '}': stack.push_back (mk (Val::dict)); break;
                case ']': stack.push_back (mk (Val::list)); break;
                case ')': stack.push_back (mk (Val::tuple)); break;
                case 0x8f: stack.push_back (mk (Val::other)); break;                      // EMPTY_SET
                case 't': { auto v = mk (Val::tuple); v->items = popMark(); stack.push_back (v); break; }
                case 0x85: case 0x86: case 0x87:
                {   const int k = op - 0x84; auto v = mk (Val::tuple); v->items.resize ((size_t) k);
                    for (int j = k - 1; j >= 0; --j) v->items[(size_t) j] = pop();
                    stack.push_back (v); break; }
                case 'q': if (need (1)) memo[le (1)] = stack.empty() ? mk (Val::none) : stack.back(); break;
                case 'r': if (need (4)) memo[le (4)] = stack.empty() ? mk (Val::none) : stack.back(); break;
                case 0x94: memo[(long long) memo.size()] = stack.empty() ? mk (Val::none) : stack.back(); break;
                case 'h': case 'j':
                {   if (! need (op == 'h' ? 1 : 4)) break;
                    const long long k = le (op == 'h' ? 1 : 4); auto it = memo.find (k);
                    if (it == memo.end()) { err = "bad pickle (memo)"; break; }
                    stack.push_back (it->second); break; }
                case 'J': { if (! need (4)) break; auto v = mk (Val::integer); v->i = (int) le (4); stack.push_back (v); break; }
                case 'K': { if (! need (1)) break; auto v = mk (Val::integer); v->i = le (1); stack.push_back (v); break; }
                case 'M': { if (! need (2)) break; auto v = mk (Val::integer); v->i = le (2); stack.push_back (v); break; }
                case 0x8a:                                                                 // LONG1
                {   if (! need (1)) break; const int k = (int) le (1); if (! need ((size_t) k)) break;
                    long long x = 0; for (int b = 0; b < k && b < 8; ++b) x |= (long long) p[at + (size_t) b] << (8 * b);
                    if (k > 0 && k < 8 && (p[at + (size_t) k - 1] & 0x80)) x -= 1LL << (8 * k);
                    at += (size_t) k; auto v = mk (Val::integer); v->i = x; stack.push_back (v); break; }
                case 'G':
                {   if (! need (8)) break; unsigned long long u = 0; for (int b = 0; b < 8; ++b) u = (u << 8) | p[at + (size_t) b];
                    at += 8; double d; std::memcpy (&d, &u, 8); auto v = mk (Val::real); v->f = d; stack.push_back (v); break; }
                case 'N': stack.push_back (mk (Val::none)); break;
                case 0x88: case 0x89: { auto v = mk (Val::boolean); v->i = op == 0x88; stack.push_back (v); break; }
                case 'X': case 0x8c: case 0x8d: case 'U': case 'T': case 'C': case 'B': case 0x8e:
                {   const int lb = (op == 0x8c || op == 'U' || op == 'C') ? 1 : (op == 0x8d || op == 0x8e) ? 8 : 4;
                    if (! need ((size_t) lb)) break; const long long k = le (lb);
                    if (k < 0 || ! need ((size_t) k)) { err = "the file ends early"; break; }
                    auto v = mk (Val::str); v->s.assign ((const char*) p + at, (size_t) k); at += (size_t) k; stack.push_back (v); break; }
                case 'c': { auto v = mk (Val::global); v->s = line(); v->s2 = line(); stack.push_back (v); break; }
                case 0x93: { auto nm = pop(), md = pop(); auto v = mk (Val::global); v->s = md->s; v->s2 = nm->s; stack.push_back (v); break; }
                case 'R': { auto args = pop(), fn = pop(); stack.push_back (call (fn, args)); break; }
                case 0x81: { pop(); pop(); stack.push_back (mk (Val::other)); break; }       // NEWOBJ
                case 'b': pop(); break;                                                      // BUILD: the state is not needed
                case 's': { auto v = pop(), k = pop(); if (! stack.empty()) stack.back()->kv.push_back ({ k, v }); break; }
                case 'u':
                {   auto items = popMark(); if (stack.empty()) { err = "bad pickle (dict)"; break; }
                    for (size_t j = 0; j + 1 < items.size(); j += 2) stack.back()->kv.push_back ({ items[j], items[j + 1] });
                    break; }
                case 'a': { auto v = pop(); if (! stack.empty()) stack.back()->items.push_back (v); break; }
                case 'e': { auto items = popMark(); if (! stack.empty()) for (auto& v : items) stack.back()->items.push_back (v); break; }
                case 0x90: popMark(); break;                                                 // ADDITEMS
                case 'Q':                                                                    // BINPERSID: a storage
                {   auto id = pop(); auto v = mk (Val::storage);
                    if (id->items.size() >= 5 && id->items[1]->t == Val::global && id->items[2]->t == Val::str)
                    {   v->s = id->items[2]->s; v->s2 = id->items[1]->s2; v->i = id->items[4]->i; storageType[v->s] = v->s2; }
                    else if (id->items.size() >= 5 && id->items[2]->t == Val::str) { v->s = id->items[2]->s; v->s2 = "?"; v->i = id->items[4]->i; storageType[v->s] = v->s2; }
                    stack.push_back (v); break; }
                case '0': pop(); break;
                case '1': popMark(); break;
                case '2': if (! stack.empty()) stack.push_back (stack.back()); break;
                default: { char b[64]; std::snprintf (b, sizeof b, "unknown pickle step 0x%02x", op); err = b; break; }
            }
        }
        return mk (Val::none);
    }
};

int elemSize (const std::string& type)
{
    if (type == "FloatStorage" || type == "IntStorage") return 4;
    if (type == "DoubleStorage" || type == "LongStorage") return 8;
    if (type == "HalfStorage" || type == "BFloat16Storage" || type == "ShortStorage") return 2;
    if (type == "ByteStorage" || type == "CharStorage" || type == "BoolStorage") return 1;
    return 0;
}
float toFloat (const unsigned char* b, const std::string& type)
{
    if (type == "FloatStorage") { float f; std::memcpy (&f, b, 4); return f; }
    if (type == "DoubleStorage") { double d; std::memcpy (&d, b, 8); return (float) d; }
    if (type == "LongStorage") { long long v; std::memcpy (&v, b, 8); return (float) v; }
    if (type == "IntStorage") { int v; std::memcpy (&v, b, 4); return (float) v; }
    if (type == "HalfStorage")
    {   const unsigned h = (unsigned) b[0] | ((unsigned) b[1] << 8); const int e = (int) ((h >> 10) & 31), m = (int) (h & 1023);
        const float s = (h & 0x8000) ? -1.0f : 1.0f;
        if (e == 0) return s * std::ldexp ((float) m, -24);
        if (e == 31) return m ? NAN : s * INFINITY;
        return s * std::ldexp ((float) (m | 1024), e - 25); }
    return 0;
}

// zip entries stored without compression (PyTorch writes them that way)
bool zipEntries (const std::vector<unsigned char>& z, std::map<std::string, std::pair<size_t, size_t>>& out, std::string& err)
{
    auto u16 = [&] (size_t a) { return (unsigned) z[a] | ((unsigned) z[a + 1] << 8); };
    auto u32 = [&] (size_t a) { return (unsigned long long) u16 (a) | ((unsigned long long) u16 (a + 2) << 16); };
    if (z.size() < 22) { err = "not a model file"; return false; }
    size_t e = z.size() - 22;
    for (; ; --e) { if (u32 (e) == 0x06054b50) break; if (e == 0 || z.size() - e > 70000) { err = "damaged zip"; return false; } }
    unsigned long long count = u16 (e + 10), cd = u32 (e + 16);
    if (cd == 0xffffffffULL || count == 0xffff)                                            // zip64
    {   if (e < 20 || u32 (e - 20) != 0x07064b50) { err = "damaged zip"; return false; }
        const unsigned long long z64 = u32 (e - 12) | (u32 (e - 8) << 32);
        if (z64 + 56 > z.size() || u32 ((size_t) z64) != 0x06064b50) { err = "damaged zip"; return false; }
        count = u32 ((size_t) z64 + 32) | (u32 ((size_t) z64 + 36) << 32); cd = u32 ((size_t) z64 + 48) | (u32 ((size_t) z64 + 52) << 32); }
    size_t at = (size_t) cd;
    for (unsigned long long k = 0; k < count; ++k)
    {
        if (at + 46 > z.size() || u32 (at) != 0x02014b50) { err = "damaged zip"; return false; }
        const unsigned method = u16 (at + 10); unsigned long long csize = u32 (at + 20), usize = u32 (at + 24), local = u32 (at + 42);
        const size_t nl = u16 (at + 28), xl = u16 (at + 30), cl = u16 (at + 32);
        std::string name ((const char*) &z[at + 46], nl);
        for (size_t x = at + 46 + nl; x + 4 <= at + 46 + nl + xl; )                          // zip64 sizes
        {   const unsigned id = u16 (x), sz = u16 (x + 2); size_t q = x + 4;
            if (id == 1) { if (usize == 0xffffffffULL) { usize = u32 (q) | (u32 (q + 4) << 32); q += 8; }
                           if (csize == 0xffffffffULL) { csize = u32 (q) | (u32 (q + 4) << 32); q += 8; }
                           if (local == 0xffffffffULL) { local = u32 (q) | (u32 (q + 4) << 32); } }
            x += 4 + sz; }
        at += 46 + nl + xl + cl;
        if (method != 0) { err = "compressed model files can't be read"; return false; }
        if (local + 30 > z.size()) { err = "damaged zip"; return false; }
        const size_t data = (size_t) local + 30 + u16 ((size_t) local + 26) + u16 ((size_t) local + 28);
        if (data + csize > z.size()) { err = "damaged zip"; return false; }
        out[name] = { data, (size_t) csize };
    }
    return true;
}
}

bool readTorchFile (const std::string& path, std::map<std::string, Tensor>& out, std::string& err)
{
    std::ifstream f (path, std::ios::binary);
    if (! f) { err = "the file can't be opened"; return false; }
    std::vector<unsigned char> b ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
    if (b.size() < 16) { err = "not a model file"; return false; }

    P root; std::map<std::string, std::string> types; std::map<std::string, std::pair<size_t, size_t>> where;   // storage key -> bytes
    if (b[0] == 'P' && b[1] == 'K')                                                         // the zip format
    {
        std::map<std::string, std::pair<size_t, size_t>> ent;
        if (! zipEntries (b, ent, err)) return false;
        std::string pkl, prefix;
        for (auto& [name, r] : ent) if (name.size() >= 8 && name.compare (name.size() - 8, 8, "data.pkl") == 0) { pkl = name; prefix = name.substr (0, name.size() - 8); }
        if (pkl.empty()) { err = "not a model file"; return false; }
        Pickle pk { b.data() + ent[pkl].first, ent[pkl].second };
        root = pk.run(); if (! pk.err.empty()) { err = pk.err; return false; }
        types = pk.storageType;
        for (auto& [key, ty] : types)
        {   auto it = ent.find (prefix + "data/" + key);
            if (it == ent.end()) { err = "a weight is missing from the file"; return false; }
            where[key] = it->second; }
    }
    else if (b[0] == 0x80)                                                                  // the older format: several pickles in a row
    {
        size_t at = 0;
        for (int k = 0; k < 3; ++k) { Pickle pk { b.data() + at, b.size() - at }; pk.run(); if (! pk.err.empty()) { err = pk.err; return false; } at += pk.at; }
        Pickle main { b.data() + at, b.size() - at }; root = main.run(); if (! main.err.empty()) { err = main.err; return false; } at += main.at;
        types = main.storageType;
        Pickle keys { b.data() + at, b.size() - at }; auto kl = keys.run(); if (! keys.err.empty()) { err = keys.err; return false; } at += keys.at;
        for (auto& k : kl->items)
        {   if (at + 8 > b.size()) { err = "the file ends early"; return false; }
            long long cnt = 0; std::memcpy (&cnt, &b[at], 8); at += 8;
            const int es = elemSize (types[k->s]); if (es == 0 || cnt < 0) { err = "a weight has a type DECANT can't read"; return false; }
            if (at + (size_t) cnt * (size_t) es > b.size()) { err = "the file ends early"; return false; }
            where[k->s] = { at, (size_t) cnt * (size_t) es }; at += (size_t) cnt * (size_t) es; }
    }
    else { err = "not a model file"; return false; }

    if (root->t != Val::dict) { err = "not a model file (no weights)"; return false; }
    for (auto& [k, v] : root->kv)
    {
        if (k->t != Val::str || v->t != Val::tensor || v->items.empty() || v->items[0]->t != Val::storage) continue;
        const auto& stg = *v->items[0]; const auto ty = types[stg.s]; const int es = elemSize (ty);
        auto it = where.find (stg.s); if (it == where.end() || es == 0) continue;
        Tensor t; t.shape = v->size; long long n = 1; for (auto d : t.shape) n *= d;
        t.data.resize ((size_t) std::max (0LL, n));
        const size_t avail = it->second.second / (size_t) es;
        std::vector<long long> idx (t.shape.size(), 0);
        for (long long j = 0; j < n; ++j)
        {   long long e = v->off; for (size_t d = 0; d < idx.size(); ++d) e += idx[d] * (d < v->stride.size() ? v->stride[d] : 0);
            if (e < 0 || (size_t) e >= avail) { err = "a weight points outside the file"; return false; }
            t.data[(size_t) j] = toFloat (&b[it->second.first + (size_t) e * (size_t) es], ty);
            for (int d = (int) idx.size() - 1; d >= 0; --d) { if (++idx[(size_t) d] < t.shape[(size_t) d]) break; idx[(size_t) d] = 0; } }
        out[k->s] = std::move (t);
    }
    return true;
}

// ================================================================ the network (one stem)
using Mat = Eigen::MatrixXf; using Vec = Eigen::VectorXf;
static constexpr int kBins = 2049, kIn = 1487, kHid = 512, kCell = 256;
struct Net
{
    Vec inMean, inScale, outMean, outScale;
    Mat fc1, fc2, fc3; Vec a1, b1, a2, b2, a3, b3;
    struct Layer { Mat wih, whh; Vec b; } lstm[3][2];
};

static bool take (std::map<std::string, Tensor>& w, const std::string& name, std::vector<long long> shape, Mat* m, Vec* v, std::string& err)
{
    auto it = w.find (name);
    if (it == w.end() || it->second.shape != shape) { err = "the file isn't one of the four live model files (" + name + ")"; return false; }
    const auto& d = it->second.data;
    if (m != nullptr) *m = Eigen::Map<const Eigen::Matrix<float, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>> (d.data(), (long) shape[0], (long) shape[1]);
    if (v != nullptr) *v = Eigen::Map<const Vec> (d.data(), (long) shape[0]);
    return true;
}
static bool netFrom (std::map<std::string, Tensor>& w, Net& n, std::string& err)
{
    bool ok = take (w, "input_mean", { kIn }, nullptr, &n.inMean, err) && take (w, "input_scale", { kIn }, nullptr, &n.inScale, err)
           && take (w, "output_mean", { kBins }, nullptr, &n.outMean, err) && take (w, "output_scale", { kBins }, nullptr, &n.outScale, err)
           && take (w, "fc1.weight", { kHid, 2 * kIn }, &n.fc1, nullptr, err) && take (w, "fc2.weight", { kHid, 2 * kHid }, &n.fc2, nullptr, err)
           && take (w, "fc3.weight", { 2 * kBins, kHid }, &n.fc3, nullptr, err);
    if (! ok) return false;
    for (int k = 1; k <= 3; ++k)                                     // batch norms folded into a scale and a shift
    {
        const std::string p = "bn" + std::to_string (k) + "."; const long long sz = k == 3 ? 2 * kBins : kHid;
        Vec g, bb, rm, rv;
        if (! (take (w, p + "weight", { sz }, nullptr, &g, err) && take (w, p + "bias", { sz }, nullptr, &bb, err)
               && take (w, p + "running_mean", { sz }, nullptr, &rm, err) && take (w, p + "running_var", { sz }, nullptr, &rv, err))) return false;
        Vec a = g.array() / (rv.array() + 1e-5f).sqrt(); Vec s = bb.array() - rm.array() * a.array();
        if (k == 1) { n.a1 = a; n.b1 = s; } else if (k == 2) { n.a2 = a; n.b2 = s; } else { n.a3 = a; n.b3 = s; }
    }
    for (int l = 0; l < 3; ++l) for (int d = 0; d < 2; ++d)
    {
        const std::string sfx = "_l" + std::to_string (l) + (d ? "_reverse" : "");
        Vec bi, bh; auto& L = n.lstm[l][d];
        if (! (take (w, "lstm.weight_ih" + sfx, { 4 * kCell, kHid }, &L.wih, nullptr, err) && take (w, "lstm.weight_hh" + sfx, { 4 * kCell, kCell }, &L.whh, nullptr, err)
               && take (w, "lstm.bias_ih" + sfx, { 4 * kCell }, nullptr, &bi, err) && take (w, "lstm.bias_hh" + sfx, { 4 * kCell }, nullptr, &bh, err))) return false;
        L.b = bi + bh;
    }
    return true;
}

Model::Model() = default;
Model::~Model() = default;

bool Model::load (const std::array<std::string, kStemsLive>& paths, std::string& err)
{
    ok = false;
    static const char* words[kStemsLive] = { "drums", "bass", "other", "vocals" };
    std::array<std::unique_ptr<Net>, kStemsLive> got;
    for (int k = 0; k < kStemsLive; ++k)
    {
        std::map<std::string, Tensor> w;
        if (! readTorchFile (paths[(size_t) k], w, err)) { err = std::string (words[k]) + ": " + err; return false; }
        got[(size_t) k] = std::make_unique<Net>();
        if (! netFrom (w, *got[(size_t) k], err)) { err = std::string (words[k]) + ": " + err; return false; }
    }
    const auto& p0 = paths[0]; const auto slash = p0.find_last_of ("/\\");
    const std::string d = slash == std::string::npos ? std::string (".") : p0.substr (0, slash);
    net = std::move (got); dir = d; ok = true;
    return true;
}

// ================================================================ streaming
void Stream::fft (std::vector<std::complex<float>>& a, bool inverse) const
{
    const int n = nfft;
    for (int i = 0; i < n; ++i) if (i < rev[(size_t) i]) std::swap (a[(size_t) i], a[(size_t) rev[(size_t) i]]);
    for (int len = 2; len <= n; len <<= 1)
    {
        const int half = len >> 1, step = n / len;
        for (int i = 0; i < n; i += len)
            for (int j = 0; j < half; ++j)
            {   auto w = tw[(size_t) (j * step)]; if (inverse) w = std::conj (w);
                const auto u = a[(size_t) (i + j)], v = a[(size_t) (i + j + half)] * w;
                a[(size_t) (i + j)] = u + v; a[(size_t) (i + j + half)] = u - v; }
    }
}

void Stream::prepare (const Model& m, double sampleRate, int blk, int ahd)
{
    model = &m; sr = sampleRate; block = std::max (1, blk); ahead = std::max (0, ahd);
    // the model hears 4096-point frames at 44.1 kHz: at other rates the frame keeps about the same length in time
    nfft = 4096; while (sr > 44100 * 1.414 * (nfft / 4096.0) && nfft < 16384) nfft *= 2;
    while (sr < 44100 / 1.414 * (nfft / 4096.0) && nfft > 1024) nfft /= 2;
    hop = nfft / 4;
    win.resize ((size_t) nfft); for (int i = 0; i < nfft; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * 3.14159265358979323846 * i / nfft));
    tw.resize ((size_t) nfft / 2); for (int i = 0; i < nfft / 2; ++i) tw[(size_t) i] = std::polar (1.0f, (float) (-2 * 3.14159265358979323846 * i / nfft));
    rev.assign ((size_t) nfft, 0); int bits = 0; while ((1 << bits) < nfft) ++bits;
    for (int i = 0; i < nfft; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
    reset();
}

void Stream::reset()
{
    inBuf.assign ((size_t) (nfft - hop) * 2, 0.0f);
    frames.clear();
    for (auto& c : cache) { c.z.clear(); c.gf.clear(); c.gb.clear(); c.hf.clear(); c.h1.assign (kCell, 0.0f); c.c1.assign (kCell, 0.0f); }
    for (auto& f : fwd) for (int l = 0; l < 3; ++l) { f.h[l].assign (kCell, 0.0f); f.c[l].assign (kCell, 0.0f); }
    for (auto& b : bwd) b.set = false;
    ola.assign ((size_t) nfft * 2 * kStemsLive, 0.0f);
    outQ.clear(); dropped = 0; pic.clear();
}

long Stream::latency() const { return (long) (block + ahead) * hop + (nfft - hop); }

// the model's input: each channel's magnitudes at the model's own bins (10.77 Hz apart), the first 1487 of them
void Stream::featuresOf (Frame& f) const
{
    const double perHost = sr / nfft, perModel = 44100.0 / 4096; const float scale = 4096.0f / (float) nfft;
    f.feat.resize ((size_t) 2 * kBins);
    for (int c = 0; c < 2; ++c)
        for (int j = 0; j < kBins; ++j)
        {   const double q = j * perModel / perHost; const int a = (int) q; const float fr = (float) (q - a);
            const int top = nfft / 2;
            const float m0 = std::abs (f.X[c][(size_t) std::min (a, top)]), m1 = std::abs (f.X[c][(size_t) std::min (a + 1, top)]);
            f.feat[(size_t) (c * kBins + j)] = scale * (m0 + fr * (m1 - m0)); }
}

void Stream::feed (const float* in, int n)
{
    if (model == nullptr || ! model->loaded()) return;
    inBuf.insert (inBuf.end(), in, in + 2 * (size_t) n);
    size_t at = 0; std::vector<std::complex<float>> z ((size_t) nfft);
    while (inBuf.size() - at >= (size_t) nfft * 2)
    {
        for (int i = 0; i < nfft; ++i) z[(size_t) i] = { inBuf[at + 2 * (size_t) i] * win[(size_t) i], inBuf[at + 2 * (size_t) i + 1] * win[(size_t) i] };
        fft (z, false);
        Frame f; f.X[0].resize ((size_t) nfft / 2 + 1); f.X[1].resize ((size_t) nfft / 2 + 1);
        for (int k = 0; k <= nfft / 2; ++k)                           // both channels from one transform
        {   const auto a = z[(size_t) k], b = std::conj (z[(size_t) ((nfft - k) % nfft)]);
            f.X[0][(size_t) k] = 0.5f * (a + b); f.X[1][(size_t) k] = std::complex<float> (0, -0.5f) * (a - b); }
        featuresOf (f);
        frames.push_back (std::move (f));
        at += (size_t) hop * 2;
        while ((int) frames.size() >= block + ahead) runBlock (block, false);
    }
    inBuf.erase (inBuf.begin(), inBuf.begin() + (long) at);
}

static inline float sigm (float x) { return 1.0f / (1.0f + std::exp (-x)); }

// the helpers that work out the stems side by side (one each where the computer has the cores)
struct Stream::Pool
{
    explicit Pool (int helpers)
    {   for (int i = 0; i < helpers; ++i) th.emplace_back ([this, i] { loop (i + 1); }); }
    ~Pool()
    {   { std::lock_guard<std::mutex> g (m); quit = true; } cv.notify_all();
        for (auto& t : th) t.join(); }
    int ways() const { return (int) th.size() + 1; }
    void run (const std::function<void (int)>& f)                   // f (0 .. ways - 1), all at once; returns when all are done
    {   { std::lock_guard<std::mutex> g (m); job = &f; ++gen; left = (int) th.size(); } cv.notify_all();
        f (0);
        std::unique_lock<std::mutex> g (m); done.wait (g, [this] { return left == 0; }); job = nullptr; }
private:
    void loop (int id)
    {   long long seen = 0;
        for (;;)
        {   const std::function<void (int)>* f = nullptr;
            {   std::unique_lock<std::mutex> g (m); cv.wait (g, [&] { return quit || gen != seen; });
                if (quit) return; seen = gen; f = job; }
            (*f) (id);
            {   std::lock_guard<std::mutex> g (m); --left; } done.notify_one(); } }
    std::vector<std::thread> th; std::mutex m; std::condition_variable cv, done;
    const std::function<void (int)>* job = nullptr; long long gen = 0; int left = 0; bool quit = false;
};
Stream::Stream() = default;
Stream::~Stream() = default;

void Stream::runBlock (int count, bool toEnd)
{
    const int W = toEnd ? (int) frames.size() : std::min ((int) frames.size(), count + ahead);
    count = std::min (count, W);
    if (count <= 0) return;
    std::array<Mat, kStemsLive> outM;
    auto cell = [] (Vec& g, Vec& h, Vec& c)
    {   for (int u = 0; u < kCell; ++u)
        {   const float ig = sigm (g[u]), fg = sigm (g[kCell + u]), gg = std::tanh (g[2 * kCell + u]), og = sigm (g[3 * kCell + u]);
            c[u] = fg * c[u] + ig * gg; h[u] = og * std::tanh (c[u]); } };
    auto one = [&] (int s)
    {
        const Net& n = *model->net[(size_t) s];
        Cache& C = cache[s];
        const int have = (int) C.z.size() / kHid;
        if (have < W)                                                  // per frame and kept while it waits: the first layer, and what the
        {   Mat X (2 * kIn, W - have);                                  // first recurrent layer takes from it in both directions
            for (int t = have; t < W; ++t) for (int c = 0; c < 2; ++c) for (int j = 0; j < kIn; ++j)
                X (c * kIn + j, t - have) = (frames[(size_t) t].feat[(size_t) (c * kBins + j)] + n.inMean[j]) * n.inScale[j];
            Mat Z = n.fc1 * X;
            Z = ((Z.array().colwise() * n.a1.array()).colwise() + n.b1.array()).tanh();
            Mat Gf = n.lstm[0][0].wih * Z; Gf.colwise() += n.lstm[0][0].b;
            Mat Gb = n.lstm[0][1].wih * Z; Gb.colwise() += n.lstm[0][1].b;
            C.z.insert (C.z.end(), Z.data(), Z.data() + Z.size());
            C.gf.insert (C.gf.end(), Gf.data(), Gf.data() + Gf.size());
            C.gb.insert (C.gb.end(), Gb.data(), Gb.data() + Gb.size()); }
        const Eigen::Map<const Mat> X0 (C.z.data(), kHid, W), G1f (C.gf.data(), 4 * kCell, W), G1b (C.gb.data(), 4 * kCell, W);
        Vec g (4 * kCell);
        // the first layer forwards: exact from the start, so a frame is worked out once and kept
        {   Vec h = Eigen::Map<const Vec> (C.h1.data(), kCell), c = Eigen::Map<const Vec> (C.c1.data(), kCell);
            for (int t = (int) C.hf.size() / kCell; t < W; ++t)
            {   g.noalias() = G1f.col (t); g.noalias() += n.lstm[0][0].whh * h; cell (g, h, c);
                C.hf.insert (C.hf.end(), h.data(), h.data() + kCell); }
            std::copy (h.data(), h.data() + kCell, C.h1.begin()); std::copy (c.data(), c.data() + kCell, C.c1.begin()); }
        Mat in (2 * kCell, W), Hf (kCell, W), Hb (kCell, W);
        in.topRows (kCell) = Eigen::Map<const Mat> (C.hf.data(), kCell, W);
        for (int l = 0; l < 3; ++l)
        {
            for (int d = 0; d < 2; ++d)
            {
                if (l == 0 && d == 0) continue;                             // (done above)
                const auto& L = n.lstm[l][d];
                Mat Gm; if (l > 0) { Gm = L.wih * in; Gm.colwise() += L.b; }
                Vec h = Vec::Zero (kCell), c = Vec::Zero (kCell);
                if (d == 0) { h = Eigen::Map<const Vec> (fwd[s].h[l].data(), kCell); c = Eigen::Map<const Vec> (fwd[s].c[l].data(), kCell); }
                else if (! toEnd && recycle && bwd[s].set) { h = Eigen::Map<const Vec> (bwd[s].h[l].data(), kCell); c = Eigen::Map<const Vec> (bwd[s].c[l].data(), kCell); }
                const int steps = d == 0 && l == 2 ? count : W;                // the last layer forwards: only the frames that come out now
                for (int k = 0; k < steps; ++k)
                {
                    const int t = d == 0 ? k : W - 1 - k;
                    if (l == 0) g.noalias() = G1b.col (t); else g.noalias() = Gm.col (t);
                    g.noalias() += L.whh * h; cell (g, h, c);
                    (d == 0 ? Hf : Hb).col (t) = h;
                    if (d == 0 && t == count - 1)                           // the next block carries on from here
                    {   std::copy (h.data(), h.data() + kCell, fwd[s].h[l].begin()); std::copy (c.data(), c.data() + kCell, fwd[s].c[l].begin()); }
                    if (d == 1 && t == std::min (count, W - 1))                // the backward state where the next block's look-ahead ends
                    {   bwd[s].h[l].assign (h.data(), h.data() + kCell); bwd[s].c[l].assign (c.data(), c.data() + kCell); }
                }
            }
            if (l == 0) in.bottomRows (kCell) = Hb;
            else { if (l == 2) Hf.rightCols (W - count).setZero(); Mat next (2 * kCell, W); next << Hf, Hb; in.swap (next); }
        }
        bwd[s].set = true;
        Mat Y (2 * kHid, count); Y << X0.leftCols (count), in.leftCols (count);
        Mat A = n.fc2 * Y; A = ((A.array().colwise() * n.a2.array()).colwise() + n.b2.array()).max (0.0f);
        Mat B = n.fc3 * A; B = (B.array().colwise() * n.a3.array()).colwise() + n.b3.array();
        for (int c = 0; c < 2; ++c)
            B.middleRows (c * kBins, kBins) = ((B.middleRows (c * kBins, kBins).array().colwise() * n.outScale.array()).colwise() + n.outMean.array()).max (0.0f);
        outM[(size_t) s] = std::move (B);
        C.z.erase (C.z.begin(), C.z.begin() + (long) count * kHid);
        C.gf.erase (C.gf.begin(), C.gf.begin() + (long) count * 4 * kCell);
        C.gb.erase (C.gb.begin(), C.gb.begin() + (long) count * 4 * kCell);
        C.hf.erase (C.hf.begin(), C.hf.begin() + (long) count * kCell);
    };
    if (pool == nullptr)
    {   const int hw = (int) std::thread::hardware_concurrency();
        pool = std::make_unique<Pool> (std::max (1, std::min (kStemsLive - 1, hw - 1))); }
    const int ways = pool->ways();
    const std::function<void (int)> job = [&] (int id) { for (int s = id; s < kStemsLive; s += ways) one (s); };
    pool->run (job);
    std::vector<float> masks[kStemsLive];
    for (int t = 0; t < count; ++t)
    {
        const auto& f = frames[(size_t) t];
        for (auto& m : masks) m.resize ((size_t) 2 * kBins);
        if (refine)
        {   for (int s = 0; s < kStemsLive; ++s) for (int i = 0; i < 2 * kBins; ++i) masks[s][(size_t) i] = outM[(size_t) s] (i, t) * f.feat[(size_t) i];   // each stem's magnitude
            synthRefined (f, masks); continue; }
        for (int i = 0; i < 2 * kBins; ++i)                           // each stem's share of the power at each bin
        {   float v[kStemsLive], sum = 0;
            for (int s = 0; s < kStemsLive; ++s) { const float e = outM[(size_t) s] (i, t) * f.feat[(size_t) i]; v[s] = e * e; sum += v[s]; }
            for (int s = 0; s < kStemsLive; ++s) masks[s][(size_t) i] = sum > 1e-20f ? v[s] / sum : 0.25f; }
        synth (f, masks);
    }
    frames.erase (frames.begin(), frames.begin() + count);
}

void Stream::synth (const Frame& f, const std::vector<float> masks[kStemsLive])
{
    const double perHost = sr / nfft, perModel = 44100.0 / 4096;
    std::vector<std::complex<float>> z ((size_t) nfft);
    const int half = nfft / 2;
    for (int s = 0; s < kStemsLive; ++s)
    {
        for (int k = 0; k <= half; ++k)
        {   const double q = std::min ((double) (kBins - 1), k * perHost / perModel); const int a = std::min ((int) q, kBins - 2); const float fr = (float) (q - a);
            float m[2]; for (int c = 0; c < 2; ++c) { const float m0 = masks[s][(size_t) (c * kBins + a)], m1 = masks[s][(size_t) (c * kBins + a + 1)]; m[c] = m0 + fr * (m1 - m0); }
            const auto A = f.X[0][(size_t) k] * m[0], B = f.X[1][(size_t) k] * m[1];
            z[(size_t) k] = A + std::complex<float> (0, 1) * B;
            if (k > 0 && k < half) z[(size_t) (nfft - k)] = std::conj (A) + std::complex<float> (0, 1) * std::conj (B); }
        fft (z, true);
        const float g = 1.0f / ((float) nfft * 1.5f);                 // (the hann windows, squared, overlap to 1.5)
        for (int i = 0; i < nfft; ++i)
        {   ola[(size_t) i * 8 + (size_t) (2 * s)] += z[(size_t) i].real() * win[(size_t) i] * g;
            ola[(size_t) i * 8 + (size_t) (2 * s + 1)] += z[(size_t) i].imag() * win[(size_t) i] * g; }
    }
    const long skip = std::min<long> (hop, (long) (nfft - hop) - dropped);    // the padding in front is not output
    if (skip > 0) dropped += skip;
    outQ.insert (outQ.end(), ola.begin() + (long) std::max (0L, skip) * 8, ola.begin() + (long) hop * 8);
    ola.erase (ola.begin(), ola.begin() + (long) hop * 8); ola.resize ((size_t) nfft * 8, 0.0f);
}

// The stems refined by where they sit between the speakers (one round of the usual multichannel Wiener filter): the
// model's magnitudes, with the song's phase, give each stem a power and a 2 x 2 stereo picture per frequency (its picture
// averaged over the last few seconds, as the frames come); then each stem takes, at each bin, the part of the song that
// its power and picture explain. A stem panned somewhere gives back what the plain share wrongly took from the others.
void Stream::synthRefined (const Frame& f, const std::vector<float> mag[kStemsLive])
{
    const double perHost = sr / nfft, perModel = 44100.0 / 4096;
    const int half = nfft / 2;
    if ((int) pic.size() != (half + 1) * kStemsLive) pic.assign ((size_t) ((half + 1) * kStemsLive), Picture {});
    std::array<std::vector<std::complex<float>>, kStemsLive> z;
    for (auto& v : z) v.assign ((size_t) nfft, {});
    for (int k = 0; k <= half; ++k)
    {
        const double q = std::min ((double) (kBins - 1), k * perHost / perModel); const int a = std::min ((int) q, kBins - 2); const double fr = q - a;
        const std::complex<double> x0 = f.X[0][(size_t) k], x1 = f.X[1][(size_t) k];
        const double ax0 = std::abs (x0), ax1 = std::abs (x1);
        const std::complex<double> u0 = ax0 > 1e-20 ? x0 / ax0 : 1.0, u1 = ax1 > 1e-20 ? x1 / ax1 : 1.0;
        double v[kStemsLive]; double r00[kStemsLive], r11[kStemsLive]; std::complex<double> r01[kStemsLive];
        double c00 = 0, c11 = 0; std::complex<double> c01 = 0;
        for (int s = 0; s < kStemsLive; ++s)
        {   double m[2]; for (int c = 0; c < 2; ++c) { const double m0 = mag[s][(size_t) (c * kBins + a)], m1 = mag[s][(size_t) (c * kBins + a + 1)]; m[c] = m0 + fr * (m1 - m0); }
            const std::complex<double> y0 = m[0] * u0, y1 = m[1] * u1;       // the model's first guess, with the song's phase
            v[s] = 0.5 * (m[0] * m[0] + m[1] * m[1]);
            Picture& P = pic[(size_t) (k * kStemsLive + s)];
            P.r00 = picKeep * P.r00 + std::norm (y0); P.r11 = picKeep * P.r11 + std::norm (y1); P.r01 = picKeep * P.r01 + y0 * std::conj (y1); P.w = picKeep * P.w + v[s];
            const double w = P.w + 1e-20, tr = (P.r00 + P.r11) / w;
            r00[s] = P.r00 / w + 1e-6 * tr + 1e-12; r11[s] = P.r11 / w + 1e-6 * tr + 1e-12; r01[s] = P.r01 / w;
            c00 += v[s] * r00[s]; c11 += v[s] * r11[s]; c01 += v[s] * r01[s]; }
        const double reg = 1e-9 * (c00 + c11) + 1e-20; c00 += reg; c11 += reg;
        const double det = c00 * c11 - std::norm (c01);
        // C^-1 = [c11, -c01; -conj(c01), c00] / det (nothing there at all: each stem a quarter of the song)
        const bool none = det <= 1e-30;
        const double i00 = none ? 0 : c11 / det, i11 = none ? 0 : c00 / det; const std::complex<double> i01 = none ? 0.0 : -c01 / det, i10 = none ? 0.0 : -std::conj (c01) / det;
        const std::complex<double> w0 = i00 * x0 + i01 * x1, w1 = i10 * x0 + i11 * x1;          // C^-1 x
        for (int s = 0; s < kStemsLive; ++s)
        {   const std::complex<double> y0 = none ? 0.25 * x0 : v[s] * (r00[s] * w0 + r01[s] * w1), y1 = none ? 0.25 * x1 : v[s] * (std::conj (r01[s]) * w0 + r11[s] * w1);
            const std::complex<float> A ((float) y0.real(), (float) y0.imag()), B ((float) y1.real(), (float) y1.imag());
            z[(size_t) s][(size_t) k] = A + std::complex<float> (0, 1) * B;
            if (k > 0 && k < half) z[(size_t) s][(size_t) (nfft - k)] = std::conj (A) + std::complex<float> (0, 1) * std::conj (B); }
    }
    for (int s = 0; s < kStemsLive; ++s)
    {   fft (z[(size_t) s], true);
        const float g = 1.0f / ((float) nfft * 1.5f);
        for (int i = 0; i < nfft; ++i)
        {   ola[(size_t) i * 8 + (size_t) (2 * s)] += z[(size_t) s][(size_t) i].real() * win[(size_t) i] * g;
            ola[(size_t) i * 8 + (size_t) (2 * s + 1)] += z[(size_t) s][(size_t) i].imag() * win[(size_t) i] * g; } }
    const long skip = std::min<long> (hop, (long) (nfft - hop) - dropped);
    if (skip > 0) dropped += skip;
    outQ.insert (outQ.end(), ola.begin() + (long) std::max (0L, skip) * 8, ola.begin() + (long) hop * 8);
    ola.erase (ola.begin(), ola.begin() + (long) hop * 8); ola.resize ((size_t) nfft * 8, 0.0f);
}

int Stream::take (float* out, int maxFrames)
{
    const int n = std::min (maxFrames, ready());
    std::copy (outQ.begin(), outQ.begin() + (long) n * 8, out);
    outQ.erase (outQ.begin(), outQ.begin() + (long) n * 8);
    return n;
}

void Stream::whole (const Model& m, const float* in, long n, double sampleRate, std::vector<float>& out)
{
    Stream s; s.prepare (m, sampleRate, 1 << 30, 0);
    s.feed (in, (int) n);
    std::vector<float> pad ((size_t) s.nfft * 2, 0.0f); s.feed (pad.data(), s.nfft);
    s.runBlock ((int) s.frames.size(), true);
    out.assign ((size_t) n * 8, 0.0f);
    const int got = std::min<long> (n, s.ready()); s.take (out.data(), got);
}

// ================================================================ the worker thread
Runner::Runner() = default;
Runner::~Runner() { stop(); }

void Runner::stop()
{
    quit = true; if (th.joinable()) th.join(); quit = false;
}

void Runner::start (std::shared_ptr<const Model> m, double sampleRate, int maxBlock)
{
    stop();
    model = std::move (m); sr = sampleRate;
    if (model == nullptr || ! model->loaded()) return;
    st.prepare (*model, sr, kBlock, kAhead);
    // the stream's own delay, plus time for the work: a block may take up to one and a half of its own length to work
    // out (a busy computer can hold the work back now and then), and 5 ms to notice it
    lat = st.latency() + (long) (kBlock * 3 / 2) * st.hopSize() + maxBlock + (long) (0.005 * sr);
    ringN = 1; while (ringN < lat * 2 + 8 * maxBlock + 65536) ringN *= 2;
    inRing.assign ((size_t) ringN * 2, 0.0f); outRing.assign ((size_t) ringN * 8, 0.0f);
    written = 0; produced = 0; validFrom = 0; readPos = 0; consumed = 0; busy = 0; missed = 0;
    th = std::thread ([this] { loop(); });
}

void Runner::loop()
{
    std::vector<float> chunk, stems; long long base = 0; double tookSum = 0, audioSum = 0;
    while (! quit.load())
    {
        const long long w = written.load (std::memory_order_acquire);
        if (w - consumed > ringN - lat - 65536)                        // fallen too far behind: start over from now
        {   st.reset(); consumed = w; base = w; validFrom.store (w, std::memory_order_release); produced.store (w, std::memory_order_release); continue; }
        const long avail = (long) std::min<long long> (w - consumed, 8192);
        if (avail < 256) { std::this_thread::sleep_for (std::chrono::milliseconds (2)); continue; }
        chunk.resize ((size_t) avail * 2);
        for (long i = 0; i < avail; ++i) { const size_t r = (size_t) ((consumed + i) & (ringN - 1)); chunk[(size_t) i * 2] = inRing[r * 2]; chunk[(size_t) i * 2 + 1] = inRing[r * 2 + 1]; }
        const auto t0 = std::chrono::steady_clock::now();
        st.feed (chunk.data(), (int) avail); consumed += avail;
        const int n = st.ready(); stems.resize ((size_t) n * 8); st.take (stems.data(), n);
        if (n > 0 && onStems) onStems (stems.data(), n);
        const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        tookSum += took; audioSum += avail / sr;                        // the share of real time the work took, over about 4 s
        if (audioSum >= 4.0) { busy = (float) (tookSum / audioSum); tookSum = audioSum = 0; }
        const long long p0 = produced.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { const size_t r = (size_t) ((p0 + i) & (ringN - 1)); std::copy (stems.begin() + (long) i * 8, stems.begin() + (long) i * 8 + 8, outRing.begin() + (long) r * 8); }
        produced.store (p0 + n, std::memory_order_release);
        (void) base;
    }
}

bool Runner::process (const float* inL, const float* inR, int n, const std::array<float*, 2 * kStemsLive>& stems, bool wait)
{
    if (! running()) return false;
    const long long w = written.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i) { const size_t r = (size_t) ((w + i) & (ringN - 1)); inRing[r * 2] = inL[i]; inRing[r * 2 + 1] = inR[i]; }
    written.store (w + n, std::memory_order_release);
    if (wait)                                                        // offline: everything these stems need went in long ago, so the work
    {   const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (5);   // can always finish them; wait for it
        while (produced.load (std::memory_order_acquire) < w + n - lat && std::chrono::steady_clock::now() < until)
            std::this_thread::sleep_for (std::chrono::microseconds (200)); }
    const long long have = produced.load (std::memory_order_acquire);
    bool all = true;
    for (int i = 0; i < n; ++i)
    {
        const long long pos = w + i - lat;
        if (pos < 0) { for (auto* c : stems) c[i] = 0; continue; }
        const size_t r = (size_t) (pos & (ringN - 1));
        if (pos < have && pos >= validFrom.load (std::memory_order_acquire)) for (int c = 0; c < 8; ++c) stems[(size_t) c][i] = outRing[r * 8 + (size_t) c];
        else { for (auto* c : stems) c[i] = 0; stems[4][i] = inRing[r * 2]; stems[5][i] = inRing[r * 2 + 1]; all = false; }
    }
    if (! all) missed.fetch_add (1);
    return all;
}
}
