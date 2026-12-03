#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Problem.h"

// Result of evaluating a full assignment (node -> FPGA).
struct Evaluation {
    bool legal = true;
    int64_t tlc = 0;                 // total link cost
    int64_t unroutable = 0;          // #hyperedges whose sink FPGA has no link to source FPGA
    int64_t resourceViolations = 0;  // #(FPGA, type) pairs over capacity
    int64_t ioViolations = 0;        // #FPGAs over I/O limit
    std::vector<int64_t> ioUsed;     // per FPGA
    std::vector<int> used[2];        // used[t][f]

    std::string summary() const;
};

Evaluation evaluate(const Problem& p, const std::vector<int>& part);
