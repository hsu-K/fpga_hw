#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Problem instance read from the input file.
// All IDs are 0-based. Node type is stored as 0 (type 1) or 1 (type 2).
struct Problem {
    int N = 0;  // #nodes
    int K = 0;  // #FPGAs
    int M = 0;  // #hyperedges
    int L = 0;  // #links

    // Nodes
    std::vector<uint8_t> nodeType;  // size N, 0 or 1

    // FPGAs
    std::vector<int64_t> ioLimit;    // size K
    std::vector<int> cap[2];         // cap[t][f]: capacity of type t on FPGA f

    // Hyperedges (CSR): sinks of edge e are sinks[sinkStart[e] .. sinkStart[e+1])
    std::vector<int64_t> weight;     // size M
    std::vector<int> source;         // size M
    std::vector<int> sinkStart;      // size M+1
    std::vector<int> sinks;

    // Node -> incident hyperedges (CSR), as source or sink (each edge once)
    std::vector<int> nodeEdgeStart;  // size N+1
    std::vector<int> nodeEdges;
    std::vector<int> nodeEdgeSinkMult;  // parallel to nodeEdges: #sink pins of the node in that edge

    // Links: linkCost[a*K + b] = cost, 0 means no link (a == b is 0 too)
    std::vector<int> linkCost;

    int cost(int a, int b) const { return linkCost[(size_t)a * K + b]; }
    bool hasLink(int a, int b) const { return linkCost[(size_t)a * K + b] > 0; }

    // Throws std::runtime_error on failure.
    void read(const std::string& path);

private:
    void buildNodeEdges();
};
