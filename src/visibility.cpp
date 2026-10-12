#include "visibility.h"
#include "model.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace sl {
void TemporalVisibilityIndex::build(const Scene &scene) {
    if (scene.splats.size()>std::numeric_limits<uint32_t>::max())
        throw std::length_error("Too many Gaussians for temporal visibility indexing.");
    intervals.clear(); tree.clear(); byLower.clear(); byUpper.clear();
    exceptional.clear(); result.clear(); candidateBits.assign((scene.splats.size()+63)/64,0);
    statistics={}; cached=false; dense=false; root=-1;
    statistics.sourceCount=scene.splats.size();
    intervals.reserve(scene.splats.size());
    std::vector<uint32_t> ids;
    ids.reserve(scene.splats.size());
    for (const auto &splat:scene.splats) {
        const float width=splat.scaleOpacity[3]>.01f
            ? splat.motionSigma[3]*std::sqrt(2*std::log(splat.scaleOpacity[3]/.01f)) : 0;
        const float center=splat.posTime[3];
        // float(time-center) can round down onto the accepted boundary. Expand
        // by one float ULP, then compute endpoints in double to avoid losing it.
        const float radius=std::nextafter(width,std::numeric_limits<float>::infinity());
        const uint32_t id=uint32_t(intervals.size());
        intervals.push_back({center,width,radius});
        if (width==0) continue;
        if (!std::isfinite(width) || !std::isfinite(center)) exceptional.push_back(id);
        else if (width>0) ids.push_back(id);
    }
    statistics.indexedCount=ids.size();
    byLower.reserve(ids.size()); byUpper.reserve(ids.size());
    root=buildTree(ids,0,ids.size());
    // Dense/static scenes are faster as a compact, source-ordered interval scan.
    dense=root>=0 && tree[root].count>intervals.size()/2;
    updateMemoryStats();
}

int TemporalVisibilityIndex::buildTree(std::vector<uint32_t> &ids,size_t begin,size_t end) {
    if (begin==end) return -1;
    const int index=int(tree.size());
    tree.push_back({});
    TreeNode node;
    if (end-begin<=32) {
        node.leaf=true; node.begin=byLower.size(); node.count=end-begin;
        byLower.insert(byLower.end(),ids.begin()+begin,ids.begin()+end);
        byUpper.insert(byUpper.end(),ids.begin()+begin,ids.begin()+end);
    } else {
        const size_t middle=begin+(end-begin)/2;
        std::nth_element(ids.begin()+begin,ids.begin()+middle,ids.begin()+end,
            [this](uint32_t a,uint32_t b){return intervals[a].center<intervals[b].center;});
        node.center=intervals[ids[middle]].center;
        auto leftEnd=std::partition(ids.begin()+begin,ids.begin()+end,
            [this,&node](uint32_t id){return intervals[id].upper()<node.center;});
        auto overlapEnd=std::partition(leftEnd,ids.begin()+end,
            [this,&node](uint32_t id){return intervals[id].lower()<=node.center;});
        node.begin=byLower.size(); node.count=size_t(overlapEnd-leftEnd);
        byLower.insert(byLower.end(),leftEnd,overlapEnd);
        byUpper.insert(byUpper.end(),leftEnd,overlapEnd);
        std::sort(byLower.begin()+node.begin,byLower.end(),[this](uint32_t a,uint32_t b){
            return intervals[a].lower()<intervals[b].lower();
        });
        std::sort(byUpper.begin()+node.begin,byUpper.end(),[this](uint32_t a,uint32_t b){
            return intervals[a].upper()>intervals[b].upper();
        });
        node.left=buildTree(ids,begin,size_t(leftEnd-ids.begin()));
        node.right=buildTree(ids,size_t(overlapEnd-ids.begin()),end);
    }
    tree[index]=node;
    return index;
}

void TemporalVisibilityIndex::accept(uint32_t id,float time) {
    ++statistics.intervalTests;
    const auto &interval=intervals[id];
    const float dt=time-interval.center;
    if (!(interval.halfWidth==0 || std::abs(dt)>interval.halfWidth)) candidateBits[id/64]|=uint64_t(1)<<(id%64);
}

void TemporalVisibilityIndex::orderCandidates() {
    // The bitset is small enough for cache even for multi-million point scenes.
    // Enumerating set bits preserves source order without several radix passes.
    for (size_t word=0;word<candidateBits.size();++word) {
        uint64_t bits=candidateBits[word];
        while (bits) {
            result.push_back(uint32_t(word*64+std::countr_zero(bits)));
            bits&=bits-1;
        }
    }
}

const std::vector<uint32_t> &TemporalVisibilityIndex::candidates(float time) {
    statistics.intervalTests=0; statistics.nodeVisits=0;
    statistics.usedLinearScan=false;
    statistics.cacheHit=cached && time==cachedTime;
    if (statistics.cacheHit) return result;
    result.clear();
    if (!std::isfinite(time) || dense) {
        statistics.usedLinearScan=true;
        // Preserve the original predicate even for pathological caller inputs.
        statistics.intervalTests=intervals.size();
        for (size_t id=0;id<intervals.size();++id) {
            const auto &interval=intervals[id];
            const float dt=time-interval.center;
            if (!(interval.halfWidth==0 || std::abs(dt)>interval.halfWidth)) result.push_back(uint32_t(id));
        }
    } else {
        std::fill(candidateBits.begin(),candidateBits.end(),0);
        for (uint32_t id:exceptional) accept(id,time);
        int current=root;
        while (current>=0) {
            ++statistics.nodeVisits;
            const auto &node=tree[current];
            if (node.leaf) {
                for (size_t i=node.begin;i<node.begin+node.count;++i) accept(byLower[i],time);
                break;
            }
            const bool left=double(time)<node.center;
            const auto &ordered=left?byLower:byUpper;
            for (size_t i=node.begin;i<node.begin+node.count;++i) {
                const auto id=ordered[i]; const auto &interval=intervals[id];
                if (left?interval.lower()>double(time):interval.upper()<double(time)) break;
                accept(id,time);
            }
            current=left?node.left:node.right;
        }
        orderCandidates();
    }
    cached=true; cachedTime=time; statistics.candidateCount=result.size();
    dense=!intervals.empty() && result.size()>intervals.size()/4;
    updateMemoryStats();
    return result;
}

void TemporalVisibilityIndex::updateMemoryStats() {
    statistics.memoryBytes=intervals.capacity()*sizeof(Interval)+tree.capacity()*sizeof(TreeNode)
        +(byLower.capacity()+byUpper.capacity()+exceptional.capacity()+result.capacity())*sizeof(uint32_t)
        +candidateBits.capacity()*sizeof(uint64_t);
}
}
