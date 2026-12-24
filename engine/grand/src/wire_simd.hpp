#pragma once

// TommyGrand: GCC's vector types of Resonant Grand, written as AVX2 and FMA intrinsics for MSVC. Same lanes, same order.
// Do not change the order within a dot product. The output of this step
// feeds the next bridge exchange, so changing association changes the piano.
#include <immintrin.h>

#define GRAND_WIRE_SIMD 1

namespace grand::detail::wire {
struct Four {
    __m128 v=_mm_setzero_ps();
    Four()=default;
    __forceinline Four(__m128 x):v(x){}
    __forceinline float operator[](int i)const{alignas(16) float a[4];_mm_store_ps(a,v);return a[i];}
    __forceinline friend Four operator+(Four a,Four b){return _mm_add_ps(a.v,b.v);}
    __forceinline friend Four operator-(Four a,Four b){return _mm_sub_ps(a.v,b.v);}
    __forceinline friend Four operator*(Four a,Four b){return _mm_mul_ps(a.v,b.v);}
    __forceinline friend Four operator*(Four a,float b){return _mm_mul_ps(a.v,_mm_set1_ps(b));}
    __forceinline friend Four operator*(float a,Four b){return b*a;}
    __forceinline Four& operator+=(Four b){v=_mm_add_ps(v,b.v);return *this;}
};
struct Pack {
    __m256 v=_mm256_setzero_ps();
    Pack()=default;
    __forceinline Pack(__m256 x):v(x){}
    __forceinline friend Pack operator+(Pack a,Pack b){return _mm256_add_ps(a.v,b.v);}
    __forceinline friend Pack operator-(Pack a,Pack b){return _mm256_sub_ps(a.v,b.v);}
    __forceinline friend Pack operator*(Pack a,Pack b){return _mm256_mul_ps(a.v,b.v);}
};
constexpr int width=8;
__forceinline Pack all(float x) noexcept {return _mm256_set1_ps(x);}
__forceinline Pack mad(Pack a,Pack b,Pack c) noexcept {return _mm256_fmadd_ps(a.v,b.v,c.v);}   // a*b+c
__forceinline Pack nmad(Pack a,Pack b,Pack c) noexcept {return _mm256_fnmadd_ps(a.v,b.v,c.v);} // c-a*b

template<class V> V load(const float* ptr) noexcept;
template<> __forceinline Four load<Four>(const float* ptr) noexcept {return _mm_loadu_ps(ptr);}
template<> __forceinline Pack load<Pack>(const float* ptr) noexcept {return _mm256_loadu_ps(ptr);}
__forceinline void store(float* ptr,Four v) noexcept {_mm_storeu_ps(ptr,v.v);}
__forceinline void store(float* ptr,Pack v) noexcept {_mm256_storeu_ps(ptr,v.v);}
__forceinline float fma(float a,float b,float c) noexcept {
    return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a),_mm_set_ss(b),_mm_set_ss(c)));
}

__forceinline float total(Pack x) noexcept {
    const auto a=_mm_add_ps(_mm256_castps256_ps128(x.v),_mm256_extractf128_ps(x.v,1));
    const auto b=_mm_add_ps(a,_mm_movehl_ps(a,a));
    return _mm_cvtss_f32(_mm_add_ss(b,_mm_movehdup_ps(b)));
}

// Transpose four independent eight-lane reductions. One lane of the
// accumulator now holds a longitudinal mode, in the original fold order.
__forceinline Four accumulate(Four sum,Pack a,Pack b,Pack c,Pack d) noexcept {
    const auto lo0=_mm256_unpacklo_ps(a.v,b.v),lo1=_mm256_unpackhi_ps(a.v,b.v);
    const auto hi0=_mm256_unpacklo_ps(c.v,d.v),hi1=_mm256_unpackhi_ps(c.v,d.v);
    const __m256 column[]={_mm256_shuffle_ps(lo0,hi0,0x44),_mm256_shuffle_ps(lo0,hi0,0xee),
                           _mm256_shuffle_ps(lo1,hi1,0x44),_mm256_shuffle_ps(lo1,hi1,0xee)};
    for (const auto& x:column) sum+=Four(_mm256_castps256_ps128(x));
    for (const auto& x:column) sum+=Four(_mm256_extractf128_ps(x,1));
    return sum;
}

template<int size>
__forceinline Four correlate(const float* s,Four products) noexcept {
    __m256 dot[4]={_mm256_setzero_ps(),_mm256_setzero_ps(),_mm256_setzero_ps(),_mm256_setzero_ps()};
    for (int j=0;j<size;j+=width) {
        const auto v=_mm256_loadu_ps(s+j);
        for (int a=0;a<4;++a) dot[a]=_mm256_fmadd_ps(_mm256_loadu_ps(s+j+a+1),v,dot[a]);
    }
    products=accumulate(products,dot[0],dot[1],dot[2],dot[3]);
    // Even extension at the boundary, in increasing difference index.
    products+=Four(_mm_setr_ps(0,s[0],s[1],s[2]))*(.5f*s[0]);
    products+=Four(_mm_setr_ps(0,0,s[0],s[1]))*(.5f*s[1]);
    products+=Four(_mm_setr_ps(0,0,0,s[0]))*(.5f*s[2]);
    return products;
}
} // namespace grand::detail::wire
