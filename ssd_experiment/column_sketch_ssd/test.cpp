#include <iostream>
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <chrono>

#include "BufferPoolManager.h"
#include "columnsketch.hpp"


int8_t getCode(int32_t key,std::vector<int32_t>& code_lower_bound){
    auto it = std::lower_bound( code_lower_bound.begin(), code_lower_bound.end() , key ) ;
    int32_t idx =  std::distance(code_lower_bound.begin(), it) - 1  ;
    if(idx < 255 && key == code_lower_bound[idx+1]  ) idx++;
    return static_cast<int8_t>(idx - 128);
}

void comp_code(int8_t* b, size_t n,int8_t pred_code,std::vector<uint32_t>& equal_candidates,std::vector<uint32_t>& res_32, uint32_t start_idx ){

    const __m256i v_pred_code = _mm256_set1_epi8(pred_code);
    
    uint32_t idx = 0;
    for(; idx + 32 <= n ; idx += 32){
        __m256i v_codes = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&b[idx]));

        __m256i v_lt_mask = _mm256_cmpgt_epi8(v_pred_code, v_codes); 
        uint32_t lt_mask = _mm256_movemask_epi8(v_lt_mask);
        res_32[ (start_idx + idx) / 32] = lt_mask;

        __m256i v_eq_mask = _mm256_cmpeq_epi8(v_pred_code, v_codes);
        uint32_t eq_mask = _mm256_movemask_epi8(v_eq_mask);
        uint32_t tmp = eq_mask;

        while (tmp) {
            uint32_t mask = tmp & -tmp;  
            uint32_t j = __builtin_ctz(tmp);
            tmp ^= mask;  
            equal_candidates.push_back(start_idx + idx + j);
        }
    }

}





int main() {
    const char* filename = "columnsketch.bin";

    size_t pool_pages = 10000; // 10000 -> 1%
    
    BufferPoolManager bpm(filename, pool_pages);
    size_t max_cont_pages = 1000;

    int32_t* meta_page = bpm.GetPage(0);
    if (!meta_page) {
        std::cerr << "Failed to read meta page\n";
        return 1;
    }
    
    uint64_t* meta = reinterpret_cast<uint64_t*>(meta_page);
    uint64_t a_size = meta[0];
    uint64_t b_size = meta[1];
    uint64_t c_size = meta[2];
    uint64_t b_start_page = meta[3];
    uint64_t c_start_page = meta[4];

    size_t a_bytes = static_cast<size_t>(a_size * sizeof(int32_t));
    size_t b_bytes = static_cast<size_t>(b_size * sizeof(int8_t));
    size_t c_bytes = static_cast<size_t>(c_size * sizeof(int32_t));

    size_t a_pages = (a_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    size_t b_pages = (b_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    size_t c_pages = (c_bytes + PAGE_SIZE - 1) / PAGE_SIZE;


    auto start = std::chrono::high_resolution_clock::now();

    std::vector<int32_t> a_values;
    a_values.reserve(static_cast<size_t>(a_size));
    for (size_t p = 0; p < a_pages; ++p) {
        uint64_t page_id = 1 + p;
        int32_t* page = bpm.GetPage(page_id);
        if (!page) {
            std::cerr << "Failed to read a page: " << page_id << "\n";
            return 1;
        }
        size_t bytes_done = std::min(a_bytes, p * PAGE_SIZE);
        size_t bytes_left = (bytes_done >= a_bytes) ? 0 : (a_bytes - bytes_done);
        size_t this_chunk = std::min(PAGE_SIZE, bytes_left);
        size_t ints_in_chunk = this_chunk / sizeof(int32_t);
        for (size_t i = 0; i < ints_in_chunk; ++i) a_values.push_back(page[i]);
    }

    int8_t code_pred = getCode(1000,a_values);

    

    size_t remaining_b_pages = b_pages;
    uint64_t cur_b_page = b_start_page;
    size_t remaining_b_bytes = b_bytes;

    std::vector<uint32_t> equal_candidates(0);
    uint32_t num_int32 = (b_size + 31)/32;
    std::vector<uint32_t> res_32(num_int32,0UL);

    while (remaining_b_pages > 0) {
        size_t batch_pages = std::min(remaining_b_pages, max_cont_pages);
        int32_t* base = bpm.ReadContiguousPages(cur_b_page, batch_pages);
        if (!base) {
            std::cerr << "ReadContiguousPages failed for b at page " << cur_b_page << "\n";
            return 1;
        }
        
        int8_t* base_bytes = reinterpret_cast<int8_t*>(base);
        size_t bytes_in_batch = std::min(remaining_b_bytes, batch_pages * PAGE_SIZE);

        size_t start_idx = (cur_b_page - b_start_page) * ( PAGE_SIZE / sizeof(int8_t) ) ;
        comp_code(base_bytes,bytes_in_batch,code_pred,equal_candidates,res_32,start_idx);
        
        remaining_b_pages -= batch_pages;
        cur_b_page += batch_pages;
        remaining_b_bytes -= bytes_in_batch;
    }

    
    size_t remaining_c_pages = c_pages;
    uint64_t cur_c_page = c_start_page;
    size_t remaining_c_ints = c_size;

    uint32_t equal_idx = 0;

    while (remaining_c_pages > 0) {
        size_t batch_pages = std::min(remaining_c_pages, max_cont_pages);
        int32_t* base = bpm.ReadContiguousPages(cur_c_page, batch_pages);
        if (!base) {
            std::cerr << "ReadContiguousPages failed for c at page " << cur_c_page << "\n";
            return 1;
        }
        size_t ints_in_batch = std::min(remaining_c_ints, batch_pages * INTS_PER_PAGE);
        uint32_t start_idx = (cur_c_page - c_start_page) * INTS_PER_PAGE; 
    
        while( equal_idx < equal_candidates.size() ){
            uint32_t idx = equal_candidates[equal_idx];
            if( idx >=  start_idx + ints_in_batch){
                break;
            }else{
                if( base[idx - start_idx] < 1000 ){
                    uint32_t entry_id = idx / 32;
                    uint32_t id_in = idx % 32;
                    res_32[entry_id] |= (1UL << id_in);
                }
                equal_idx++;
            }
        }

        remaining_c_pages -= batch_pages;
        cur_c_page += batch_pages;
        remaining_c_ints -= ints_in_batch;
    }

    auto end = std::chrono::high_resolution_clock::now();
    double total_time = std::chrono::duration<double>(end - start).count() * 1000;
    
    bpm.PrintStats();
    std::cout << "Total Time: " << total_time  << " ms" << std::endl;

    return 0;
}