#pragma once

#include <cstdint>
#include <vector>

#include "Problem.h"

// Incremental partition state.
//
// For every hyperedge e we keep, for each FPGA f, how many sink pins of e sit
// on f (cnt), plus a bitmask of FPGAs holding >= 1 sink and its popcount.
// From that, moving a single node can be evaluated in O(1) per net when the
// node is a sink, and O(|R(e)|) per net when it is the source.
//
// Capacity is treated as a hard constraint (callers check canHost()).
// Link reachability and I/O are soft and measured as a penalty:
//   penalty = unroutable + sum_f max(0, io[f] - ioLimit[f])
// where unroutable = sum of w(e) * (#sink pins of e on f) over pairs (e, f)
// with f != src(e) and no link between src(e) and f. Counting pins (not just
// pairs) gives the search a gradient: every sink moved off a bad FPGA helps.
// Legal <=> penalty == 0.
class State {
public:
    State(const Problem& p, const std::vector<int>& part);

    struct Delta {
        int64_t cost = 0;     // change of TLC (over routable pairs)
        int64_t penalty = 0;  // change of penalty
    };

    // Effect of moving v to FPGA b (b != part(v)); does not modify the state.
    Delta evalMove(int v, int b);
    void applyMove(int v, int b);

    bool canHost(int v, int b) const {
        const int t = p_.nodeType[v];
        return used_[t][b] < p_.cap[t][b];
    }

    int part(int v) const { return part_[v]; }
    const std::vector<int>& parts() const { return part_; }
    int64_t tlc() const { return tlc_; }
    int64_t unroutable() const { return unr_; }
    int64_t ioOverflow() const { return ovf_; }
    int64_t penalty() const { return unr_ + ovf_; }
    bool legal() const { return penalty() == 0; }
    bool ioOver(int f) const { return io_[f] > p_.ioLimit[f]; }
    int64_t io(int f) const { return io_[f]; }

    // Net queries
    int sinkCount(int e, int f) const { return cnt_[(size_t)e * K_ + f]; }
    // #distinct sink FPGAs other than the source FPGA (> 0 <=> net is cut)
    int numOther(int e) const {
        return nDist_[e] - (sinkCount(e, part_[p_.source[e]]) > 0 ? 1 : 0);
    }
    // Calls fn(f) for every FPGA f holding >= 1 sink of e.
    template <class Fn>
    void forEachSinkFpga(int e, Fn&& fn) const {
        const uint64_t* m = &mask_[(size_t)e * W_];
        for (int w = 0; w < W_; ++w)
            for (uint64_t bits = m[w]; bits; bits &= bits - 1)
                fn(w * 64 + __builtin_ctzll(bits));
    }

private:
    // Accumulates the effect of moving v -> b into dCost_/dUnr_/dIO_.
    void accumulate(int v, int b);
    void addIO(int f, int64_t d) {
        if (dIO_[f] == 0 && !inTouched_[f]) { inTouched_[f] = 1; touched_.push_back(f); }
        dIO_[f] += d;
    }
    // Pair (s -> f) carrying weight dw (signed) with `pins` sink pins on f.
    void addLink(int s, int f, int64_t dw, int64_t pins) {
        const int c = p_.cost(s, f);
        if (c > 0) dCost_ += dw * c; else dUnr_ += dw * pins;
    }
    void clearScratch() {
        for (int f : touched_) { dIO_[f] = 0; inTouched_[f] = 0; }
        touched_.clear();
        dCost_ = dUnr_ = 0;
    }
    int64_t overflow(int f, int64_t io) const {
        return io > p_.ioLimit[f] ? io - p_.ioLimit[f] : 0;
    }

    const Problem& p_;
    int K_, W_;
    std::vector<int> part_;
    std::vector<int> used_[2];
    std::vector<int64_t> io_;
    std::vector<int> cnt_;        // M*K
    std::vector<uint64_t> mask_;  // M*W
    std::vector<int> nDist_;      // M
    int64_t tlc_ = 0, unr_ = 0, ovf_ = 0;

    // scratch for move evaluation
    std::vector<int64_t> dIO_;
    std::vector<char> inTouched_;
    std::vector<int> touched_;
    int64_t dCost_ = 0, dUnr_ = 0;
};
