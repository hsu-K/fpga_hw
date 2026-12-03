// CS 516000 Programming Assignment - Topology-Aware Multi-FPGA Partitioning
// Usage: ./partitioner <input_file> <output_file>

#include <chrono>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

#include "Evaluator.h"
#include "Partitioner.h"
#include "Problem.h"

namespace {

// 設置時間限制 270 秒，避免超過作業的限制 300 秒
constexpr double kTimeLimitSec = 270.0;

bool writeOutput(const std::string& path, const std::vector<int>& part) {
    FILE* fp = std::fopen(path.c_str(), "w");
    if (!fp) return false;
    std::string buf;
    buf.reserve(part.size() * 4);
    for (int f : part) {
        buf += std::to_string(f);
        buf += '\n';
    }
    const bool ok = std::fwrite(buf.data(), 1, buf.size(), fp) == buf.size();
    return std::fclose(fp) == 0 && ok;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "Usage: %s <input_file> <output_file>\n", argv[0]);
        return 1;
    }
    // 讀取參數
    const std::string inputPath = argv[1];
    const std::string outputPath = argv[2];
    const auto t0 = std::chrono::steady_clock::now();
    auto secs = [&] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    };

    // 讀取輸入檔
    Problem prob;
    try {
        prob.read(inputPath);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Error: %s\n", e.what());
        return 1;
    }
    std::fprintf(stderr, "[read] N=%d K=%d M=%d L=%d (%.2fs)\n",
                 prob.N, prob.K, prob.M, prob.L, secs());

    // 將輸入的資訊傳給 Partitioner 做分割運算
    Partitioner partitioner(prob, kTimeLimitSec - secs());
    std::vector<int> part = partitioner.run();

    // 用 Evaluation 分配看合不合法
    Evaluation ev = evaluate(prob, part);
    std::fprintf(stderr, "[result] %s (%.2fs)\n", ev.summary().c_str(), secs());

    if (!writeOutput(outputPath, part)) {
        std::fprintf(stderr, "Error: cannot write output file: %s\n", outputPath.c_str());
        return 1;
    }
    return 0;
}
