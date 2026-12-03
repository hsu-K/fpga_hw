#include "Partitioner.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <queue>
#include <random>

#include "State.h"

Partitioner::Partitioner(const Problem& p, double timeLimitSec)
    : p_(p), timeLimit_(timeLimitSec), start_(std::chrono::steady_clock::now()) {}

double Partitioner::elapsed() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
}

std::vector<int> Partitioner::run() {
    if (const char* m = std::getenv("PART_INIT")) {  // experiment switch: bit0 topo, bit1 skipHuge
        topoOrder_ = std::atoi(m) & 1;
        skipHuge_ = std::atoi(m) & 2;
    }
    State st(p_, initialPlacement());
    std::fprintf(stderr, "[init] TLC=%lld unroutable=%lld ioOverflow=%lld (%.2fs)\n",
                 (long long)st.tlc(), (long long)st.unroutable(),
                 (long long)st.ioOverflow(), elapsed());

    std::vector<int> part = repair(st);
    // TODO: refinement (e.g. topology-aware FM / simulated annealing),
    //       respecting resource, I/O and link constraints, until timeLimit_.
    return part;
}

// Nodes worth moving to reduce the penalty:
//  - unroutable net: its source, and its sinks on FPGAs with no link to the source
//  - I/O overflow:   pins of cut nets that sit on an overflowing FPGA
std::vector<int> Partitioner::collectViolators(const State& st) {
    std::vector<int> cands;
    std::vector<char> mark(p_.N, 0);
    auto add = [&](int v) {
        if (!mark[v]) { mark[v] = 1; cands.push_back(v); }
    };
    for (int e = 0; e < p_.M; ++e) {
        if (st.numOther(e) == 0) continue;  // not cut: no link use, no I/O
        const int src = p_.source[e];
        const int s = st.part(src);
        bool unroutable = false, overflowSink = false;
        st.forEachSinkFpga(e, [&](int f) {
            if (f == s) return;
            if (!p_.hasLink(s, f)) unroutable = true;
            if (st.ioOver(f)) overflowSink = true;
        });
        if (unroutable || st.ioOver(s)) add(src);
        if (!unroutable && !overflowSink) continue;
        for (int i = p_.sinkStart[e]; i < p_.sinkStart[e + 1]; ++i) {
            const int u = p_.sinks[i];
            const int f = st.part(u);
            if (f == s) continue;
            if (!p_.hasLink(s, f) || st.ioOver(f)) add(u);
        }
    }
    return cands;
}

// Penalty-driven local search: repeatedly move violating nodes to the FPGA that
// lowers the penalty most (ties broken by TLC). When a whole pass makes no
// progress, perturb a random fraction of violators to escape local minima.
// Returns the assignment with the lowest penalty found (legal if penalty 0).
std::vector<int> Partitioner::repair(State& st) {
    std::mt19937 rng(20261203);
    std::vector<int> best = st.parts();
    int64_t bestPen = st.penalty();
    int pass = 0;

    while (!st.legal() && elapsed() < timeLimit_) {
        ++pass;
        std::vector<int> cands = collectViolators(st);
        std::shuffle(cands.begin(), cands.end(), rng);

        const int64_t penBefore = st.penalty();
        for (int v : cands) {
            if (st.legal()) break;
            const int a = st.part(v);
            int bestB = -1;
            State::Delta bd{0, 0};
            for (int b = 0; b < p_.K; ++b) {
                if (b == a || !st.canHost(v, b)) continue;
                const State::Delta d = st.evalMove(v, b);
                if (d.penalty < bd.penalty || (d.penalty == bd.penalty && d.cost < bd.cost)) {
                    bd = d;
                    bestB = b;
                }
            }
            if (bestB >= 0) st.applyMove(v, bestB);
        }

        if (st.penalty() < bestPen) {
            bestPen = st.penalty();
            best = st.parts();
        }
        std::fprintf(stderr, "[repair] pass %d cands=%zu penalty=%lld (unr=%lld io=%lld) TLC=%lld (%.2fs)\n",
                     pass, cands.size(), (long long)st.penalty(), (long long)st.unroutable(),
                     (long long)st.ioOverflow(), (long long)st.tlc(), elapsed());

        if (st.penalty() >= penBefore && !st.legal()) {
            // Stuck: kick ~10% of the violators to their least-bad other FPGA.
            std::uniform_real_distribution<double> U(0.0, 1.0);
            for (int v : collectViolators(st)) {
                if (U(rng) > 0.1) continue;
                const int a = st.part(v);
                int bestB = -1;
                State::Delta bd{INT64_MAX, INT64_MAX};
                for (int b = 0; b < p_.K; ++b) {
                    if (b == a || !st.canHost(v, b)) continue;
                    const State::Delta d = st.evalMove(v, b);
                    if (d.penalty < bd.penalty || (d.penalty == bd.penalty && d.cost < bd.cost)) {
                        bd = d;
                        bestB = b;
                    }
                }
                if (bestB >= 0) st.applyMove(v, bestB);
            }
        }
    }
    if (st.legal()) return st.parts();
    std::fprintf(stderr, "[repair] WARNING: no legal solution found, best penalty=%lld\n",
                 (long long)bestPen);
    return best;
}


std::vector<int> Partitioner::initialPlacement() {
    const int N = p_.N, K = p_.K;
    std::vector<int> part(N, -1);
    std::vector<int> used[2] = {std::vector<int>(K, 0), std::vector<int>(K, 0)};
    int cur[2] = {0, 0};  // position in `order` currently being filled, per node type

    // 1. FPGA fill order: along a cheap linked path, or plain 0..K-1
    std::vector<int> order(K);
    if (topoOrder_) {
        order = fpgaFillOrder();
    } else {
        for (int f = 0; f < K; ++f) order[f] = f;
    }

    auto place = [&](int v) {
        const int t = p_.nodeType[v];
        while (cur[t] < K && used[t][order[cur[t]]] >= p_.cap[t][order[cur[t]]]) ++cur[t];
        // If total capacity is insufficient the instance is infeasible; fall back to the first FPGA.
        const int f = order[cur[t] < K ? cur[t] : 0];
        part[v] = f;
        ++used[t][f];
    };

    // 2. BFS order, optionally not expanding huge nets
    const int hugeLimit = skipHuge_ ? hugeNetPins() : INT32_MAX;
    std::vector<char> visited(N, 0);
    std::vector<char> edgeDone(p_.M, 0);  // expand each hyperedge once (avoids O(pins^2))
    std::queue<int> q;
    for (int s = 0; s < N; ++s) {
        if (visited[s]) continue;
        visited[s] = 1;
        q.push(s);
        while (!q.empty()) {
            const int v = q.front();
            q.pop();
            place(v);
            for (int i = p_.nodeEdgeStart[v]; i < p_.nodeEdgeStart[v + 1]; ++i) {
                const int e = p_.nodeEdges[i];
                if (edgeDone[e]) continue;
                edgeDone[e] = 1;
                if (p_.sinkStart[e + 1] - p_.sinkStart[e] + 1 > hugeLimit) continue;
                auto visit = [&](int u) {
                    if (!visited[u]) { visited[u] = 1; q.push(u); }
                };
                visit(p_.source[e]);
                for (int j = p_.sinkStart[e]; j < p_.sinkStart[e + 1]; ++j) visit(p_.sinks[j]);
            }
        }
    }
    return part;
}

// FPGA fill order for initialPlacement(): a path through the link graph built
// greedily (nearest neighbour), so consecutive FPGAs in the order are linked
// and cheap; BFS neighbours that spill over from one FPGA into the next then
// stay routable at low cost. Every start FPGA is tried and the path with the
// smallest total cost wins (a missing link counts as kNoLink).
std::vector<int> Partitioner::fpgaFillOrder() const {
    const int K = p_.K;
    const int64_t kNoLink = 1000000;
    auto stepCost = [&](int a, int b) -> int64_t {
        return p_.hasLink(a, b) ? p_.cost(a, b) : kNoLink;
    };
    std::vector<int> best;
    int64_t bestCost = INT64_MAX;
    for (int start = 0; start < K; ++start) {
        std::vector<int> order{start};
        std::vector<char> used(K, 0);
        used[start] = 1;
        int64_t total = 0;
        for (int step = 1; step < K; ++step) {
            const int last = order.back();
            int nxt = -1;
            for (int f = 0; f < K; ++f)
                if (!used[f] && (nxt < 0 || stepCost(last, f) < stepCost(last, nxt))) nxt = f;
            total += stepCost(last, nxt);
            used[nxt] = 1;
            order.push_back(nxt);
        }
        if (total < bestCost) { bestCost = total; best = order; }
    }
    return best;
}

// Nets with more pins than this are "huge": 1/10 of an average FPGA's total
// capacity (type 1 + type 2). They give little clustering information and,
// when expanded, flood the BFS queue with far-apart nodes.
int Partitioner::hugeNetPins() const {
    int64_t total = 0;
    for (int f = 0; f < p_.K; ++f) total += p_.cap[0][f] + p_.cap[1][f];
    return (int)std::max<int64_t>(2, total / p_.K / 10);
}
