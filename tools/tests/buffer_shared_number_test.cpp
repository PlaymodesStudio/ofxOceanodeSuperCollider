// One buffer number that is free on every server (ofxSCResourceAllocator::commonFree,
// allocAt, isFree): what SC Buffer, Buffer Browser, Custom Buffer and Recbuf Hold
// rely on to publish a number that is right on whichever server reads it.
// Starts from the layout read from three live servers on 2026-12-22, where a
// reverb held two buffers on the first server only.
//
// clang++ -std=c++17 -g -fsanitize=address,undefined -I../ofxSuperCollider/src \
//   tools/tests/buffer_shared_number_test.cpp ../ofxSuperCollider/src/ofxSCResourceAllocator.cpp -o /tmp/t && /tmp/t
#include "ofxSCResourceAllocator.h"
#include <cassert>
#include <cstdio>
#include <set>
#include <vector>
using A = ofxSCResourceAllocator;
static int common(std::vector<A*> v){ return A::commonFree({v.begin(), v.end()}); }
int main(){
    // The state read from the live servers: server 1 further along than 2 and 3
    A s1(1024), s2(1024), s3(1024);
    for(int i=0;i<11;i++){ s1.alloc(1); s2.alloc(1); s3.alloc(1); }   // 0..10 on all
    int ir = s1.alloc(1), spec = s1.alloc(1);                          // reverb: 11, 12 on server 1 only
    assert(ir==11 && spec==12);
    assert(s1.alloc(1)==13 && s2.alloc(1)==11);                        // the old way: numbers differ
    s1.free(13); s2.free(11);

    int n = common({&s1,&s2,&s3});
    assert(n==13);                                                     // lowest free on all three
    assert(s1.allocAt(n) && s2.allocAt(n) && s3.allocAt(n));
    assert(!s1.isFree(n) && !s2.isFree(n) && !s3.isFree(n));
    assert(!s1.allocAt(n));                                            // taken: refused
    // Numbers skipped on servers 2 and 3 are not lost
    assert(s2.isFree(11) && s2.isFree(12));
    { std::set<int> got{s2.alloc(1), s2.alloc(1)}; assert((got==std::set<int>{11,12})); }
    assert(s2.alloc(1)==14);
    assert(s3.alloc(1)==11);                                           // a skipped run comes back lowest first
    // Next shared number: 14 is taken on server 2 only -> 15
    assert(common({&s1,&s2,&s3})==15);
    // Freed everywhere: the shared number comes back
    s1.free(13); s2.free(13); s3.free(13);
    assert(common({&s1,&s2,&s3})==13);
    // Free on one server only is not enough
    s1.free(ir);
    assert(common({&s1,&s2,&s3})==13);
    assert(s1.allocAt(13) && s2.allocAt(13) && s3.allocAt(13));
    assert(s1.alloc(1)==ir);                                           // ordinary alloc still reuses

    // Many shared buffers with one-server allocations in between: always one number, never a clash
    std::set<int> used1, used2;
    A a(256), b(256);
    for(int round=0; round<60; round++){
        if(round%3==0){ int x=a.alloc(1); assert(x>=0 && !used1.count(x)); used1.insert(x); }
        if(round%5==0){ int x=b.alloc(1); assert(x>=0 && !used2.count(x)); used2.insert(x); }
        int c = common({&a,&b}); assert(c>=0 && !used1.count(c) && !used2.count(c));
        assert(a.allocAt(c) && b.allocAt(c)); used1.insert(c); used2.insert(c);
        if(round%4==0){ int f=*used1.begin(); if(used2.count(f)){ a.free(f); b.free(f); used1.erase(f); used2.erase(f);} }
    }
    // Pool exhausted on one server: no shared number
    A full(4), room(8);
    for(int i=0;i<4;i++) full.alloc(1);
    assert(common({&full,&room})==-1);
    full.free(2);
    assert(common({&full,&room})==2);
    // Bounds and odd input
    assert(!room.allocAt(-1) && !room.allocAt(8) && !room.isFree(8));
    assert(A::commonFree({})==-1 && A::commonFree({nullptr})==-1);
    // usage()/available() still consistent after allocAt
    A u(16); assert(u.allocAt(5)); assert(u.available(1)==15); assert(u.usage()[1].ranges==6 && u.usage()[1].free==5);
    std::puts("allocator: all checks passed");
}
