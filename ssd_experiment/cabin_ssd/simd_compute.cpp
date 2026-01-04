#include "simd_compute.hpp"

SimdCompute::SimdCompute() {
    tmp = _mm256_set1_epi32(0);
    tmp_bm = 0;

    SIMD256_COMPUTE_CN4[0] = &SimdCompute::SIMD256_COMPUTE_CN4_No0;
    SIMD256_COMPUTE_CN4[1] = &SimdCompute::SIMD256_COMPUTE_CN4_No1;
    SIMD256_COMPUTE_CN4[2] = &SimdCompute::SIMD256_COMPUTE_CN4_No2;
    SIMD256_COMPUTE_CN4[3] = &SimdCompute::SIMD256_COMPUTE_CN4_No3;
    SIMD256_COMPUTE_CN4[4] = &SimdCompute::SIMD256_COMPUTE_CN4_No4;
    SIMD256_COMPUTE_CN4[5] = &SimdCompute::SIMD256_COMPUTE_CN4_No5;
    SIMD256_COMPUTE_CN4[6] = &SimdCompute::SIMD256_COMPUTE_CN4_No6;
    SIMD256_COMPUTE_CN4[7] = &SimdCompute::SIMD256_COMPUTE_CN4_No7;
    SIMD256_COMPUTE_CN4[8] = &SimdCompute::SIMD256_COMPUTE_CN4_No8;
    SIMD256_COMPUTE_CN4[9] = &SimdCompute::SIMD256_COMPUTE_CN4_No9;
    SIMD256_COMPUTE_CN4[10] = &SimdCompute::SIMD256_COMPUTE_CN4_No10;
    SIMD256_COMPUTE_CN4[11] = &SimdCompute::SIMD256_COMPUTE_CN4_No11;
    SIMD256_COMPUTE_CN4[12] = &SimdCompute::SIMD256_COMPUTE_CN4_No12;
    SIMD256_COMPUTE_CN4[13] = &SimdCompute::SIMD256_COMPUTE_CN4_No13;
    SIMD256_COMPUTE_CN4[14] = &SimdCompute::SIMD256_COMPUTE_CN4_No14;

    BITMAP_COMPUTE_CN4[0] = &SimdCompute::BITMAP_COMPUTE_CN4_No0;
    BITMAP_COMPUTE_CN4[1] = &SimdCompute::BITMAP_COMPUTE_CN4_No1;
    BITMAP_COMPUTE_CN4[2] = &SimdCompute::BITMAP_COMPUTE_CN4_No2;
    BITMAP_COMPUTE_CN4[3] = &SimdCompute::BITMAP_COMPUTE_CN4_No3;
    BITMAP_COMPUTE_CN4[4] = &SimdCompute::BITMAP_COMPUTE_CN4_No4;
    BITMAP_COMPUTE_CN4[5] = &SimdCompute::BITMAP_COMPUTE_CN4_No5;
    BITMAP_COMPUTE_CN4[6] = &SimdCompute::BITMAP_COMPUTE_CN4_No6;
    BITMAP_COMPUTE_CN4[7] = &SimdCompute::BITMAP_COMPUTE_CN4_No7;
    BITMAP_COMPUTE_CN4[8] = &SimdCompute::BITMAP_COMPUTE_CN4_No8;
    BITMAP_COMPUTE_CN4[9] = &SimdCompute::BITMAP_COMPUTE_CN4_No9;
    BITMAP_COMPUTE_CN4[10] = &SimdCompute::BITMAP_COMPUTE_CN4_No10;
    BITMAP_COMPUTE_CN4[11] = &SimdCompute::BITMAP_COMPUTE_CN4_No11;
    BITMAP_COMPUTE_CN4[12] = &SimdCompute::BITMAP_COMPUTE_CN4_No12;
    BITMAP_COMPUTE_CN4[13] = &SimdCompute::BITMAP_COMPUTE_CN4_No13;
    BITMAP_COMPUTE_CN4[14] = &SimdCompute::BITMAP_COMPUTE_CN4_No14;
}

void SimdCompute::SIMD256_COMPUTE_CN4_No0(__m256i* codes){
  tmp =  ( \
  _mm256_and_si256(  \
  _mm256_and_si256(  \
  _mm256_and_si256(  \
  codes[0],codes[1]),codes[2]),codes[3]));                
}                                                         
                                                          
void SimdCompute::SIMD256_COMPUTE_CN4_No1(__m256i* codes){
  tmp =  ( \
  _mm256_and_si256(  \
  _mm256_and_si256(  \
  codes[1],codes[2]),codes[3]));                          
}                                                         
                                                          
void SimdCompute::SIMD256_COMPUTE_CN4_No2(__m256i* codes){
  tmp =  ( \
  _mm256_and_si256(  \
  _mm256_and_si256(  \
  _mm256_or_si256(  \
  codes[0],codes[1]),codes[2]),codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No3(__m256i* codes){
  tmp =  ( \
  _mm256_and_si256(  \
  codes[2],codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No4(__m256i* codes){
  tmp =  ( \
  _mm256_and_si256(  \
  _mm256_or_si256(  \
  _mm256_and_si256(  \
  codes[0],codes[1]),codes[2]),codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No5(__m256i* codes){
  tmp =  ( \
  _mm256_and_si256(  \
  _mm256_or_si256(  \
  codes[1],codes[2]),codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No6(__m256i* codes){
  tmp =  ( \
  _mm256_and_si256(  \
  _mm256_or_si256(  \
  _mm256_or_si256(  \
  codes[0],codes[1]),codes[2]),codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No7(__m256i* codes){
  tmp =  ( \
  codes[3]);
}

void SimdCompute::SIMD256_COMPUTE_CN4_No8(__m256i* codes){
  tmp =  ( \
  _mm256_or_si256(  \
  _mm256_and_si256(  \
  _mm256_and_si256(  \
  codes[0],codes[1]),codes[2]),codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No9(__m256i* codes){
  tmp =  ( \
  _mm256_or_si256(  \
  _mm256_and_si256(  \
  codes[1],codes[2]),codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No10(__m256i* codes){
  tmp =  ( \
  _mm256_or_si256(  \
  _mm256_and_si256(  \
  _mm256_or_si256(  \
  codes[0],codes[1]),codes[2]),codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No11(__m256i* codes){
  tmp =  ( \
  _mm256_or_si256(  \
  codes[2],codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No12(__m256i* codes){
  tmp =  ( \
  _mm256_or_si256(  \
  _mm256_or_si256(  \
  _mm256_and_si256(  \
  codes[0],codes[1]),codes[2]),codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No13(__m256i* codes){
  tmp =  ( \
  _mm256_or_si256(  \
  _mm256_or_si256(  \
  codes[1],codes[2]),codes[3]));
}

void SimdCompute::SIMD256_COMPUTE_CN4_No14(__m256i* codes){
  tmp =  ( \
  _mm256_or_si256(  \
  _mm256_or_si256(  \
  _mm256_or_si256(  \
  codes[0],codes[1]),codes[2]),codes[3]));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No0(uint64_t* bm){
  tmp_bm =  ((bm[3]&(bm[2]&(bm[1]&(bm[0])))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No1(uint64_t* bm){
  tmp_bm =  ((bm[3]&(bm[2]&(bm[1]))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No2(uint64_t* bm){
  tmp_bm =  ((bm[3]&(bm[2]&(bm[1]|(bm[0])))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No3(uint64_t* bm){
  tmp_bm =  ((bm[3]&(bm[2])));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No4(uint64_t* bm){
  tmp_bm =  ((bm[3]&(bm[2]|(bm[1]&(bm[0])))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No5(uint64_t* bm){
  tmp_bm =  ((bm[3]&(bm[2]|(bm[1]))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No6(uint64_t* bm){
  tmp_bm =  ((bm[3]&(bm[2]|(bm[1]|(bm[0])))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No7(uint64_t* bm){
  tmp_bm =  ((bm[3]));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No8(uint64_t* bm){
  tmp_bm =  ((bm[3]|(bm[2]&(bm[1]&(bm[0])))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No9(uint64_t* bm){
  tmp_bm =  ((bm[3]|(bm[2]&(bm[1]))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No10(uint64_t* bm){
  tmp_bm =  ((bm[3]|(bm[2]&(bm[1]|(bm[0])))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No11(uint64_t* bm){
  tmp_bm =  ((bm[3]|(bm[2])));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No12(uint64_t* bm){
  tmp_bm =  ((bm[3]|(bm[2]|(bm[1]&(bm[0])))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No13(uint64_t* bm){
  tmp_bm =  ((bm[3]|(bm[2]|(bm[1]))));
}

void SimdCompute::BITMAP_COMPUTE_CN4_No14(uint64_t* bm){
  tmp_bm =  ((bm[3]|(bm[2]|(bm[1]|(bm[0])))));
}