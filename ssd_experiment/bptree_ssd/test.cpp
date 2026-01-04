#include <iostream>
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <cassert>
#include <stdexcept>

#include "BufferPoolManager.h"

using namespace std;

constexpr size_t BITS_PER_UNIT = sizeof(uint64_t) * 8;

uint32_t pool_page_size = 10000U;  // 10000 -> 1%
int32_t predicate = 1000;

uint32_t refine_num = 0;
void refine(uint64_t* bitmap, size_t pos) {
    size_t idx = pos / BITS_PER_UNIT;
    size_t bit = pos % BITS_PER_UNIT;
    bitmap[idx] |= ( uint64_t(1) << bit );
    refine_num++;
}

struct Node {
    int32_t id;
    bool is_leaf;
    int32_t filled;
    int32_t next;
    std::vector<int32_t> keys;
    //std::vector<uint32_t> values;
    std::vector<int32_t> children;
};

class BTreeReader {
public:
    BTreeReader(const char* filename, size_t pool_pages)
        : bpm_(filename, pool_pages)
    {
        int32_t* meta_page = bpm_.GetPage(0);
        if (!meta_page) throw std::runtime_error("Failed to read meta page");

        uint8_t* p = reinterpret_cast<uint8_t*>(meta_page);
        std::memcpy(&order_, p, 4); p += 4;
        std::memcpy(&root_, p, 4); p += 4;
        std::memcpy(&first_leaf_, p, 4); p += 4;
        std::memcpy(&n_items_, p, 8); p += 8;
        std::memcpy(&node_count_, p, 4); p += 4;
        std::memcpy(&first_data_page_, p, 8); p += 8;
        std::memcpy(&first_value_page_, p, 8); p += 8;
    }

    void getNodePos(uint32_t node_id,uint32_t& node_page , uint32_t& node_offset ) {
        uint32_t slots_per_page = PAGE_SIZE / 8;
        uint32_t mapping_page = 1 + node_id / slots_per_page;
        uint32_t offset_in_page = (node_id % slots_per_page) * 8;

        int32_t* page_ptr = bpm_.GetPage(mapping_page);
        if (!page_ptr) throw std::runtime_error("Failed to read mapping page");

        uint8_t* p = reinterpret_cast<uint8_t*>(page_ptr) + offset_in_page;
        
        std::memcpy(&node_page, p, 4); p += 4;
        std::memcpy(&node_offset, p, 4);
    }

    void getNode(uint32_t node_page, uint32_t node_offset, Node& nd) {
        int32_t* page_ptr = bpm_.GetPage(node_page);
        if (!page_ptr) throw std::runtime_error("Failed to read node page");

        uint8_t* p = reinterpret_cast<uint8_t*>(page_ptr) + node_offset;

        int32_t tmp_i32;
        uint32_t tmp_u32;

        std::memcpy(&nd.id, p, 4); p += 4;
        std::memcpy(&tmp_i32, p, 4); nd.is_leaf = (tmp_i32 != 0); p += 4;
        std::memcpy(&nd.filled, p, 4); p += 4;
        std::memcpy(&nd.next, p, 4); p += 4;

        // keys
        std::memcpy(&tmp_u32, p, 4); p += 4;
        nd.keys.resize(tmp_u32);
        std::memcpy(nd.keys.data(), p, tmp_u32 * 4); p += tmp_u32 * 4;

        // values
        //std::memcpy(&tmp_u32, p, 4); p += 4;
        //nd.values.resize(tmp_u32);
        //std::memcpy(nd.values.data(), p, tmp_u32 * 4); p += tmp_u32 * 4;

        // children
        std::memcpy(&tmp_u32, p, 4); p += 4;
        nd.children.resize(tmp_u32);
        std::memcpy(nd.children.data(), p, tmp_u32 * 4); p += tmp_u32 * 4;

    }

    void scan_less_than_batch(int32_t predicate,std::vector<uint64_t>& bitmap) {
        size_t bitmap_size = (n_items_ + BITS_PER_UNIT - 1) / BITS_PER_UNIT;
        bitmap.resize(bitmap_size, 0UL);

        if (root_ < 0 || node_count_ == 0) return;

        int32_t node_id = root_;
        Node nd;
        while (true) {
            uint32_t node_page, node_offset;
            getNodePos(node_id, node_page, node_offset);
            getNode(node_page, node_offset, nd);

            if (nd.is_leaf) break;

            auto it = std::lower_bound(nd.keys.begin(), nd.keys.end(), predicate);
            size_t pos = it - nd.keys.begin();
            if (pos >= nd.children.size()) pos = nd.children.size() - 1;
            node_id = nd.children[pos];
        }
        int32_t target_leaf_id = node_id;

        
        int32_t start_leaf_id = first_leaf_;
        int32_t end_leaf_id   = (int32_t)target_leaf_id - 1; 

        uint32_t bytes_per_leaf = uint32_t(order_) * sizeof(uint32_t);
        uint32_t values_per_page = uint32_t(PAGE_SIZE / bytes_per_leaf);
        if (values_per_page == 0)
            throw std::runtime_error("order too large: no values fit in one page");

        
        if (end_leaf_id >= start_leaf_id) {
            uint32_t first_leaf_index = uint32_t(start_leaf_id - first_leaf_);
            uint32_t last_leaf_index  = uint32_t(end_leaf_id - first_leaf_);

            uint32_t start_page = first_value_page_ + (uint32_t(first_leaf_index) / values_per_page);
            uint32_t end_page   = first_value_page_ + (uint32_t(last_leaf_index) / values_per_page);
            uint32_t total_pages = end_page - start_page + 1;
            //cout << "Continuous Read Page:" << total_pages << endl;

            const uint32_t MAX_CONTIGUOUS_PAGES = 1000U;  

            uint32_t pages_read = 0;
            while (pages_read < total_pages) {
                uint32_t remaining = total_pages - pages_read;
                uint32_t batch_pages = std::min(remaining, MAX_CONTIGUOUS_PAGES);

                int32_t* buf = bpm_.ReadContiguousPages(start_page + pages_read, (size_t)batch_pages);
                if (!buf)
                    throw std::runtime_error("ReadContiguousPages failed unexpectedly");

                for (uint32_t p = 0; p < batch_pages; ++p) {
                    uint32_t page_id = start_page + pages_read + p;
                    uint32_t page_leaf_base_index = (uint32_t(page_id - first_value_page_) * values_per_page);

                    for (uint32_t slot = 0; slot < values_per_page; ++slot) {
                        uint32_t leaf_index = page_leaf_base_index + slot;
                        if (leaf_index > last_leaf_index) break;

                        uint8_t* base = reinterpret_cast<uint8_t*>(buf) + p * PAGE_SIZE + slot * bytes_per_leaf;

                        for (uint32_t k = 0; k < (uint32_t)order_; ++k) {
                            uint32_t v;
                            memcpy(&v, base + k * 4, 4);
                            refine(bitmap.data(), v);
                        }
                    }
                }
                pages_read += batch_pages;
            }
        }

        {
            uint32_t node_page, node_offset;
            getNodePos(target_leaf_id, node_page, node_offset);
            getNode(node_page, node_offset, nd);

            uint32_t leaf_index = uint32_t(target_leaf_id - first_leaf_);
            uint64_t bytes_per_leaf = uint64_t(order_) * sizeof(uint32_t);
            uint64_t byte_offset = uint64_t(leaf_index) * bytes_per_leaf;
            uint64_t page_idx = first_value_page_ + (byte_offset / PAGE_SIZE);
            uint32_t offset_in_page = uint32_t(byte_offset % PAGE_SIZE);

            int32_t* page_vals = bpm_.GetPage(page_idx);
            if (!page_vals) throw std::runtime_error("Failed to read target value page");

            uint8_t* base = reinterpret_cast<uint8_t*>(page_vals) + offset_in_page;
            for (int j = 0; j < nd.filled; ++j) {
                if (nd.keys[j] >= predicate) break;
                uint32_t v;
                memcpy(&v, base + j * 4, 4);
                refine(bitmap.data(), v);
            }
        }
        
    }

    void printBPMStats() {
        bpm_.PrintStats();
    }

    int32_t order() const { return order_; }
    int32_t root() const { return root_; }
    int32_t first_leaf() const { return first_leaf_; }
    uint64_t n_items() const { return n_items_; }
    uint32_t node_count() const { return node_count_; }
    uint64_t first_data_page() const { return first_data_page_; }
    

private:
    BufferPoolManager bpm_;

    int32_t order_, root_, first_leaf_;
    uint64_t n_items_;
    uint32_t node_count_;
    uint64_t first_data_page_;
    uint64_t first_value_page_;
};






int main() {
    BTreeReader reader("btree.bin", pool_page_size);
    
    auto start_total = std::chrono::high_resolution_clock::now();  

    std::vector<uint64_t> res_bitmap;
    reader.scan_less_than_batch(predicate,res_bitmap);
    
    auto end_total = std::chrono::high_resolution_clock::now();
    double time_total = std::chrono::duration<double>(end_total - start_total).count() * 1000;
    
    reader.printBPMStats();
    cout << "\ntotal time: " << time_total  << " ms"<< endl;
    cout << "refine num: "<< refine_num << "\n";
    return 0;
}