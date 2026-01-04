#include <iostream>
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <cassert>

#include "BufferPoolManager.h"

#define BINDEX_PAGE_SIZE 1480119
#define PACK_NUM 1

#define PACK_ROW 1000000
#define PACK_CAP 1000

#define POS_NUM 15625000

using namespace std;

class BindexReader {
public:

    uint32_t bindex_idx = 0;
    

    explicit BindexReader(const char* filename, size_t pool_pages)
        : bpm_(filename, pool_pages) 
    {
        
        int32_t* meta_page = bpm_.GetPage(0);
        meta_.resize(PAGE_SIZE / sizeof(uint32_t));
        std::memcpy(meta_.data(), meta_page, PAGE_SIZE);

        a_start_page_ = meta_[0];
        b_size_ = meta_[1];
        b_start_base_ = 2;
        c_size_ = meta_[2 + b_size_];
        c_start_base_ = 3 + b_size_;
        d_start_page_ = meta_[c_start_base_ + c_size_];
        
        {
            int32_t* d_first_page = bpm_.GetPage(d_start_page_);
            d_size_ = *reinterpret_cast<uint64_t*>(d_first_page);
        }

    }

    void ReadMeta(uint32_t bindex_idx_){
        bindex_idx = bindex_idx_ ;
        uint32_t meta_idx = bindex_idx * BINDEX_PAGE_SIZE;

        int32_t* meta_page = bpm_.GetPage(meta_idx);
        meta_.resize(PAGE_SIZE / sizeof(uint32_t));
        std::memcpy(meta_.data(), meta_page, PAGE_SIZE);

        a_start_page_ = meta_[0];
        b_size_ = meta_[1];
        b_start_base_ = 2;
        c_size_ = meta_[2 + b_size_];
        c_start_base_ = 3 + b_size_;
        d_start_page_ = meta_[c_start_base_ + c_size_];
        
        {
            int32_t* d_first_page = bpm_.GetPage(d_start_page_);
            d_size_ = *reinterpret_cast<uint64_t*>(d_first_page);
        }

    }

    void ReadA(std::vector<int32_t>& A) {
        read_array<int32_t>(a_start_page_,A);
    }

    
    void ReadB(int idx, std::vector<uint64_t>& B) {
        assert(idx >= 0 && idx < (int)b_size_);
        uint32_t start_page = meta_[b_start_base_ + idx];
        read_array<uint64_t>(start_page, B);
    }

    void ReadC(int idx, std::vector<uint32_t>& C) {
        assert(idx >= 0 && idx < (int)c_size_);
        uint32_t start_page = meta_[c_start_base_ + idx];
        read_array<uint32_t>(start_page, C);
    }

    int32_t ReadDElement(size_t idx){
        if (idx >= d_size_) {
            throw std::out_of_range("D index out of range");
        }

        size_t data_offset = sizeof(uint64_t) + idx * sizeof(int32_t);
        size_t page_offset = data_offset / PAGE_SIZE;
        size_t offset_in_page = data_offset % PAGE_SIZE;

        uint64_t target_page = d_start_page_ + page_offset;

        
        int32_t* page_ptr = bpm_.GetPage(target_page);

        
        int32_t value;
        std::memcpy(&value, reinterpret_cast<char*>(page_ptr) + offset_in_page, sizeof(int32_t));

        return value;
    }

    uint32_t ReadCElement(int i, size_t j, uint32_t& pos_size) {
        assert(i >= 0 && i < (int)c_size_);

        uint32_t start_page = meta_[c_start_base_ + i];

        int32_t* first_page = bpm_.GetPage(start_page);
        uint64_t array_size = *reinterpret_cast<uint64_t*>(first_page);
        pos_size = array_size;

        if (j >= array_size) {
            throw std::out_of_range("C[i][j] index out of range");
        }

        size_t data_offset = sizeof(uint64_t) + j * sizeof(uint32_t);
        size_t page_offset = data_offset / PAGE_SIZE;
        size_t offset_in_page = data_offset % PAGE_SIZE;

        uint64_t target_page = start_page + page_offset;

        int32_t* page_ptr = bpm_.GetPage(target_page);

        uint32_t value;
        std::memcpy(&value,
                    reinterpret_cast<char*>(page_ptr) + offset_in_page,
                    sizeof(uint32_t));

        return value;
    }

    void printBPMinfo(){
        bpm_.PrintStats();
    }

private:
    BufferPoolManager bpm_;
    std::vector<uint32_t> meta_;

    uint32_t a_start_page_;
    uint32_t b_size_;
    uint32_t b_start_base_;
    uint32_t c_size_;
    uint32_t c_start_base_;
    uint32_t d_start_page_;
    uint64_t d_size_;

    
    template <typename T>
    void read_array(uint32_t start_page, std::vector<T>& result) {
        int32_t* first_page = bpm_.GetPage(start_page);
        uint64_t array_size = *reinterpret_cast<uint64_t*>(first_page);
        size_t bytes = sizeof(uint64_t) + array_size * sizeof(T);
        size_t total_pages = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;

        result.resize(array_size);
        size_t data_bytes = array_size * sizeof(T);

        const size_t max_pages = bpm_.pool_pages_; 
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

            size_t chunk_offset;
            if (pages_read == 0) {
                chunk_offset = sizeof(uint64_t);
                chunk_bytes -= sizeof(uint64_t);
            } else {
                chunk_offset = 0;
            }

            size_t bytes_to_copy = std::min(chunk_bytes, data_bytes - bytes_copied);
            std::memcpy(reinterpret_cast<char*>(result.data()) + bytes_copied,
                        reinterpret_cast<char*>(buf) + chunk_offset,
                        bytes_to_copy);

            bytes_copied += bytes_to_copy;
            pages_read += chunk_pages;
        }

        assert(bytes_copied == data_bytes);
        return ;
    }
};


uint32_t scanAreaMapLessThan(std::vector<int32_t>& area_map_lower_bound, int32_t predicate ){
    uint32_t i = 0;
    for( ; i < area_map_lower_bound.size() ;i++){
        if( predicate <= area_map_lower_bound[i]  ){
            return i;
        }
    }
    return area_map_lower_bound.size() ;
}

uint32_t scanPositionArrayLessThan(uint32_t area_idx, int32_t predicate,BindexReader& reader ){
    uint32_t pos_size = 0;
    reader.ReadCElement(area_idx,0,pos_size);


    uint32_t first = 0;
    uint32_t last = pos_size - 1; 
    uint32_t ans = pos_size; 
    
    while (first <= last) {
        uint32_t mid = first + (last - first) / 2;
        
        if (reader.ReadDElement( reader.ReadCElement(area_idx,mid,pos_size) ) < predicate) {
            first = mid + 1; 
        } else {
            ans = mid;       
            last = mid - 1;  
        }
    }
    
    return ans - 1; 
}

const size_t num_buckets = 1000;
const uint64_t bucket_range = (1000000000ULL + num_buckets - 1) / num_buckets;
vector<vector<uint32_t>> buckets(num_buckets);

void refineDraft_PACK(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne, 
                    vector<uint32_t>& position_array){
    for (uint32_t pos = left_pos; pos <= right_pos; pos++) {
        uint32_t row_id = position_array[pos];
        buckets[row_id / bucket_range].push_back(row_id);
    }

    for (auto& bucket : buckets) {
        for (uint32_t row_id : bucket) {
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;
            if (refineToOne)
                result[entry_id] |= (1UL << id_in_entry);
            else
                result[entry_id] &= ~(1UL << id_in_entry);
        }
    }
}


int main() {
    for (auto& b : buckets)
        b.reserve(POS_NUM/2);
    
    auto start_total = std::chrono::high_resolution_clock::now();
    BindexReader reader("livebin.bin", 10000);  // 10000 -> 1%
    int32_t predicate = 1500;

    for(uint32_t p = 0 ; p < PACK_NUM ; p++){
        //cout << p << " " << endl;
        reader.ReadMeta(p);

        std::vector<int32_t> area_map_lower_bound ;
        reader.ReadA(area_map_lower_bound);
    
        uint32_t area_idx = scanAreaMapLessThan(area_map_lower_bound,predicate) - 1;
        //cout << "[scan] area_idx: " << area_idx << endl;

        uint32_t pos_size = 0;
        reader.ReadCElement(area_idx,0,pos_size);
        uint32_t pos_idx = scanPositionArrayLessThan(area_idx, predicate, reader);
        
        uint32_t left_pos = 0;
        uint32_t right_pos = 0;
        bool refineToOne = true;
        if( pos_idx  <=  (pos_size / 2)  ){
            left_pos = 0;
            right_pos = pos_idx;
        }else{
            left_pos = pos_idx+1;
            right_pos = pos_size - 1;
            area_idx++;
            refineToOne = false;
        }

        std::vector<uint32_t> position_array ;
        reader.ReadC(area_idx,position_array);
        //cout << "[scan] pos_array size: " << position_array.size() << endl;

        std::vector<uint64_t> filter_vector ;
        reader.ReadB(area_idx,filter_vector);
        //cout << "[scan] filter vector size: " << filter_vector.size() << endl;
        
        //auto start_ls = std::chrono::high_resolution_clock::now();
        refineDraft_PACK(left_pos,right_pos,filter_vector,refineToOne,position_array);
       // auto end_ls = std::chrono::high_resolution_clock::now();
        //double time_ls = std::chrono::duration<double>(end_ls - start_ls).count() * 1000;
        //cout << "refine time: " << time_ls  << " ms"<< endl;
    }

    auto end_total = std::chrono::high_resolution_clock::now();
    double time_total = std::chrono::duration<double>(end_total - start_total).count() * 1000;

    reader.printBPMinfo();
    cout << "total time: " << time_total  << " ms"<< endl;

    return 0;
}