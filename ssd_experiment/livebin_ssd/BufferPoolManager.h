#pragma once

#include <unordered_map>
#include <vector>
#include <list>
#include <fcntl.h>
#include <unistd.h>
#include <cstdlib>
#include <cstdint>
#include <iostream>
#include <cstring>
#include <cassert>
#include <stdexcept>
#include <chrono>

constexpr size_t PAGE_SIZE = 4096;
constexpr size_t INTS_PER_PAGE = PAGE_SIZE / sizeof(int32_t);
constexpr uint64_t INVALID_PAGE_ID = UINT64_MAX;

class BufferPoolManager {
public:

    size_t pool_pages_;  // pool capcity

    double init_time_;
    double rand_time_;
    double cont_time_;

    uint32_t rand_pages_;
    uint32_t cont_pages_;
    uint32_t rand_io_;
    uint32_t cont_io_;
    
    BufferPoolManager(const char* filename, size_t pool_pages);
    ~BufferPoolManager();

    BufferPoolManager(const BufferPoolManager&) = delete;
    BufferPoolManager& operator=(const BufferPoolManager&) = delete;

    int32_t* GetPage(uint64_t page_id);
    int32_t* ReadContiguousPages(uint64_t start_page_id, size_t page_count);

    void PrintStats() const;


private:
    
    int fd_;
    void* pool_base_ = nullptr;   // total base address
    std::vector<int32_t*> frames_;      // base address of each page

    std::list<uint64_t> lru_list_;    // lru list of page_id
    std::vector<std::list<uint64_t>::iterator> frame_lru_iter_;  // frame_id -> lru_list_iterator

    std::unordered_map<uint64_t, size_t> page_table_;  // page_id -> frame_id
    std::vector<uint64_t> frame_to_page_;            // frame_id -> page_id
    
    std::vector<size_t> free_list_;   // free list of frame_id 

    uint64_t hits_;
    uint64_t misses_;
    uint64_t io_reads_;
    uint64_t page_reads_;

    void touch_lru(size_t frame_id);
};


