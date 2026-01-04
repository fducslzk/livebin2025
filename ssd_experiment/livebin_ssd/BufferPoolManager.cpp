#include "BufferPoolManager.h"

BufferPoolManager::BufferPoolManager(const char* filename, size_t pool_pages)
    : pool_pages_(pool_pages), fd_(-1),
      hits_(0), misses_(0), io_reads_(0), page_reads_(0) {
    
    auto start = std::chrono::high_resolution_clock::now();
    
    init_time_ = 0;
    rand_time_ = 0;
    cont_time_ = 0;

    rand_pages_ = 0;
    cont_pages_ = 0;
    rand_io_ = 0;
    cont_io_ = 0;

    fd_ = open(filename, O_RDONLY | O_DIRECT);
    if (fd_ < 0) {
        perror("open failed");
        throw std::runtime_error("open failed");
    }

    size_t pool_bytes = pool_pages_ * PAGE_SIZE;
    if (posix_memalign(&pool_base_, PAGE_SIZE, pool_bytes) != 0) {
        perror("posix_memalign failed");
        close(fd_);
        throw std::runtime_error("posix_memalign failed");
    }
    std::memset(pool_base_, 0, pool_bytes);


    frames_.resize(pool_pages_);
    frame_to_page_.resize(pool_pages_, INVALID_PAGE_ID);
    frame_lru_iter_.resize(pool_pages_);

    for (size_t i = 0; i < pool_pages_; ++i) {
        frames_[i] = reinterpret_cast<int32_t*>(
            reinterpret_cast<char*>(pool_base_) + i * PAGE_SIZE);
        free_list_.push_back(i);
    }

    std::cout << "BufferPoolManager with: " << pool_pages_
              << " pages (" << pool_bytes / 1024.0 / 1024.0 << " MB)\n";
    auto end = std::chrono::high_resolution_clock::now();
    init_time_ += std::chrono::duration<double>(end - start).count() * 1000;
}

BufferPoolManager::~BufferPoolManager() {
    if (pool_base_) free(pool_base_);
    if (fd_ >= 0) close(fd_);
}

int32_t* BufferPoolManager::GetPage(uint64_t page_id) {
    auto start = std::chrono::high_resolution_clock::now();

    page_reads_++;
    rand_pages_++;

    auto it = page_table_.find(page_id);
    if (it != page_table_.end()) {
        size_t frame_id = it->second;
        touch_lru(frame_id);
        ++hits_;
        return frames_[frame_id];
    }

    ++misses_;

    size_t frame_id;
    if (!free_list_.empty()) {
        frame_id = free_list_.back();
        free_list_.pop_back();
    } else {
        if (lru_list_.empty()) {
            std::cerr << "LRU empty but no free frames\n";
            return nullptr;
        }
        uint64_t victim_page = lru_list_.back();
        lru_list_.pop_back();
        auto vit = page_table_.find(victim_page);
        assert(vit != page_table_.end());
        frame_id = vit->second;
        page_table_.erase(vit);
        frame_to_page_[frame_id] = INVALID_PAGE_ID;
    }

    off_t offset = static_cast<off_t>(page_id) * PAGE_SIZE;
    ssize_t ret = pread(fd_, frames_[frame_id], PAGE_SIZE, offset);
    if (ret != (ssize_t)PAGE_SIZE) {
        if (ret < 0) perror("pread failed");
        else std::cerr << "Partial read in GetPage: " << ret << " bytes\n";
        return nullptr;
    }
    ++io_reads_;
    ++rand_io_;

    page_table_[page_id] = frame_id;
    frame_to_page_[frame_id] = page_id;
    lru_list_.push_front(page_id);
    frame_lru_iter_[frame_id] = lru_list_.begin();

    auto end = std::chrono::high_resolution_clock::now();
    rand_time_ += std::chrono::duration<double>(end - start).count() * 1000;

    return frames_[frame_id];
}

int32_t* BufferPoolManager::ReadContiguousPages(uint64_t start_page_id, size_t page_count) {
    auto start = std::chrono::high_resolution_clock::now();

    page_reads_ += page_count;
    cont_pages_ += page_count;

    if (page_count > frames_.size()) {
        std::cerr << "ReadContiguousPages: requested page_count exceeds buffer pool size\n";
        return nullptr;
    }

    size_t bytes_to_read = page_count * PAGE_SIZE;
    char* dest = reinterpret_cast<char*>(frames_[0]);

    for (size_t i = 0; i < page_count; ++i) {
        uint64_t old_page = frame_to_page_[i];
        if (old_page != INVALID_PAGE_ID) {
            lru_list_.erase(frame_lru_iter_[i]);
            frame_lru_iter_[i] = lru_list_.end();
            page_table_.erase(old_page);
            frame_to_page_[i] = INVALID_PAGE_ID;
        }
    }



    const size_t MAX_READ_CHUNK = (1UL << 30) ;   // (1UL << 30)
    size_t bytes_read = 0;
    off_t file_offset = static_cast<off_t>(start_page_id) * PAGE_SIZE;

    while (bytes_read < bytes_to_read) {
        size_t this_read = std::min(bytes_to_read - bytes_read, MAX_READ_CHUNK);
        ssize_t ret = pread(fd_, dest + bytes_read, this_read, file_offset + bytes_read);

        if (ret < 0) {
            perror("pread failed in ReadContiguousPages");
            return nullptr;
        }
        if (ret == 0) {
            std::cerr << "Warning: unexpected EOF while reading contiguous pages\n";
            break;
        }
        bytes_read += ret;
        io_reads_++;
        cont_io_++;
    }

    if (bytes_read != bytes_to_read) {
        std::cerr << "Warning: partial read in ReadContiguousPages ("
                  << bytes_read << "/" << bytes_to_read << " bytes)\n";
    }



    for (size_t i = 0; i < page_count; ++i) {
        uint64_t page_id = start_page_id + i;
        page_table_[page_id] = i;
        frame_to_page_[i] = page_id;
        lru_list_.push_front(page_id);
        frame_lru_iter_[i] = lru_list_.begin();
    }

    auto end = std::chrono::high_resolution_clock::now();
    double seg_time = std::chrono::duration<double>(end - start).count() * 1000 ;
    cont_time_ += seg_time;

    return frames_[0];
}

void BufferPoolManager::touch_lru(size_t frame_id) {
    auto it = frame_lru_iter_[frame_id];
    if (it == lru_list_.end()) return;
    uint64_t page_id = *it;
    lru_list_.erase(it);
    lru_list_.push_front(page_id);
    frame_lru_iter_[frame_id] = lru_list_.begin();
}

void BufferPoolManager::PrintStats() const {
    std::cout << "\nBufferPool stats: \npool_pages: " << pool_pages_
                << " \nio_reads: " << io_reads_ << std::endl;
    std::cout << "rand io  : " << rand_io_ <<  "\n";   
    std::cout << "cont io  : " << cont_io_ << " \n\n";
    
    std::cout << "page reads: " << page_reads_ <<  "\n";   
    std::cout << "cont page: " << cont_pages_ << " \n";
    std::cout << "rand page: " << rand_pages_ << " \n";
    std::cout << "hits: " << hits_ << " \nmisses: " << misses_ << std::endl;
    double hit_ratio = (hits_ + misses_) ? (double)hits_ / (hits_ + misses_) : 0.0;
    std::cout << "Hit ratio: " << (hit_ratio * 100.0) << "%\n\n";

    std::cout << "init time: " << init_time_ << " ms\n";
    std::cout << "rand time: " << rand_time_ << " ms\n";
    std::cout << "cont time: " << cont_time_ << " ms\n";
    std::cout << "i/o  time: " << ( rand_time_ + cont_time_ ) << " ms\n" ;

}


