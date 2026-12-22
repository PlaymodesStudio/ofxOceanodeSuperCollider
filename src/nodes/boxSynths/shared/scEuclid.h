//
//  scEuclid.h
//  ofxOceanodeSuperCollider
//
//  The euclidean rule, once: k hits spread over n steps as evenly as
//  possible. Every node that spreads hits this way reads it from here
//  (EuclideanBox and the piano roll's Euclid tab through scEuclideanEngine.h,
//  MetroBox, ArpeggiatorBox, RhythmBox, PulsarBox).
//
//  hit(i, k, n): step i plays when (i * k) mod n < k; the first hit is on
//  step 0 and i may be any integer (the pattern repeats every n).
//  spread(n, k, offset): the same necklace laid out the other way round, hit
//  j on step floor(j * n / k) + offset, as a list of n steps. It is
//  hit(offset - i, k, n): one rule, read forwards or backwards.
//
//  Pure, header only.
//

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace sceuclid {

inline bool hit(int64_t i, int k, int n){
    if(n <= 0 || k <= 0) return false;
    const int64_t m = i % n;
    return ((m < 0 ? m + n : m) * k) % n < k;
}
inline std::vector<char> spread(int n, int k, int offset = 0){
    std::vector<char> pattern(std::max(0, n), 0);
    k = std::min(k, n);
    for(int i = 0; i < n; i++) pattern[i] = hit((int64_t)offset - i, k, n) ? 1 : 0;
    return pattern;
}

}  // namespace sceuclid
