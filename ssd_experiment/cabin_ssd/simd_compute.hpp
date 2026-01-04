#pragma once

#include <immintrin.h>
#include <cstdint>
#include <cstring>
#include <iostream>

using namespace std;


class SimdCompute {
public:
    SimdCompute();

    __m256i tmp;
    uint64_t tmp_bm;

    void (SimdCompute::*SIMD256_COMPUTE_CN4[15])(__m256i* codes);
    void (SimdCompute::*BITMAP_COMPUTE_CN4[15])(uint64_t* address);

    void SIMD256_COMPUTE_CN4_No0(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No0(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No1(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No1(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No2(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No2(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No3(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No3(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No4(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No4(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No5(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No5(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No6(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No6(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No7(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No7(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No8(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No8(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No9(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No9(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No10(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No10(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No11(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No11(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No12(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No12(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No13(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No13(uint64_t* bm);

    void SIMD256_COMPUTE_CN4_No14(__m256i* codes);
    void BITMAP_COMPUTE_CN4_No14(uint64_t* bm);

};