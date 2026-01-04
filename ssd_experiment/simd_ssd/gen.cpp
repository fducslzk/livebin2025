#include <fcntl.h>
#include <unistd.h>
#include <cstdlib>
#include <cstdint>
#include <iostream>
#include <random>
#include <algorithm>
#include <cstring>
#include <vector>
#include <cmath>

int main() {
    const uint64_t N = 1'000'000'000ULL;       
    const size_t PAGE_SIZE = 4096;             
    const size_t INT_PER_PAGE = PAGE_SIZE / sizeof(int32_t);
    const size_t BATCH_PAGES = 1024;          
    const size_t BATCH = INT_PER_PAGE * BATCH_PAGES;

    const char* filename = "data_aligned.bin";
    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC | O_DIRECT, 0644);
    if (fd < 0) {
        perror("open failed");
        return 1;
    }

    void* buf;
    if (posix_memalign(&buf, PAGE_SIZE, BATCH * sizeof(int32_t)) != 0) {
        perror("posix_memalign failed");
        close(fd);
        return 1;
    }
    int32_t* buffer = static_cast<int32_t*>(buf);


    std::memset(buffer, 0, PAGE_SIZE);
    uint64_t* meta = reinterpret_cast<uint64_t*>(buffer);
    meta[0] = N;

    ssize_t bytes_written = 0;
    while (bytes_written < (ssize_t)PAGE_SIZE) {
        ssize_t ret = write(fd, reinterpret_cast<char*>(buffer) + bytes_written, PAGE_SIZE - bytes_written);
        if (ret < 0) {
            perror("write failed");
            free(buf);
            close(fd);
            return 1;
        }
        bytes_written += ret;
    }

    std::mt19937 rng(232); 
    std::uniform_int_distribution<int32_t> dist(0, 10000);

    uint64_t written_elements = 0;
    while (written_elements < N) {
        size_t cur = std::min(BATCH, N - written_elements);
        for (size_t i = 0; i < cur; ++i)
            buffer[i] = dist(rng);

        size_t remainder = cur % INT_PER_PAGE;
        if (remainder != 0) {
            size_t pad_start = cur;
            size_t pad_end = ((cur + INT_PER_PAGE - 1) / INT_PER_PAGE) * INT_PER_PAGE;
            for (size_t i = pad_start; i < pad_end; ++i)
                buffer[i] = 0; 
            cur = pad_end;
        }

        size_t total_bytes = cur * sizeof(int32_t);
        bytes_written = 0;
        while (bytes_written < (ssize_t)total_bytes) {
            ssize_t ret = write(fd, reinterpret_cast<char*>(buffer) + bytes_written,
                                total_bytes - bytes_written);
            if (ret < 0) {
                perror("write failed");
                free(buf);
                close(fd);
                return 1;
            }
            bytes_written += ret;
        }

        written_elements += cur - (cur % INT_PER_PAGE == 0 ? 0 : INT_PER_PAGE - remainder);
        if (written_elements % 100'000'000 == 0)
            std::cout << "Progress: " << (written_elements / 1'000'000) << "M / "
                      << (N / 1'000'000) << "M\n";
    }

    if (fsync(fd) != 0) {
        perror("fsync failed");
    }

    free(buf);
    close(fd);

    std::cout << "Aligned data generation complete: " << filename
              << " (Total elements: " << N
              << ", Size: " << ((N * sizeof(int32_t) + PAGE_SIZE) / (1024.0 * 1024 * 1024))
              << " GB including meta page)\n";

    return 0;
}
