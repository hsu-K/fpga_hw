#include "Problem.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace {

// Fast whitespace-separated integer reader over a fully loaded buffer.
// Hyperedge lines have a variable number of sinks, so we also need to know
// where each line ends.
class Scanner {
public:
    explicit Scanner(const std::string& path) {
        FILE* fp = std::fopen(path.c_str(), "rb");
        if (!fp) throw std::runtime_error("cannot open input file: " + path);
        std::fseek(fp, 0, SEEK_END);
        long sz = std::ftell(fp);
        std::fseek(fp, 0, SEEK_SET);
        buf_.resize(sz > 0 ? (size_t)sz : 0);
        if (sz > 0 && std::fread(&buf_[0], 1, (size_t)sz, fp) != (size_t)sz) {
            std::fclose(fp);
            throw std::runtime_error("failed to read input file: " + path);
        }
        std::fclose(fp);
    }

    // Read next integer (skipping any whitespace including newlines).
    int64_t next() {
        skipSpace(true);
        if (pos_ >= buf_.size()) throw std::runtime_error("unexpected end of input");
        bool neg = false;
        if (buf_[pos_] == '-') { neg = true; ++pos_; }
        if (pos_ >= buf_.size() || buf_[pos_] < '0' || buf_[pos_] > '9')
            throw std::runtime_error("malformed integer in input");
        int64_t v = 0;
        while (pos_ < buf_.size() && buf_[pos_] >= '0' && buf_[pos_] <= '9')
            v = v * 10 + (buf_[pos_++] - '0');
        return neg ? -v : v;
    }

    // True if another integer follows on the current line.
    bool hasMoreOnLine() {
        skipSpace(false);
        return pos_ < buf_.size() && buf_[pos_] != '\n' && buf_[pos_] != '\r';
    }

private:
    void skipSpace(bool crossLines) {
        while (pos_ < buf_.size()) {
            char c = buf_[pos_];
            if (c == ' ' || c == '\t') { ++pos_; continue; }
            if (crossLines && (c == '\n' || c == '\r')) { ++pos_; continue; }
            break;
        }
    }

    std::string buf_;
    size_t pos_ = 0;
};

}  // namespace

void Problem::read(const std::string& path) {
    Scanner in(path);

    N = (int)in.next();
    K = (int)in.next();
    M = (int)in.next();
    L = (int)in.next();

    nodeType.resize(N);
    for (int v = 0; v < N; ++v) {
        int t = (int)in.next();
        if (t != 1 && t != 2) throw std::runtime_error("invalid node type");
        nodeType[v] = (uint8_t)(t - 1);
    }

    ioLimit.resize(K);
    cap[0].resize(K);
    cap[1].resize(K);
    for (int f = 0; f < K; ++f) {
        ioLimit[f] = in.next();
        cap[0][f] = (int)in.next();
        cap[1][f] = (int)in.next();
    }

    weight.resize(M);
    source.resize(M);
    sinkStart.assign(M + 1, 0);
    sinks.clear();
    sinks.reserve((size_t)M * 2);
    for (int e = 0; e < M; ++e) {
        weight[e] = in.next();
        source[e] = (int)in.next();
        sinkStart[e] = (int)sinks.size();
        while (in.hasMoreOnLine()) sinks.push_back((int)in.next());
        if ((int)sinks.size() == sinkStart[e])
            throw std::runtime_error("hyperedge without sinks");
    }
    sinkStart[M] = (int)sinks.size();

    linkCost.assign((size_t)K * K, 0);
    for (int i = 0; i < L; ++i) {
        int a = (int)in.next();
        int b = (int)in.next();
        int c = (int)in.next();
        linkCost[(size_t)a * K + b] = c;
        linkCost[(size_t)b * K + a] = c;
    }

    buildNodeEdges();
}

void Problem::buildNodeEdges() {
    // Count incidences, deduplicating a node appearing several times in one edge.
    std::vector<int> stamp(N, -1);
    nodeEdgeStart.assign(N + 1, 0);
    for (int e = 0; e < M; ++e) {
        auto touch = [&](int v) {
            if (stamp[v] != e) { stamp[v] = e; ++nodeEdgeStart[v + 1]; }
        };
        touch(source[e]);
        for (int i = sinkStart[e]; i < sinkStart[e + 1]; ++i) touch(sinks[i]);
    }
    for (int v = 0; v < N; ++v) nodeEdgeStart[v + 1] += nodeEdgeStart[v];

    nodeEdges.resize(nodeEdgeStart[N]);
    nodeEdgeSinkMult.assign(nodeEdgeStart[N], 0);
    std::vector<int> fill(nodeEdgeStart.begin(), nodeEdgeStart.end() - 1);
    std::vector<int> pos(N, -1);  // index in nodeEdges of (v, current e)
    std::fill(stamp.begin(), stamp.end(), -1);
    for (int e = 0; e < M; ++e) {
        auto add = [&](int v) {
            if (stamp[v] != e) { stamp[v] = e; pos[v] = fill[v]; nodeEdges[fill[v]++] = e; }
        };
        add(source[e]);
        for (int i = sinkStart[e]; i < sinkStart[e + 1]; ++i) {
            add(sinks[i]);
            ++nodeEdgeSinkMult[pos[sinks[i]]];
        }
    }
}
