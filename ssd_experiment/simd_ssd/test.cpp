#include <chrono>
#include <iostream>
#include <algorithm>
#include <sys/stat.h>
#include <cstdint>
#include <cstring>
#include <immintrin.h>
#include <cstddef>

#include "BufferPoolManager.h"


void simd_compare(int32_t* buf, size_t elements_in_batch, int32_t predicate,uint32_t start_idx,uint64_t* res_list) {
    uint64_t* current_bit = &(res_list[start_idx]);
    size_t i = 0;
    size_t bit_pos = 0;
    uint64_t bit_mask = 0;

    __m256i v_pred = _mm256_set1_epi32(predicate); // broadcast predicate

    for (; i + 7 < elements_in_batch; i += 8) {
        __m256i v_data = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(buf + i));
        __m256i comp_res = _mm256_cmpgt_epi32(v_pred, v_data); // pred > data → data < pred
        int mask = _mm256_movemask_ps(_mm256_castsi256_ps(comp_res)); // 8-bit mask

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
    const char* filename = "data_aligned.bin";
    size_t buffer_pool_pages = 10000;   // 10000 -> 1% 
    size_t max_read_pages = 1000;
    BufferPoolManager bpm(filename, buffer_pool_pages);

    
    int32_t* meta_page = bpm.GetPage(0);
    if (!meta_page) {
        std::cerr << "Failed to read metadata page\n";
        return 1;
    }

    uint64_t total_elements = static_cast<uint64_t>(meta_page[0]);
    //std::cout << "Total elements of data: " << total_elements << "\n";
    size_t total_data_pages = (total_elements + INTS_PER_PAGE - 1) / (INTS_PER_PAGE);
    //std::cout << "Total pages of data: " << total_data_pages << "\n";

    const size_t bit_array_size = (total_elements + 63) / 64;
    std::vector<uint64_t> res_list(bit_array_size,0U);

    auto start = std::chrono::high_resolution_clock::now();

    size_t pages_per_batch = max_read_pages;
    for (size_t page_idx = 0; page_idx < total_data_pages; page_idx += pages_per_batch) {
        size_t batch_size = std::min(pages_per_batch, total_data_pages - page_idx);

        int32_t* buf = bpm.ReadContiguousPages(page_idx + 1, batch_size);
        if (!buf) {
            std::cerr << "ReadContiguousPages failed at page " << page_idx + 1 << "\n";
            break;
        }

        size_t elements_in_batch = batch_size * INTS_PER_PAGE;
        
        if (page_idx + batch_size == total_data_pages) {
            size_t remaining = total_elements - page_idx * INTS_PER_PAGE;
            elements_in_batch = remaining;
        }

        uint32_t start_idx = page_idx * INTS_PER_PAGE / 64U;

        simd_compare(buf,elements_in_batch,1000,start_idx,res_list.data());
    }

    auto end = std::chrono::high_resolution_clock::now();
    double seconds = std::chrono::duration<double>(end - start).count() * 1000;

    std::cout << "==== Scan Result ====\n";
    bpm.PrintStats();
    std::cout << "Total time: " << seconds << " ms\n";
    return 0;
}
