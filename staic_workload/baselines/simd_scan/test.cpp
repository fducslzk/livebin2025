#include <iostream>
#include <vector>
#include <algorithm>
#include <random>
#include "timer.hpp"
#include <functional>
#include <cstdint>
#include <memory>
#include <immintrin.h>
#include <cstring>
#include <cstdlib>   
#include <stdexcept> 
#include <x86intrin.h>



using namespace std;

#define PACK_ROW_NUM 1000000000

template<typename T>
T* aligned_alloc(size_t alignment, size_t size) {
    void* ptr = nullptr;
    
    #if defined(_WIN32) || defined(_WIN64)
        ptr = _aligned_malloc(size * sizeof(T), alignment);
    #elif __STDC_VERSION__ >= 201112L
        ptr = std::aligned_alloc(alignment, size * sizeof(T));
    #else
        if (posix_memalign(&ptr, alignment, size * sizeof(T)) != 0) {
            ptr = nullptr;
        }
    #endif

    if (!ptr) throw std::bad_alloc();
    return static_cast<T*>(ptr);
}

void aligned_free(void* ptr) {
    #if defined(_WIN32) || defined(_WIN64)
        _aligned_free(ptr);
    #else
        free(ptr);
    #endif
}

void raw_simd_scan(int32_t* arr , uint64_t* bit_array ,int32_t predicate ){
    
    const size_t full_blocks = PACK_ROW_NUM / 8;  
    const __m256i pred_vec = _mm256_set1_epi32(predicate);
    
    uint64_t bit_mask = 0;
    size_t bit_pos = 0;
    uint64_t* current_bit = bit_array;

     for (size_t i = 0; i < full_blocks * 8; i += 8) {
        __m256i data = _mm256_load_si256((const __m256i*)(arr + i));
        __m256i cmp_result = _mm256_cmpgt_epi32(pred_vec, data);
        int mask = _mm256_movemask_ps(_mm256_castsi256_ps(cmp_result));
        
        bit_mask |= (static_cast<uint64_t>(mask) << bit_pos);
        bit_pos += 8;
        
        if (bit_pos == 64) {
            *current_bit++ = bit_mask;
            bit_mask = 0;
            bit_pos = 0;
        }
    }

    if (bit_pos > 0) {
        *current_bit = bit_mask;
    }

}

void raw_simd_scan_bt(int32_t* arr , uint64_t* bit_array ,int32_t predicate, int32_t predicate_r ){ 
    const size_t full_blocks = PACK_ROW_NUM / 8;  
    const __m256i pred_vec = _mm256_set1_epi32(predicate);
    const __m256i pred_vec_r = _mm256_set1_epi32(predicate_r);
    
    uint64_t bit_mask = 0;
    size_t bit_pos = 0;
    uint64_t* current_bit = bit_array;

     for (size_t i = 0; i < full_blocks * 8; i += 8) {
        __m256i data = _mm256_load_si256((const __m256i*)(arr + i));
        __m256i cmp_result = _mm256_cmpgt_epi32(pred_vec_r, data);
        __m256i cmp_result_2 = _mm256_cmpgt_epi32(data,pred_vec);
        cmp_result &= cmp_result_2;

        int mask = _mm256_movemask_ps(_mm256_castsi256_ps(cmp_result));
        
        bit_mask |= (static_cast<uint64_t>(mask) << bit_pos);
        bit_pos += 8;
        
        if (bit_pos == 64) {
            *current_bit++ = bit_mask;
            bit_mask = 0;
            bit_pos = 0;
        }
    }

    if (bit_pos > 0) {
        *current_bit = bit_mask;
    }
 }


void raw_simd_scan_eq(int32_t* arr , uint64_t* bit_array ,int32_t predicate ){
    
    const size_t full_blocks = PACK_ROW_NUM / 8;  
    const __m256i pred_vec = _mm256_set1_epi32(predicate);
    
    uint64_t bit_mask = 0;
    size_t bit_pos = 0;
    uint64_t* current_bit = bit_array;

     for (size_t i = 0; i < full_blocks * 8; i += 8) {
        __m256i data = _mm256_load_si256((const __m256i*)(arr + i));
        __m256i cmp_result = _mm256_cmpeq_epi32(pred_vec, data);
        int mask = _mm256_movemask_ps(_mm256_castsi256_ps(cmp_result));
        
        bit_mask |= (static_cast<uint64_t>(mask) << bit_pos);
        bit_pos += 8;
        
        if (bit_pos == 64) {
            *current_bit++ = bit_mask;
            bit_mask = 0;
            bit_pos = 0;
        }
    }

    if (bit_pos > 0) {
        *current_bit = bit_mask;
    }

}

int main() {

    // data array
    int32_t* pack_raw_data;
    size_t avx_alignment = 32;
    auto dice = std::bind(std::uniform_int_distribution<int32_t>(0, 10000),std::default_random_engine(232));
    
    pack_raw_data = aligned_alloc<int32_t>(avx_alignment, PACK_ROW_NUM);
    for (size_t j = 0; j < PACK_ROW_NUM; ++j) {
        pack_raw_data[j] = dice();
    }
    cout << "data inited" << endl;
    
    const size_t bit_array_size = (PACK_ROW_NUM + 63) / 64;
    uint64_t* res_array = aligned_alloc<uint64_t>(32, bit_array_size);
    memset(res_array, 0, bit_array_size * sizeof(uint64_t));
    
    HybridTimer t1{};
    t1.Start();

    for(int i = 0 ; i < 100 ; i++ ){
      
        int32_t predicate = i*100;

        raw_simd_scan(pack_raw_data,res_array,predicate);
        //raw_simd_scan_bt(pack_raw_data,res_array,1000,9000);
        //raw_simd_scan_eq(pack_raw_data,res_array,predicate);
        
    }

    t1.Stop();
    double sumTime1 = t1.GetSeconds();
    std::cout <<  "[info] scan time(ms): "  << sumTime1 *1000/100  << std::endl;


    aligned_free(pack_raw_data);
    aligned_free(res_array);
    
    return 0;
}