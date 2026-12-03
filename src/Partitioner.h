#pragma once

#include <chrono>
#include <vector>

#include "Problem.h"

class State;

class Partitioner {
public:
    Partitioner(const Problem& p, double timeLimitSec);

    // Returns part[v] = FPGA id of node v.
    std::vector<int> run();

private:
    std::vector<int> initialPlacement();
    std::vector<int> fpgaFillOrder() const;
    int hugeNetPins() const;
    std::vector<int> repair(State& st);
    std::vector<int> collectViolators(const State& st);
    double elapsed() const;

    const Problem& p_;
    double timeLimit_;
    std::chrono::steady_clock::time_point start_;

    bool topoOrder_ = false; // fill FPGAs along a cheap linked path (off: mixed results after repair)
    bool skipHuge_ = true;   // ignore huge nets when building the BFS order
};
