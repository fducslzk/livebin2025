#include <iostream>
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <cassert>
#include <chrono>

#include "BufferPoolManager.h"
#include "simd_compute.hpp"

using namespace std;

class BindexReader {
public:

    explicit BindexReader(const char* filename, size_t pool_pages)
        : bpm_(filename, pool_pages)
    {
        int32_t* meta_page = bpm_.GetPage(0);
        meta_.resize(PAGE_SIZE / sizeof(uint32_t));
        std::memcpy(meta_.data(), meta_page, PAGE_SIZE);

        value_num_         = meta_[0];
        group_num_         = meta_[1];
        code_width_        = meta_[2];
        area_num_          = meta_[3];
        filter_vector_num_ = meta_[4];
        bitmap_vector_num_ = meta_[5];

        code_list_start_       = meta_[6];
        area_bound_start_      = meta_[7];
        area_pos_start_        = meta_[8];
        position_array_start_  = meta_[9];
        pos_filter_start_base_ = 10;
        pos_raw_data_start_    = 10 + filter_vector_num_;

        raw_data_key_start_ = meta_[pos_raw_data_start_];

    }

    void ReadCodeList(vector<uint32_t>& code_list) {
        read_array<uint32_t>(code_list_start_, code_list);
    }

    void ReadAreaBound(vector<int32_t>& area_bound) {
        read_array<int32_t>(area_bound_start_, area_bound);
    }

    void ReadAreaPos(vector<uint32_t>& area_pos) {
        read_array<uint32_t>(area_pos_start_, area_pos);
    }

    void ReadPositionArray(vector<uint32_t>& position_array) {
        read_array<uint32_t>(position_array_start_, position_array);
    }

    void ReadFilterSketch(int idx, vector<uint64_t>& sketch) {
        assert(idx >= 0 && idx < (int)filter_vector_num_);
        uint32_t start_page = meta_[pos_filter_start_base_ + idx];
        read_array<uint64_t>(start_page, sketch);
    }

    void ReadRawDataKey(vector<int32_t>& raw_data_key) {
        read_array<int32_t>(raw_data_key_start_, raw_data_key);
    }

    uint32_t ReadPositionElement(size_t idx) {
        if (position_array_size_ == 0) {
            int32_t* first_page = bpm_.GetPage(position_array_start_);
            position_array_size_ = *reinterpret_cast<uint64_t*>(first_page);
        }

        if (idx >= position_array_size_) {
            throw std::out_of_range("Position array index out of range");
        }

        size_t data_offset = sizeof(uint64_t) + idx * sizeof(uint32_t);
        size_t page_offset = data_offset / PAGE_SIZE;
        size_t offset_in_page = data_offset % PAGE_SIZE;

        uint64_t target_page = position_array_start_ + page_offset;

        int32_t* page_ptr = bpm_.GetPage(target_page);

        uint32_t value;
        std::memcpy(&value,
                    reinterpret_cast<char*>(page_ptr) + offset_in_page,
                    sizeof(uint32_t));

        return value;
    }


    int32_t ReadRawDataKeyIdx(size_t idx) {
        if (raw_data_key_size_ == 0) {
            int32_t* first_page = bpm_.GetPage(raw_data_key_start_); 
            raw_data_key_size_ = *reinterpret_cast<uint64_t*>(first_page);
        }

        if (idx >= raw_data_key_size_) {
            throw std::out_of_range("RawDataKey index out of range");
        }

        size_t data_offset = sizeof(uint64_t) + idx * sizeof(int32_t);
        size_t page_offset = data_offset / PAGE_SIZE;
        size_t offset_in_page = data_offset % PAGE_SIZE;

        uint64_t target_page = raw_data_key_start_ + page_offset; 

        int32_t* page_ptr = bpm_.GetPage(target_page);

        int32_t value;
        std::memcpy(&value,
                    reinterpret_cast<char*>(page_ptr) + offset_in_page,
                    sizeof(int32_t));

        return value;
    }

    void ReadPositionRange(size_t start, size_t end, std::vector<uint32_t>& result) {
        if (position_array_size_ == 0) {
            int32_t* first_page = bpm_.GetPage(position_array_start_);
            position_array_size_ = *reinterpret_cast<uint64_t*>(first_page);
        }

        if (start > end || end >= position_array_size_) {
            throw std::out_of_range("Position range out of bounds");
        }

        size_t range_len = end - start + 1;
        result.resize(range_len);

        size_t data_offset = sizeof(uint64_t) + start * sizeof(uint32_t);
        size_t end_offset  = sizeof(uint64_t) + (end + 1) * sizeof(uint32_t);
        size_t total_bytes = end_offset - data_offset;

        size_t start_page_offset = data_offset / PAGE_SIZE;
        size_t offset_in_first_page = data_offset % PAGE_SIZE;

        uint32_t first_page_id = position_array_start_ + start_page_offset;
        size_t last_page_offset = (end_offset - 1) / PAGE_SIZE;
        uint32_t last_page_id = position_array_start_ + last_page_offset;

        size_t total_pages = last_page_id - first_page_id + 1;

        /*
        std::cout << "[Read range @ page " << first_page_id
                << " ~ " << last_page_id
                << " (total " << total_pages << " pages)]\n";
        
        int32_t* buf = bpm_.ReadContiguousPages(first_page_id, total_pages);
        if (!buf) {
            throw std::runtime_error("Failed to read position array range");
        }

        std::memcpy(result.data(),
                    reinterpret_cast<char*>(buf) + offset_in_first_page,
                    total_bytes);
        */

        const size_t max_pages = 1000;   
        size_t pages_read = 0;
        size_t bytes_copied = 0;

        while (pages_read < total_pages) {
            size_t chunk_pages = std::min(max_pages, total_pages - pages_read);
            uint32_t chunk_start_page = first_page_id + pages_read;

            int32_t* buf = bpm_.ReadContiguousPages(chunk_start_page, chunk_pages);
            if (!buf) {
                throw std::runtime_error("Failed to read position array chunk");
            }

            size_t chunk_bytes = chunk_pages * PAGE_SIZE;

            size_t chunk_offset = 0;
            if (pages_read == 0) {
                chunk_offset = offset_in_first_page;
                chunk_bytes -= offset_in_first_page;
            }

            size_t bytes_to_copy = std::min(chunk_bytes, total_bytes - bytes_copied);

            std::memcpy(reinterpret_cast<char*>(result.data()) + bytes_copied,
                        reinterpret_cast<char*>(buf) + chunk_offset,
                        bytes_to_copy);

            bytes_copied += bytes_to_copy;
            pages_read += chunk_pages;
        }

        assert(bytes_copied == total_bytes);
    }

    void PrintInfo() {
        bpm_.PrintStats();
    }

    uint32_t getBitmapNum(){
        return bitmap_vector_num_;
    }

private:
    BufferPoolManager bpm_;
    vector<uint32_t> meta_;

    uint32_t value_num_;
    uint32_t group_num_;
    uint32_t code_width_;
    uint32_t area_num_;
    uint32_t filter_vector_num_;
    uint32_t bitmap_vector_num_;

    uint32_t code_list_start_;
    uint32_t area_bound_start_;
    uint32_t area_pos_start_;
    uint32_t position_array_start_;
    uint32_t raw_data_key_start_;
    size_t   pos_filter_start_base_;
    size_t   pos_raw_data_start_;

    size_t position_array_size_ = 0;
    size_t raw_data_key_size_ = 0;

    template <typename T>
    void read_array(uint32_t start_page, vector<T>& result) {
        int32_t* first_page = bpm_.GetPage(start_page);
        uint64_t array_size = *reinterpret_cast<uint64_t*>(first_page);
        size_t bytes = sizeof(uint64_t) + array_size * sizeof(T);
        size_t total_pages = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;

        /*
        cout << "[Read array @ page " << start_page
             << " size=" << array_size
             << " pages=" << total_pages << "]\n";
        */

        result.resize(array_size);
        size_t data_bytes = array_size * sizeof(T);

        const size_t max_pages = 1000;
        size_t pages_read = 0;
        size_t bytes_copied = 0;

        while (pages_read < total_pages) {
            size_t chunk_pages = std::min(max_pages, total_pages - pages_read);
            uint32_t chunk_start = start_page + pages_read;

            int32_t* buf = bpm_.ReadContiguousPages(chunk_start, chunk_pages);
            if (!buf) {
                throw std::runtime_error("Failed to read array chunk");
            }

            size_t chunk_bytes = chunk_pages * PAGE_SIZE;
            size_t chunk_offset = (pages_read == 0) ? sizeof(uint64_t) : 0;
            if (pages_read == 0) chunk_bytes -= sizeof(uint64_t);

            size_t bytes_to_copy = std::min(chunk_bytes, data_bytes - bytes_copied);
            memcpy(reinterpret_cast<char*>(result.data()) + bytes_copied,
                   reinterpret_cast<char*>(buf) + chunk_offset,
                   bytes_to_copy);

            bytes_copied += bytes_to_copy;
            pages_read += chunk_pages;
        }

        assert(bytes_copied == data_bytes);
    }
};


uint32_t scanAreaMapLessThan(int32_t& predicate, vector<int32_t>& area_bound){
    auto it = std::lower_bound( area_bound.begin() , area_bound.end() , predicate,
                                [&](const int32_t& bound , const int32_t& pred)
                                    { return bound < pred;  } ) ;
    return (  std::distance(area_bound.begin(), it) - 1  );
}


uint32_t scanPositionArrayLessThan(int32_t& predicate ,uint32_t& area_idx,vector<uint32_t>& area_pos, BindexReader& reader ){
    uint32_t first = area_pos[area_idx];
    uint32_t last = area_pos[area_idx+1] - 1; 
    uint32_t ans = area_pos[area_idx+1]; 
    
    while (first <= last) {
        uint32_t mid = first + (last - first) / 2;
        
        if (reader.ReadRawDataKeyIdx( reader.ReadPositionElement(mid) ) < predicate) {
            first = mid + 1; 
        } else {
            ans = mid;       
            last = mid - 1;  
        }
    }
    
    return ans - 1; 
}

void generateDraft(uint32_t& area_idx, vector<uint64_t>& result, SimdCompute& simd,BindexReader& reader){
    //cout << "generate draft for area: " << area_idx << endl;

    uint32_t bitmap_vector_num = reader.getBitmapNum();
    uint32_t code_width = 4;
    uint64_t* sv =  (uint64_t*)(result.data()) ; 
    uint32_t group_id = area_idx / 14U ;
    uint32_t code_id = area_idx % 14U ;

    __m256i code_array[4];
    uint64_t bitmap_array[4];

    uint64_t* address[4];
    vector<vector<uint64_t>> filter_sketches(4); 

    for(uint32_t c = 0 ;  c < code_width ; c++){
        reader.ReadFilterSketch(group_id * code_width + c,filter_sketches[c]);
        address[c] =(uint64_t*)(filter_sketches[c].data()) ;
    }

    uint32_t SIMDUnitNum = ( bitmap_vector_num -1 ) / 4;

    for (size_t unit = 0; unit < SIMDUnitNum; unit++) {
        for(uint32_t i = 0; i < code_width; i++) {
            code_array[i] = _mm256_loadu_si256((__m256i const *) (address[i] + (unit<<2)));
        }
        // change x
        (simd.*(simd.SIMD256_COMPUTE_CN4[code_id]))(code_array);
        _mm256_storeu_si256((__m256i *) (sv + (unit<<2)), simd.tmp);
    }

    for (uint32_t remain = SIMDUnitNum*4; remain < bitmap_vector_num; remain++) {
        for(uint32_t i = 0; i < code_width; i++) {
            bitmap_array[i] = address[i][remain];
        }
        // change x
        (simd.*(simd.BITMAP_COMPUTE_CN4[code_id]))(bitmap_array);
        uint64_t tmpBitMap = simd.tmp_bm;
        //tmpBitMap &= (remain == bitmap_vector_num-1) ? (~0ULL >> (bmn_ * BITMAPWIDTH - value_num_)) : ~0ULL;
        sv[remain] = tmpBitMap;
    }
}


void refineDraft(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne, BindexReader& reader){

    vector<uint32_t> part_pos;
    reader.ReadPositionRange(left_pos,right_pos,part_pos);
    uint32_t pos_num = part_pos.size();

    if( refineToOne ){
        for( uint32_t pos = 0 ; pos < pos_num ; pos++ ){
            uint32_t row_id = part_pos[pos];
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;
            result[entry_id]  |=  (1UL << id_in_entry);
        }
    }else{
        for( uint32_t pos = 0 ; pos < pos_num ; pos++ ){
            uint32_t row_id = part_pos[pos];
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;
            result[entry_id]  &=  (~(1UL << id_in_entry)) ;
        }
    }

}


int main() {
    
    int32_t predicate = 1000;
    uint32_t pool_size = 10000;
    BindexReader reader("cabin.bin",pool_size );

    auto start_total = std::chrono::high_resolution_clock::now();


    vector<int32_t> area_bound;
    reader.ReadAreaBound(area_bound);
    
    vector<uint32_t> area_pos;
    reader.ReadAreaPos(area_pos);
    
    uint32_t area_idx = scanAreaMapLessThan(predicate,area_bound);
    uint32_t pos_idx = scanPositionArrayLessThan(predicate,area_idx,area_pos,reader);
    //cout << "area: " <<  area_idx  << " pos: " << pos_idx << endl;

    uint32_t left_pos = 0;
    uint32_t right_pos = 0;
    bool refineToOne = true;
    if( (pos_idx - area_pos[area_idx]) <=  ( (area_pos[area_idx+1] - area_pos[area_idx]) / 2) ){
        left_pos = area_pos[area_idx];
        right_pos = pos_idx;
    }else{
        area_idx++;
        left_pos = pos_idx+1;
        right_pos = area_pos[area_idx] - 1;
        refineToOne = false;
    }
    //cout << "refine: " <<  refineToOne  << " left: " << left_pos << " right: " << right_pos << endl;
    
    vector<uint64_t> result(reader.getBitmapNum(),0UL);
    SimdCompute simd;

    generateDraft(area_idx,result,simd,reader);
    refineDraft(left_pos,right_pos,result,refineToOne,reader);

    auto end_total = std::chrono::high_resolution_clock::now();
    double time_total = std::chrono::duration<double>(end_total - start_total).count() * 1000;
    


    reader.PrintInfo();
    cout << "total time: " << time_total  << " ms"<< endl;
    return 0;
}
