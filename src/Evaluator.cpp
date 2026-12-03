#include "Evaluator.h"

#include <sstream>

Evaluation evaluate(const Problem& p, const std::vector<int>& part) {
    Evaluation ev;
    ev.ioUsed.assign(p.K, 0);
    ev.used[0].assign(p.K, 0);
    ev.used[1].assign(p.K, 0);

    // 1. Assignment
    if ((int)part.size() != p.N) {
        ev.legal = false;
        return ev;
    }
    for (int v = 0; v < p.N; ++v) {
        if (part[v] < 0 || part[v] >= p.K) {
            ev.legal = false;
            return ev;
        }
        ++ev.used[p.nodeType[v]][part[v]];
    }

    // 2. Resources
    for (int t = 0; t < 2; ++t)
        for (int f = 0; f < p.K; ++f)
            if (ev.used[t][f] > p.cap[t][f]) ++ev.resourceViolations;

    // 3. TLC, link reachability and I/O
    std::vector<int> stamp(p.K, -1);
    for (int e = 0; e < p.M; ++e) {
        const int src = part[p.source[e]];
        const int64_t w = p.weight[e];
        stamp[src] = e;
        bool cut = false;
        for (int i = p.sinkStart[e]; i < p.sinkStart[e + 1]; ++i) {
            const int f = part[p.sinks[i]];
            if (stamp[f] == e) continue;
            stamp[f] = e;
            cut = true;
            ev.ioUsed[f] += w;
            if (p.hasLink(src, f))
                ev.tlc += w * p.cost(src, f);
            else
                ++ev.unroutable;
        }
        if (cut) ev.ioUsed[src] += w;
    }
    for (int f = 0; f < p.K; ++f)
        if (ev.ioUsed[f] > p.ioLimit[f]) ++ev.ioViolations;

    ev.legal = ev.resourceViolations == 0 && ev.ioViolations == 0 && ev.unroutable == 0;
    return ev;
}

std::string Evaluation::summary() const {
    std::ostringstream os;
    os << "TLC=" << tlc << " legal=" << (legal ? "yes" : "NO");
    if (!legal)
        os << " (unroutable=" << unroutable << " resViol=" << resourceViolations
           << " ioViol=" << ioViolations << ")";
    return os.str();
}
