#include 	"column.h"

#include    <algorithm>
#include    <fstream>
#include    <iostream>
#include    <omp.h>
#include <cstring>
#include <set>
#include <random>
#include <functional>

Column::Column(size_t num) :num_tuples_(num) {
    size_t alloc_size = CEILING((sizeof(WordUnit)*num_tuples_), cacheline_alignment) * cacheline_alignment;
    assert(alloc_size % cacheline_alignment == 0);
    array_ = (WordUnit*)(os_aligned_alloc(alloc_size, cacheline_alignment));
    assert((size_t)array_%cacheline_alignment == 0);
    memset(array_, 0, num_tuples_ * sizeof(WordUnit));
}

Column::~Column() {
	Destroy();
}

void Column::init_valid(){
    raw_valid_mask = new uint64_t[1024];
    insert_time = new uint32_t[num_tuples_];
    delete_time = new uint32_t[num_tuples_];

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<uint32_t> dist(1, 65536);

    for(size_t i = 0 ; i < num_tuples_ ;i++ ){
        insert_time[i] = 0U ;
        delete_time[i] = dist(gen) ; 
    }

    deleted_valid_mask = new uint64_t[1024];
    auto dice = std::bind(std::uniform_int_distribution<uint64_t>( \
                1, \
                UINT64_MAX), \
        std::default_random_engine(232));
    
    for( size_t i = 0 ; i < 1024U ;i++ ){
        deleted_valid_mask[i] = dice() ;
    }

    row_id_list.resize(65536,0);
    std::iota(row_id_list.begin(), row_id_list.end(), 0);
    std::shuffle(row_id_list.begin(), row_id_list.end(), std::default_random_engine(232));

}

void Column::set_raw_valid_mask(uint32_t start_time){
    memset(raw_valid_mask, 0,  sizeof(uint64_t)*1024  );

    for(size_t i = 0 ; i < num_tuples_ ;i++){
        if( start_time > insert_time[i] && start_time < delete_time[i] ){
            size_t entry_id = i / 64U;
            size_t id_in = i % 64U;
            raw_valid_mask[entry_id] |= ( 1UL << id_in ) ;
        }
    }
}

void Column::raw_scan(uint32_t start_time,WordUnit x){
    std::vector<uint32_t> sel_row_ids;
    std::vector<uint32_t> res_row_ids;

    for(size_t row_id = 0 ; row_id < num_tuples_ ;row_id++){
        if( start_time > insert_time[row_id] && start_time < delete_time[row_id] ){
            sel_row_ids.push_back(row_id);
        }
    }

    for(size_t i = 0 ; i < sel_row_ids.size() ;i++ ){
        uint32_t row_id = sel_row_ids[i];
        if( array_[row_id] <= x ){
            res_row_ids.push_back( row_id );
        }
    }
}


void Column::Destroy() {
    os_aligned_free(array_);
    array_ = nullptr;
    if( insert_time != nullptr ) delete[] insert_time;
    if( delete_time != nullptr ) delete[] delete_time;
    if( raw_valid_mask != nullptr ) delete[] raw_valid_mask;
}



