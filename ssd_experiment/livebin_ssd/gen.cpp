#include <iostream>
#include <vector>
#include <fstream>
#include <algorithm>
#include <random>
#include <thread>
#include <functional>
#include <cstdint>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <cstring>
#include <cassert>
#include <cerrno>
#include <limits.h> 

#include "livebin.hpp"

using namespace std;

#define PACK_NUM 1
#define PACK_ROW_NUM 1000000000
#define STANDARD_VECTOR_SIZE 31250000


typedef int32_t KeyType;
constexpr size_t PAGE_SIZE = 4096;


void* aligned_alloc_4k(size_t size) {
    void* ptr = nullptr;
    if (posix_memalign(&ptr, PAGE_SIZE, size) != 0) {
        perror("posix_memalign");
        return nullptr;
    }
    memset(ptr, 0, size);
    return ptr;
}


bool aligned_pwrite(int fd, const void* buf, size_t size, off_t offset) {
    const char* ptr = reinterpret_cast<const char*>(buf);
    size_t remaining = size;
    off_t cur_off = offset;

    
    size_t max_chunk = (size_t)1 << 30; // 1GB
    if ((size_t)SSIZE_MAX < max_chunk) max_chunk = (size_t)SSIZE_MAX;

    while (remaining > 0) {
        size_t to_write = remaining < max_chunk ? remaining : max_chunk;
        ssize_t written = pwrite(fd, ptr + (size - remaining), to_write, cur_off);
        if (written < 0) {
            perror("pwrite");
            return false;
        }
        if (written == 0) {
            std::cerr << "pwrite returned 0\n";
            return false;
        }
        remaining -= (size_t)written;
        cur_off += written;
    }
    return true;
}


template<typename T>
size_t write_array_aligned(int fd, off_t& offset, const std::vector<T>& arr) {
    uint64_t arr_size = static_cast<uint64_t>(arr.size());
    size_t header_bytes = sizeof(uint64_t);
    size_t data_bytes = arr.size() * sizeof(T);
    size_t total_bytes = header_bytes + data_bytes;
    size_t total_pages = (total_bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    
    void* page_buf = aligned_alloc_4k(PAGE_SIZE);
    if (!page_buf) return 0;

    size_t bytes_written = 0;
    
    std::memset(page_buf, 0, PAGE_SIZE);
    std::memcpy(page_buf, &arr_size, sizeof(uint64_t));
    size_t first_data_bytes = std::min(PAGE_SIZE - header_bytes, data_bytes);
    if (first_data_bytes > 0) {
        std::memcpy(reinterpret_cast<char*>(page_buf) + header_bytes, reinterpret_cast<const char*>(arr.data()), first_data_bytes);
    }
    if (!aligned_pwrite(fd, page_buf, PAGE_SIZE, offset)) { free(page_buf); return 0; }
    offset += PAGE_SIZE;
    bytes_written += first_data_bytes;

    
    size_t arr_byte_offset = first_data_bytes; 
    for (size_t p = 1; p < total_pages; ++p) {
        std::memset(page_buf, 0, PAGE_SIZE);
        size_t to_copy = std::min<size_t>(PAGE_SIZE, data_bytes - arr_byte_offset);
        if (to_copy > 0) {
            std::memcpy(page_buf, reinterpret_cast<const char*>(arr.data()) + arr_byte_offset, to_copy);
            arr_byte_offset += to_copy;
        }
        if (!aligned_pwrite(fd, page_buf, PAGE_SIZE, offset)) { free(page_buf); return 0; }
        offset += PAGE_SIZE;
    }

    free(page_buf);
    return total_pages;
}


bool aligned_pread(int fd, void* buf, size_t size, off_t offset) {
    char* ptr = reinterpret_cast<char*>(buf);
    size_t remaining = size;
    off_t cur_off = offset;

    size_t max_chunk = (size_t)1 << 30; // 1GB
    if ((size_t)SSIZE_MAX < max_chunk) max_chunk = (size_t)SSIZE_MAX;

    while (remaining > 0) {
        size_t to_read = remaining < max_chunk ? remaining : max_chunk;
        ssize_t n = pread(fd, ptr + (size - remaining), to_read, cur_off);
        if (n < 0) {
            perror("pread");
            return false;
        }
        if (n == 0) {
            std::cerr << "pread returned 0 (EOF?)\n";
            return false;
        }
        remaining -= (size_t)n;
        cur_off += n;
    }
    return true;
}


template<typename T>
std::vector<T> read_array_aligned(int fd, uint32_t start_page) {
    off_t offset = static_cast<off_t>(start_page) * PAGE_SIZE;

    
    void* page_buf = aligned_alloc_4k(PAGE_SIZE);
    if (!page_buf) throw std::bad_alloc();
    if (!aligned_pread(fd, page_buf, PAGE_SIZE, offset)) { free(page_buf); throw std::runtime_error("pread failed"); }
    uint64_t arr_size = *reinterpret_cast<uint64_t*>(page_buf);
    
    size_t bytes = sizeof(uint64_t) + arr_size * sizeof(T);
    size_t total_pages = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    std::vector<T> result;
    result.resize(arr_size);

    
    size_t first_data_bytes = std::min<size_t>(PAGE_SIZE - sizeof(uint64_t), arr_size * sizeof(T));
    if (first_data_bytes > 0) {
        std::memcpy(reinterpret_cast<char*>(result.data()), reinterpret_cast<char*>(page_buf) + sizeof(uint64_t), first_data_bytes);
    }
    free(page_buf);

    size_t copied_bytes = first_data_bytes;
    
    for (size_t p = 1; p < total_pages; ++p) {
        void* pb = aligned_alloc_4k(PAGE_SIZE);
        if (!pb) throw std::bad_alloc();
        if (!aligned_pread(fd, pb, PAGE_SIZE, offset + static_cast<off_t>(p) * PAGE_SIZE)) { free(pb); throw std::runtime_error("pread failed"); }
        size_t to_copy = std::min<size_t>(PAGE_SIZE, arr_size * sizeof(T) - copied_bytes);
        if (to_copy > 0) {
            std::memcpy(reinterpret_cast<char*>(result.data()) + copied_bytes, pb, to_copy);
            copied_bytes += to_copy;
        }
        free(pb);
    }

    return result;
}





int main() {
    
    auto dice = std::bind(std::uniform_int_distribution<KeyType>(0,10000),std::default_random_engine(232));
    vector<Bindex<KeyType>> bindex_list(PACK_NUM);

    for(uint32_t p = 0 ; p < PACK_NUM; p++){
        bindex_list[p].Init("lineitem",0,0);
        for (size_t id = 0; id < PACK_ROW_NUM; id++) {
            KeyType k = dice();
            //cout << value << endl;
            bindex_list[p].insertPair( k, id );
        }
    }
    std::cout << "[Info] insert data end " << std::endl;


    for(uint32_t p = 0 ; p < PACK_NUM ; p++){
        bindex_list[p].buildBindex(STANDARD_VECTOR_SIZE);
    }
    std::cout << "[Info] build index end " << std::endl;

    const char* filename = "livebin.bin";
    int fd = open(filename, O_CREAT | O_WRONLY | O_TRUNC | O_DIRECT, 0644);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    off_t offset = 0; 
    uint32_t cur_page = 0;

    for(uint32_t p = 0 ; p < PACK_NUM ; p++ ){

        std::vector<int32_t>& a = bindex_list[p].area_map_lower_bound;
        std::vector<std::vector<uint64_t>>& b = bindex_list[p].filter_bit_vector;
        std::vector<std::vector<uint32_t>>& c = bindex_list[p].position_array;
        std::vector<int32_t>& d = bindex_list[p].raw_data_key;


        std::vector<uint32_t> meta;
        off_t p_meta_offset = offset;

        meta.push_back(0); 
        meta.push_back(b.size());
        size_t meta_b_start = meta.size();
        meta.resize(meta_b_start + b.size(), 0); 

        meta.push_back(c.size());
        size_t meta_c_start = meta.size();
        meta.resize(meta_c_start + c.size(), 0); 

        meta.push_back(0); 

        offset += PAGE_SIZE; 
        cur_page += 1;

        
        meta[0] = cur_page;
        size_t a_pages = write_array_aligned(fd, offset, a);
        cur_page += a_pages;

  
        for (size_t i = 0; i < b.size(); ++i) {
            meta[meta_b_start + i] = cur_page;
            size_t pages = write_array_aligned(fd, offset, b[i]);
            cur_page += pages;
        }

        
        for (size_t i = 0; i < c.size(); ++i) {
            meta[meta_c_start + i] = cur_page;
            size_t pages = write_array_aligned(fd, offset, c[i]);
            cur_page += pages;
        }
   
        meta.back() = cur_page;
        size_t d_pages = write_array_aligned(fd, offset, d);
        cur_page += d_pages;
   
        size_t meta_bytes = meta.size() * sizeof(uint32_t);
        size_t meta_pages = (meta_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
        size_t meta_total_bytes = meta_pages * PAGE_SIZE;

        void* meta_buf = aligned_alloc_4k(meta_total_bytes);
        std::memcpy(meta_buf, meta.data(), meta_bytes);

        if (!aligned_pwrite(fd, meta_buf, meta_total_bytes, p_meta_offset)) {
            free(meta_buf);
            close(fd);
            return 1;
        }

        free(meta_buf);
        

        std::cout << p << " File written successfully (" << cur_page << " pages total)\n";
        std::cout << "Meta info:\n";
        std::cout << "  a_start_page=" << meta[0]
                << ", b_size=" << b.size()
                << ", c_size=" << c.size()
                << ", d_start_page=" << meta.back() << "\n";

    }

    fsync(fd);
    close(fd);
    
    return 0;
}