#include <iostream>
#include <vector>
#include <fstream>
#include <algorithm>
#include <random>
#include <thread>
#include <functional>
#include <fcntl.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <sys/stat.h>
#include <sys/types.h>
#include <cassert>

#include "columnsketch.hpp"

using namespace std;

#define PACK_NUM 1
#define PACK_ROW_NUM 1000000000
typedef int32_t KeyType;

constexpr size_t PAGE_SIZE = 4096;

bool aligned_write(int fd, const void* buffer, size_t size, size_t offset) {
    ssize_t written = pwrite(fd, buffer, size, offset);
    if (written < 0) {
        perror("pwrite failed");
        return false;
    }
    if ((size_t)written != size) {
        std::cerr << "Partial write: " << written << "/" << size << " bytes\n";
        return false;
    }
    return true;
}

bool WriteAlignedABC(const char* filename,
                     const std::vector<int32_t>& a,
                     const std::vector<int8_t>& b,
                     const std::vector<int32_t>& c) {
    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC | O_DIRECT, 0644);
    if (fd < 0) {
        perror("open failed");
        return false;
    }

    size_t a_bytes = a.size() * sizeof(int32_t);
    size_t a_pages = (a_bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    size_t b_bytes = b.size() * sizeof(int8_t);
    size_t b_pages = (b_bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    size_t c_bytes = c.size() * sizeof(int32_t);
    size_t c_pages = (c_bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    uint64_t b_start_page = 1 + a_pages;
    uint64_t c_start_page = 1 + a_pages + b_pages;

    std::cout << "[Info] a.size=" << a.size() << " (" << a_pages << " pages), "
              << "b.size=" << b.size() << " (" << b_pages << " pages), "
              << "c.size=" << c.size() << " (" << c_pages << " pages)\n"
              << "b_start_page=" << b_start_page << ", c_start_page=" << c_start_page << "\n";

    
    void* buf = nullptr;
    if (posix_memalign(&buf, PAGE_SIZE, PAGE_SIZE) != 0) {
        perror("posix_memalign failed");
        close(fd);
        return false;
    }

    
    std::memset(buf, 0, PAGE_SIZE);
    uint64_t* meta = reinterpret_cast<uint64_t*>(buf);
    meta[0] = static_cast<uint64_t>(a.size());
    meta[1] = static_cast<uint64_t>(b.size());
    meta[2] = static_cast<uint64_t>(c.size());
    meta[3] = static_cast<uint64_t>(b_start_page);
    meta[4] = static_cast<uint64_t>(c_start_page);

    if (!aligned_write(fd, buf, PAGE_SIZE, 0)) {
        free(buf);
        close(fd);
        return false;
    }

    
    size_t bytes_written = 0;
    size_t offset = PAGE_SIZE; 
    while (bytes_written < a_bytes) {
        size_t chunk = std::min(PAGE_SIZE, a_bytes - bytes_written);
        std::memset(buf, 0, PAGE_SIZE);
        std::memcpy(buf, reinterpret_cast<const char*>(a.data()) + bytes_written, chunk);
        if (!aligned_write(fd, buf, PAGE_SIZE, offset)) {
            free(buf);
            close(fd);
            return false;
        }
        offset += PAGE_SIZE;
        bytes_written += chunk;
    }

    
    bytes_written = 0;
    while (bytes_written < b_bytes) {
        size_t chunk = std::min(PAGE_SIZE, b_bytes - bytes_written);
        std::memset(buf, 0, PAGE_SIZE);
        std::memcpy(buf, reinterpret_cast<const char*>(b.data()) + bytes_written, chunk);
        if (!aligned_write(fd, buf, PAGE_SIZE, offset)) {
            free(buf);
            close(fd);
            return false;
        }
        offset += PAGE_SIZE;
        bytes_written += chunk;
    }

    
    bytes_written = 0;
    while (bytes_written < c_bytes) {
        size_t chunk = std::min(PAGE_SIZE, c_bytes - bytes_written);
        std::memset(buf, 0, PAGE_SIZE);
        std::memcpy(buf, reinterpret_cast<const char*>(c.data()) + bytes_written, chunk);
        if (!aligned_write(fd, buf, PAGE_SIZE, offset)) {
            free(buf);
            close(fd);
            return false;
        }
        offset += PAGE_SIZE;
        bytes_written += chunk;
    }

    std::cout << "[Done] total written "
              << offset / 1024.0 / 1024.0 << " MB ("
              << offset / PAGE_SIZE << " pages)\n";

    free(buf);
    close(fd);
    return true;
}


int main() {

    
    auto dice = std::bind(std::uniform_int_distribution<KeyType>(0,10000),std::default_random_engine(232));
    vector<Bindex<KeyType>> bindex_list(PACK_NUM);

    for(size_t p = 0 ; p < PACK_NUM ; p++){
        bindex_list[p].Init("lineitem",0,p);
        for (size_t id = 0; id < PACK_ROW_NUM; id++) {
            KeyType k = dice();
            bindex_list[p].insertPair( k, id );
        }
    }
    std::cout << "[Info] insert data end " << std::endl;

    for( size_t p = 0 ; p < PACK_NUM ; p++){
        bindex_list[p].buildBindex();
        //std::cout << bindex_list[p].getInfo() << std::endl;
    }
    std::cout << "[Info] build index end " << std::endl;
    
    if (!WriteAlignedABC("columnsketch.bin",bindex_list[0].code_lower_bound ,bindex_list[0].data_code , bindex_list[0].raw_data_key)) {
        std::cerr << "Write failed!\n";
        return 1;
    }

    return 0;
}