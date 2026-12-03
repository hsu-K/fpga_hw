#include "State.h"

State::State(const Problem& p, const std::vector<int>& part)
    : p_(p), K_(p.K), W_((p.K + 63) / 64), part_(part) {
    used_[0].assign(K_, 0);
    used_[1].assign(K_, 0);
    for (int v = 0; v < p.N; ++v) ++used_[p.nodeType[v]][part_[v]];

    io_.assign(K_, 0);
    cnt_.assign((size_t)p.M * K_, 0);
    mask_.assign((size_t)p.M * W_, 0);
    nDist_.assign(p.M, 0);
    dIO_.assign(K_, 0);
    inTouched_.assign(K_, 0);

    for (int e = 0; e < p.M; ++e) {
        int* C = &cnt_[(size_t)e * K_];
        uint64_t* m = &mask_[(size_t)e * W_];
        for (int i = p.sinkStart[e]; i < p.sinkStart[e + 1]; ++i) {
            const int f = part_[p.sinks[i]];
            if (C[f]++ == 0) {
                m[f >> 6] |= 1ULL << (f & 63);
                ++nDist_[e];
            }
        }
        const int s = part_[p.source[e]];
        const int64_t w = p.weight[e];
        bool cut = false;
        forEachSinkFpga(e, [&](int f) {
            if (f == s) return;
            cut = true;
            io_[f] += w;
            const int c = p.cost(s, f);
            if (c > 0) tlc_ += w * c; else unr_ += w * C[f];
        });
        if (cut) io_[s] += w;
    }
    for (int f = 0; f < K_; ++f) ovf_ += overflow(f, io_[f]);
}

void State::accumulate(int v, int b) {
    const int a = part_[v];
    for (int i = p_.nodeEdgeStart[v]; i < p_.nodeEdgeStart[v + 1]; ++i) {
        const int e = p_.nodeEdges[i];
        const int m = p_.nodeEdgeSinkMult[i];
        const int64_t w = p_.weight[e];
        const int* C = &cnt_[(size_t)e * K_];

        if (p_.source[e] != v) {
            // v is a sink (m >= 1); the source FPGA s stays fixed.
            const int s = part_[p_.source[e]];
            const int otherOld = nDist_[e] - (C[s] > 0 ? 1 : 0);
            int otherNew = otherOld;
            // unroutable pins: m pins leave a, m pins arrive on b
            if (a != s && !p_.hasLink(s, a)) dUnr_ -= w * m;
            if (b != s && !p_.hasLink(s, b)) dUnr_ += w * m;
            if (C[a] == m && a != s) {  // a leaves R(e)
                --otherNew;
                addLink(s, a, -w, 0);
                addIO(a, -w);
            }
            if (C[b] == 0 && b != s) {  // b joins R(e)
                ++otherNew;
                addLink(s, b, w, 0);
                addIO(b, w);
            }
            if ((otherOld > 0) != (otherNew > 0)) addIO(s, otherNew > 0 ? w : -w);
        } else {
            // v is the source (possibly also m sink pins): recompute this net.
            bool cutOld = false, cutNew = false;
            forEachSinkFpga(e, [&](int f) {
                if (f != a) {
                    cutOld = true;
                    addLink(a, f, -w, C[f]);
                    addIO(f, -w);
                }
                const int cNew = C[f] - (f == a ? m : 0) + (f == b ? m : 0);
                if (cNew > 0 && f != b) {
                    cutNew = true;
                    addLink(b, f, w, cNew);
                    addIO(f, w);
                }
            });
            // (if b was not in R(e) and m > 0, b joins R(e) but equals the new source)
            if (cutOld) addIO(a, -w);
            if (cutNew) addIO(b, w);
        }
    }
}

State::Delta State::evalMove(int v, int b) {
    accumulate(v, b);
    Delta d;
    d.cost = dCost_;
    d.penalty = dUnr_;
    for (int f : touched_) d.penalty += overflow(f, io_[f] + dIO_[f]) - overflow(f, io_[f]);
    clearScratch();
    return d;
}

void State::applyMove(int v, int b) {
    const int a = part_[v];
    if (a == b) return;
    accumulate(v, b);
    tlc_ += dCost_;
    unr_ += dUnr_;
    for (int f : touched_) {
        ovf_ -= overflow(f, io_[f]);
        io_[f] += dIO_[f];
        ovf_ += overflow(f, io_[f]);
    }
    clearScratch();

    for (int i = p_.nodeEdgeStart[v]; i < p_.nodeEdgeStart[v + 1]; ++i) {
        const int m = p_.nodeEdgeSinkMult[i];
        if (m == 0) continue;
        const int e = p_.nodeEdges[i];
        int* C = &cnt_[(size_t)e * K_];
        uint64_t* mk = &mask_[(size_t)e * W_];
        C[a] -= m;
        if (C[a] == 0) {
            mk[a >> 6] &= ~(1ULL << (a & 63));
            --nDist_[e];
        }
        if (C[b] == 0) {
            mk[b >> 6] |= 1ULL << (b & 63);
            ++nDist_[e];
        }
        C[b] += m;
    }
    const int t = p_.nodeType[v];
    --used_[t][a];
    ++used_[t][b];
    part_[v] = b;
}
