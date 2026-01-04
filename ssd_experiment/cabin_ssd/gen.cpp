#include <iostream>
#include <vector>
#include <cstdint>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <cstring>
#include <cassert>
#include <cerrno>
#include <limits>
#include <string>
#include <fstream>
#include <algorithm>
#include <random>
#include <thread>
#include <functional>
#include <limits.h>


#include "cabin.hpp"

using namespace std;

constexpr size_t PAGE_SIZE = 4096;
#define PACK_ROW_NUM 1000000000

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
    //if ((size_t)SSIZE_MAX < max_chunk) max_chunk = (size_t)SSIZE_MAX;

    while (remaining > 0) {
        size_t to_write = remaining < max_chunk ? remaining : max_chunk;
        ssize_t written = pwrite(fd, ptr + (size - remaining), to_write, cur_off);
        if (written < 0) {
            perror("pwrite");
            return false;
        }
        if (written == 0) {
            cerr << "pwrite returned 0\n";
            return false;
        }
        remaining -= (size_t)written;
        cur_off += written;
    }
    return true;
}

template<typename T>
size_t write_array_aligned(int fd, off_t& offset, const vector<T>& arr) {
    uint64_t arr_size = static_cast<uint64_t>(arr.size());
    size_t header_bytes = sizeof(uint64_t);
    size_t data_bytes = arr.size() * sizeof(T);
    size_t total_bytes = header_bytes + data_bytes;
    size_t total_pages = (total_bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    void* page_buf = aligned_alloc_4k(PAGE_SIZE);
    if (!page_buf) return 0;

    memset(page_buf, 0, PAGE_SIZE);
    memcpy(page_buf, &arr_size, sizeof(uint64_t));
    size_t first_data_bytes = min(PAGE_SIZE - header_bytes, data_bytes);
    if (first_data_bytes > 0) {
        memcpy(reinterpret_cast<char*>(page_buf) + header_bytes, reinterpret_cast<const char*>(arr.data()), first_data_bytes);
    }
    if (!aligned_pwrite(fd, page_buf, PAGE_SIZE, offset)) { free(page_buf); return 0; }
    offset += PAGE_SIZE;

    size_t arr_byte_offset = first_data_bytes;
    for (size_t p = 1; p < total_pages; ++p) {
        memset(page_buf, 0, PAGE_SIZE);
        size_t to_copy = min<size_t>(PAGE_SIZE, data_bytes - arr_byte_offset);
        if (to_copy > 0) {
            memcpy(page_buf, reinterpret_cast<const char*>(arr.data()) + arr_byte_offset, to_copy);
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

    size_t max_chunk = (size_t)1 << 30; 
    //if ((size_t)SSIZE_MAX < max_chunk) max_chunk = (size_t)SSIZE_MAX;

    while (remaining > 0) {
        size_t to_read = remaining < max_chunk ? remaining : max_chunk;
        ssize_t read_bytes = pread(fd, ptr + (size - remaining), to_read, cur_off);
        if (read_bytes < 0) {
            perror("pread");
            return false;
        }
        if (read_bytes == 0) {
            cerr << "pread returned 0\n";
            return false;
        }
        remaining -= (size_t)read_bytes;
        cur_off += read_bytes;
    }
    return true;
}


template<typename T>
std::vector<T> read_array_aligned(int fd, uint32_t start_page) {
    off_t offset = static_cast<off_t>(start_page) * PAGE_SIZE;
    void* page_buf = aligned_alloc_4k(PAGE_SIZE);
    if (!page_buf) throw std::runtime_error("alloc failed");

    if (!aligned_pread(fd, page_buf, PAGE_SIZE, offset)) {
        free(page_buf);
        throw std::runtime_error("aligned_pread failed");
    }

    uint64_t arr_size = *reinterpret_cast<uint64_t*>(page_buf);
    std::vector<T> result(arr_size);

    size_t header_bytes = sizeof(uint64_t);
    size_t first_data_bytes = std::min<size_t>(PAGE_SIZE - header_bytes, arr_size * sizeof(T));
    memcpy(result.data(), reinterpret_cast<char*>(page_buf) + header_bytes, first_data_bytes);

    free(page_buf);

    size_t bytes_read = first_data_bytes;
    offset += PAGE_SIZE;

    while (bytes_read < arr_size * sizeof(T)) {
        void* page_buf2 = aligned_alloc_4k(PAGE_SIZE);
        if (!aligned_pread(fd, page_buf2, PAGE_SIZE, offset)) {
            free(page_buf2);
            throw std::runtime_error("aligned_pread failed in continuation");
        }
        size_t to_copy = std::min<size_t>(PAGE_SIZE, arr_size * sizeof(T) - bytes_read);
        memcpy(reinterpret_cast<char*>(result.data()) + bytes_read, page_buf2, to_copy);
        bytes_read += to_copy;
        offset += PAGE_SIZE;
        free(page_buf2);
    }

    return result;
}


void verify_complex_file(const char* filename, const Bindex<int32_t>& bindex) {
    int fd = open(filename, O_RDONLY | O_DIRECT);
    if (fd < 0) {
        perror("open verify");
        return;
    }

    void* meta_buf = aligned_alloc_4k(PAGE_SIZE);
    aligned_pread(fd, meta_buf, PAGE_SIZE, 0);
    uint32_t* meta = reinterpret_cast<uint32_t*>(meta_buf);

    uint32_t value_num = meta[0];
    uint32_t group_num = meta[1];
    uint32_t code_width = meta[2];
    uint32_t area_num = meta[3];
    uint32_t filter_vector_num = meta[4];
    uint32_t bitmap_vector_num = meta[5];

    uint32_t code_list_start = meta[6];
    uint32_t area_bound_start = meta[7];
    uint32_t area_pos_start = meta[8];
    uint32_t position_array_start = meta[9];

    size_t pos_filter_start_base = 10;
    size_t pos_raw_data_start = 10 + filter_vector_num;

    std::cout << "\n[Verify Meta]"
              << "\n  value_num=" << value_num
              << "\n  group_num=" << group_num
              << "\n  code_width=" << code_width
              << "\n  area_num=" << area_num
              << "\n  filter_vector_num=" << filter_vector_num
              << "\n  bitmap_vector_num=" << bitmap_vector_num
              << "\n  code_list_start=" << code_list_start
              << "\n  area_bound_start=" << area_bound_start
              << "\n  area_pos_start=" << area_pos_start
              << "\n  position_array_start=" << position_array_start
              << "\n  raw_data_key_start=" << meta[pos_raw_data_start] << "\n";

    
    auto code_list_read = read_array_aligned<uint32_t>(fd, code_list_start);
    assert(code_list_read == bindex.code_list);
    std::cout << " [PASS] code_list (" << code_list_read.size() << " elements)\n";

    
    auto area_bound_read = read_array_aligned<int32_t>(fd, area_bound_start);
    assert(area_bound_read == bindex.area_bound);
    std::cout << " [PASS] area_bound (" << area_bound_read.size() << " elements)\n";

    
    auto area_pos_read = read_array_aligned<uint32_t>(fd, area_pos_start);
    assert(area_pos_read == bindex.area_pos);
    std::cout << " [PASS] area_pos (" << area_pos_read.size() << " elements)\n";

    
    auto position_array_read = read_array_aligned<uint32_t>(fd, position_array_start);
    assert(position_array_read == bindex.position_array);
    std::cout << " [PASS] position_array (" << position_array_read.size() << " elements)\n";

    
    for (uint32_t i = 0; i < filter_vector_num; i++) {
        uint32_t page = meta[pos_filter_start_base + i];
        auto filter_read = read_array_aligned<uint64_t>(fd, page);
        assert(filter_read == bindex.filter_sketches[i]);
        std::cout << " [PASS] filter_sketch[" << i << "] (" << filter_read.size() << " elements)\n";
    }

    
    uint32_t raw_data_key_start = meta[pos_raw_data_start];
    auto raw_data_read = read_array_aligned<int32_t>(fd, raw_data_key_start);
    assert(raw_data_read == bindex.raw_data_key);
    std::cout << " [PASS] raw_data_key (" << raw_data_read.size() << " elements)\n";

    std::cout << "\n Verification passed successfully!\n";

    free(meta_buf);
    close(fd);
}


int main() {

    auto dice = std::bind(std::uniform_int_distribution<int32_t>(0,10000),std::default_random_engine(232));
    Bindex<int32_t> bindex_list;


    bindex_list.Init("lineitem",0,0);
    for (size_t id = 0; id < PACK_ROW_NUM; id++) {
        int32_t k = dice();
        //cout << value << endl;
        bindex_list.insertPair( k, id );
    }
    std::cout << "[Info] insert data end " << std::endl;


    bindex_list.buildBindex(8);
    std::cout << "[Info] build index end " << std::endl;


    const char* filename = "cabin.bin";
    int fd = open(filename, O_CREAT | O_WRONLY | O_TRUNC | O_DIRECT, 0644);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    uint32_t value_num = bindex_list.value_num;
    uint32_t group_num = bindex_list.group_num;
    uint32_t code_width = bindex_list.code_width;
    uint32_t area_num = bindex_list.area_num;
    uint32_t filter_vector_num = bindex_list.filter_vector_num;
    uint32_t bitmap_vector_num = bindex_list.bitmap_vector_num;

    vector<uint32_t> meta;
    meta.reserve(6 + 1 + 4 + filter_vector_num + 1);

    // six scalar meta
    meta.push_back(value_num);
    meta.push_back(group_num);
    meta.push_back(code_width);
    meta.push_back(area_num);
    meta.push_back(filter_vector_num);
    meta.push_back(bitmap_vector_num);

    // placeholders for start pages in same order:
    // code_list, area_bound, area_pos, position_array
    size_t pos_code_start = meta.size(); meta.push_back(0);
    size_t pos_area_bound_start = meta.size(); meta.push_back(0);
    size_t pos_area_pos_start = meta.size(); meta.push_back(0);
    size_t pos_position_array_start = meta.size(); meta.push_back(0);

    // for filter_sketches: we will append filter_vector_num start-page placeholders
    size_t pos_filter_start_base = meta.size();
    for (uint32_t i=0;i<filter_vector_num;i++) meta.push_back(0);

    // raw_data_key start
    size_t pos_raw_data_start = meta.size(); meta.push_back(0);

    // ---------------- write arrays in the required order ----------------
    off_t offset = PAGE_SIZE; // start from page 1
    uint32_t cur_page = 1;

    // 1) code_list (vector<uint32_t>)
    vector<uint32_t>& code_list = bindex_list.code_list;
    meta[pos_code_start] = cur_page;
    size_t pages = write_array_aligned<uint32_t>(fd, offset, code_list);
    cur_page += (uint32_t)pages;
    cout << "code list end" << endl;

    // 2) area_bound (vector<int32_t>)
    vector<int32_t>& area_bound = bindex_list.area_bound;
    meta[pos_area_bound_start] = cur_page;
    pages = write_array_aligned<int32_t>(fd, offset, area_bound);
    cur_page += (uint32_t)pages;
    cout << "area bound end" << endl;

    // 3) area_pos (vector<uint32_t>)
    vector<uint32_t>& area_pos = bindex_list.area_pos;
    meta[pos_area_pos_start] = cur_page;
    pages = write_array_aligned<uint32_t>(fd, offset, area_pos);
    cur_page += (uint32_t)pages;
    cout << "area pos end" << endl;

    // 4) position_array (vector<uint32_t>)
    vector<uint32_t>& position_array = bindex_list.position_array;
    meta[pos_position_array_start] = cur_page;
    pages = write_array_aligned<uint32_t>(fd, offset, position_array);
    cur_page += (uint32_t)pages;
    cout << "pos array end" << endl;

    // 5) filter_sketches : for each vector<uint64_t>, record start page then write it
    vector<vector<uint64_t>>& filter_sketches = bindex_list.filter_sketches;
    for (uint32_t i=0;i<filter_vector_num;i++){
        meta[pos_filter_start_base + i] = cur_page;
        pages = write_array_aligned<uint64_t>(fd, offset, filter_sketches[i]);
        cur_page += (uint32_t)pages;
    }
    cout << "filter sketches end" << endl;

    // 6) raw_data_key (vector<int32_t>)
    vector<int32_t>& raw_data_key = bindex_list.raw_data_key;
    meta[pos_raw_data_start] = cur_page;
    pages = write_array_aligned<int32_t>(fd, offset, raw_data_key);
    cur_page += (uint32_t)pages;
    cout << "raw data end" << endl;

    // ---------------- write meta page to page 0 ----------------
    size_t meta_bytes = meta.size() * sizeof(uint32_t);
    size_t meta_pages = (meta_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    size_t meta_total_bytes = meta_pages * PAGE_SIZE;

    void* meta_buf = aligned_alloc_4k(meta_total_bytes);
    if (!meta_buf) { close(fd); return 1; }
    memset(meta_buf, 0, meta_total_bytes);
    memcpy(meta_buf, meta.data(), meta_bytes);

    if (!aligned_pwrite(fd, meta_buf, meta_total_bytes, 0)) {
        free(meta_buf);
        close(fd);
        return 1;
    }
    free(meta_buf);

    fsync(fd);
    close(fd);

    cout << "Write done. total pages used (cur_page) = " << cur_page << endl;
    cout << "Meta summary:\n";
    cout << " value_num=" << value_num << " group_num=" << group_num
         << " code_width=" << code_width << " area_num=" << area_num
         << " filter_vector_num=" << filter_vector_num
         << " bitmap_vector_num=" << bitmap_vector_num << "\n";
    cout << " code_list_start=" << meta[pos_code_start]
         << " area_bound_start=" << meta[pos_area_bound_start]
         << " area_pos_start=" << meta[pos_area_pos_start]
         << " position_array_start=" << meta[pos_position_array_start] << "\n";
    for (uint32_t i=0;i<filter_vector_num;i++) {
        cout << " filter_sketch["<<i<<"] start=" << meta[pos_filter_start_base + i] << "\n";
    }
    cout << " raw_data_key_start=" << meta[pos_raw_data_start] << "\n";


    verify_complex_file("cabin.bin", bindex_list);

    return 0;
}
