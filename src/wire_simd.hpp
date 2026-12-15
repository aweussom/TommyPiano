#pragma once

// Vector extensions are available in the two release toolchains below.
// Do not change the order within a dot product. The output of this step
// feeds the next bridge exchange, so changing association changes the piano.
#if (defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 12 && defined(__AVX2__) && defined(__FMA__)) || \
    (defined(__clang__) && defined(__APPLE__) && defined(__aarch64__))
#define GRAND_WIRE_SIMD 1

namespace grand::detail::wire {
using Four = float __attribute__((vector_size(16)));

template<class V> inline V load(const float* ptr) noexcept {
    V v;
    __builtin_memcpy(&v,ptr,sizeof v);
    return v;
}

template<class V> inline void store(float* ptr,V v) noexcept {
    __builtin_memcpy(ptr,&v,sizeof v);
}

#if defined(__aarch64__)
using Pack=Four;
#else
using Pack = float __attribute__((vector_size(32)));

// Transpose four independent eight-lane reductions. One lane of the
// accumulator now holds a longitudinal mode, in the original fold order.
inline Four accumulate(Four sum,Pack a,Pack b,Pack c,Pack d) noexcept {
    const auto lo0=__builtin_shufflevector(a,b,0,8,1,9,4,12,5,13);
    const auto lo1=__builtin_shufflevector(a,b,2,10,3,11,6,14,7,15);
    const auto hi0=__builtin_shufflevector(c,d,0,8,1,9,4,12,5,13);
    const auto hi1=__builtin_shufflevector(c,d,2,10,3,11,6,14,7,15);
    const auto p=__builtin_shufflevector(lo0,hi0,0,1,8,9,4,5,12,13);
    const auto q=__builtin_shufflevector(lo0,hi0,2,3,10,11,6,7,14,15);
    const auto r=__builtin_shufflevector(lo1,hi1,0,1,8,9,4,5,12,13);
    const auto t=__builtin_shufflevector(lo1,hi1,2,3,10,11,6,7,14,15);
    sum+=__builtin_shufflevector(p,p,0,1,2,3);
    sum+=__builtin_shufflevector(q,q,0,1,2,3);
    sum+=__builtin_shufflevector(r,r,0,1,2,3);
    sum+=__builtin_shufflevector(t,t,0,1,2,3);
    sum+=__builtin_shufflevector(p,p,4,5,6,7);
    sum+=__builtin_shufflevector(q,q,4,5,6,7);
    sum+=__builtin_shufflevector(r,r,4,5,6,7);
    sum+=__builtin_shufflevector(t,t,4,5,6,7);
    return sum;
}
#endif
constexpr int width=sizeof(Pack)/sizeof(float);

template<int size>
inline Four correlate(const float* s,Four products) noexcept {
#if defined(__aarch64__)
    // Clang uses one sequential multiply-add chain per plane here.
    Four dot{};
    for (int i=0;i<size;++i) dot+=load<Four>(s+i+1)*s[i];
    products+=dot;
#else
    // GCC folds eight partial sums into the previous plane.
    Pack dot[4]{};
    for (int j=0;j<size;j+=width) {
        const auto v=load<Pack>(s+j);
        for (int a=0;a<4;++a) dot[a]+=load<Pack>(s+j+a+1)*v;
    }
    products=accumulate(products,dot[0],dot[1],dot[2],dot[3]);
#endif
    // Even extension at the boundary, in increasing difference index.
    products+=Four{0,s[0],s[1],s[2]}*(.5f*s[0]);
    products+=Four{0,0,s[0],s[1]}*(.5f*s[1]);
    products+=Four{0,0,0,s[0]}*(.5f*s[2]);
    return products;
}
} // namespace grand::detail::wire
#endif
