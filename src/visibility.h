#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace sl {
struct Scene;

// Conservative interval lookup followed by the renderer's exact float predicate.
// Rebuild after changing source temporal parameters. No Scene pointer is retained.
class TemporalVisibilityIndex {
public:
    struct Stats {
        size_t sourceCount=0, indexedCount=0, candidateCount=0;
        size_t intervalTests=0, nodeVisits=0, memoryBytes=0;
        bool cacheHit=false, usedLinearScan=false;
    };
    void build(const Scene &scene);
    // IDs are in original source order, preserving stable depth-sort ties.
    // The reference remains valid until the next candidates() or build() call.
    const std::vector<uint32_t> &candidates(float time);
    const Stats &stats() const { return statistics; }

private:
    struct Interval {
        float center, halfWidth, radius;
        double lower() const { return double(center)-double(radius); }
        double upper() const { return double(center)+double(radius); }
    };
    struct TreeNode {
        double center=0;
        int left=-1, right=-1;
        size_t begin=0, count=0;
        bool leaf=false;
    };
    int buildTree(std::vector<uint32_t> &ids, size_t begin, size_t end);
    void accept(uint32_t id, float time);
    void orderCandidates();
    void updateMemoryStats();
    std::vector<Interval> intervals;
    std::vector<TreeNode> tree;
    std::vector<uint32_t> byLower, byUpper, exceptional, result;
    std::vector<uint64_t> candidateBits;
    Stats statistics;
    int root=-1;
    float cachedTime=0;
    bool cached=false, dense=false;
};
}
