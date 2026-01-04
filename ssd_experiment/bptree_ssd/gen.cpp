#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>
#include <random>
#include <chrono>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <string>

using namespace std;

constexpr size_t PAGE_SIZE = 4096;

using CODE = int32_t;
using POSTYPE = uint32_t;
using BITS = uint64_t;

constexpr size_t BITS_PER_UNIT = sizeof(BITS) * 8;

inline void refine(BITS* bitmap, size_t pos) {
    size_t index = pos / BITS_PER_UNIT;
    size_t bit_pos = pos % BITS_PER_UNIT;
    bitmap[index] |= (BITS(1) << (BITS_PER_UNIT - 1 - bit_pos));
}


struct Node {
    int id;                        
    bool is_leaf;                  
    int filled;                    
    vector<CODE> keys;             
    vector<POSTYPE> values;        
    vector<int> children;          
    int next;                      

    Node(bool leaf = false) : id(-1), is_leaf(leaf), filled(0), next(-1) {}

    CODE max_key() const {
        return filled > 0 ? keys[filled - 1] : CODE(0);
    }

    int lower_bound_index(CODE key) const {
        return int(lower_bound(keys.begin(), keys.begin() + filled, key) - keys.begin());
    }
};


class BPTreeVec {
public:
    int order;                 
    vector<Node> nodes;        
    int root;                  
    int first_leaf;            
    size_t n_items;            

    explicit BPTreeVec(int order_) : order(order_), root(-1), first_leaf(-1), n_items(0) {
        assert(order >= 3);
    }

    
    void build_index(const vector<int32_t>& data) {
        n_items = data.size();
        if (n_items == 0) return;

        vector<pair<int32_t, uint32_t>> pairs;
        pairs.reserve(n_items);
        for (uint32_t i = 0; i < n_items; i++)
            pairs.emplace_back(data[i], i);

        sort(pairs.begin(), pairs.end(),
             [](auto& a, auto& b) { return a.first < b.first; });

        
        vector<int> current_layer;
        for (size_t i = 0; i < pairs.size(); i += order) {
            Node leaf(true);
            leaf.id = (int)nodes.size();
            size_t end = min(pairs.size(), i + order);
            leaf.filled = int(end - i);
            leaf.keys.reserve(order);
            leaf.values.reserve(order);
            for (size_t j = i; j < end; j++) {
                leaf.keys.push_back(pairs[j].first);
                leaf.values.push_back(pairs[j].second);
            }
            if (!nodes.empty()) nodes.back().next = leaf.id;
            nodes.push_back(leaf);
            current_layer.push_back(leaf.id);
            if (first_leaf == -1) first_leaf = leaf.id;
        }

        
        while (current_layer.size() > 1) {
            vector<int> next_layer;
            for (size_t i = 0; i < current_layer.size(); i += order) {
                Node internal(false);
                internal.id = (int)nodes.size();
                size_t end = min(current_layer.size(), i + order);
                internal.filled = int(end - i);
                internal.keys.reserve(order);
                internal.children.reserve(order);

                for (size_t j = i; j < end; j++) {
                    int child_idx = current_layer[j];
                    internal.children.push_back(child_idx);
                    internal.keys.push_back(nodes[child_idx].max_key());
                }

                nodes.push_back(internal);
                next_layer.push_back(internal.id);
            }
            current_layer.swap(next_layer);
        }
        root = current_layer.front();
    }

    
    vector<BITS> scan_less_than(int32_t predicate) const {
        size_t bitmap_size = (n_items + BITS_PER_UNIT - 1) / BITS_PER_UNIT;
        vector<BITS> bitmap(bitmap_size, 0);

        if (root == -1) return bitmap;

        int node_idx = root;
        while (!nodes[node_idx].is_leaf) {
            const Node& nd = nodes[node_idx];
            int pos = nd.lower_bound_index(predicate);
            if (pos == nd.filled) pos = nd.filled - 1;
            node_idx = nd.children[pos];
        }

        const Node& target_leaf = nodes[node_idx];
        int pos_in_leaf = target_leaf.lower_bound_index(predicate);

        int cur = first_leaf;
        while (cur != node_idx && cur != -1) {
            const Node& leaf = nodes[cur];
            for (int j = 0; j < leaf.filled; j++)
                refine(bitmap.data(), leaf.values[j]);
            cur = leaf.next;
        }

        for (int j = 0; j < pos_in_leaf; j++)
            refine(bitmap.data(), target_leaf.values[j]);

        return bitmap;
    }

    void check_scan(const vector<int32_t>& data, 
                    const vector<BITS>& bitmap,
                    int32_t predicate) {
        cout << "Checking scan result for predicate < " << predicate << " ..." << endl;
        size_t errors = 0;
        for (size_t i = 0; i < data.size(); i++) {
            bool truth = (data[i] < predicate);
            size_t idx = i / BITS_PER_UNIT;
            size_t bit_pos = i % BITS_PER_UNIT;
            bool bit = (bitmap[idx] >> (BITS_PER_UNIT - 1 - bit_pos)) & 1;

            if (truth != bit) {
                cout << "Error at i=" << i << ", data=" << data[i]
                    << ", truth=" << truth << ", bit=" << bit << endl;
                errors++;
                if (errors > 10) {
                    cout << "Too many errors, abort check." << endl;
                    break;
                }
            }
        }
        if (errors == 0)
            cout << "CHECK PASSED" << endl;
        else
            cout << "CHECK FAILED, total errors = " << errors << endl;
    }
    
};


static size_t serialized_node_size(const Node& nd) {
    size_t sz = 4 + 4 + 4 + 4; // id, is_leaf, filled, next
    sz += 4 + nd.keys.size() * 4;
    //sz += 4 + nd.values.size() * 4;
    sz += 4 + nd.children.size() * 4;
    return sz;
}

static void write_page_aligned(int fd, const void* buf, uint64_t page_index) {
    off_t offset = (off_t)page_index * PAGE_SIZE;
    ssize_t w = pwrite(fd, buf, PAGE_SIZE, offset);
    if (w != (ssize_t)PAGE_SIZE) {
        perror("pwrite");
        //fprintf(stderr, "page=%" PRIu64 " written=%zd errno=%d\n", page_index, w, errno);
        exit(1);
    }
}

void serialize_bptree_to_file(const BPTreeVec& tree, const string& filename) {
    uint32_t node_count = tree.nodes.size();
    uint64_t mapping_bytes = node_count * 8ULL;
    uint32_t mapping_pages = (mapping_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    uint64_t first_data_page = 1 + mapping_pages;
    uint64_t first_value_page = 0 ;

    struct Loc { uint32_t page; uint32_t offset; };
    vector<Loc> locs(node_count);

    uint64_t cur_page = first_data_page;
    uint32_t offset_in_page = 0;
    for (uint32_t i = 0; i < node_count; ++i) {
        size_t sz = serialized_node_size(tree.nodes[i]);
        if (sz > PAGE_SIZE) {
            fprintf(stderr, "Error: Node %u size %zu > 4KB\n", i, sz);
            exit(1);
        }
        if (offset_in_page + sz > PAGE_SIZE) {
            ++cur_page;
            offset_in_page = 0;
        }
        locs[i] = { (uint32_t)cur_page, offset_in_page };
        offset_in_page += sz;
    }

    first_value_page = cur_page+1;

    int fd = open(filename.c_str(), O_CREAT | O_WRONLY | O_TRUNC | O_DIRECT, 0644); 
    if (fd < 0) { perror("open"); exit(1); }

    void* pagebuf = nullptr;
    if (posix_memalign(&pagebuf, PAGE_SIZE, PAGE_SIZE) != 0) {
        perror("posix_memalign");
        close(fd);
        exit(1);
    }

    memset(pagebuf, 0, PAGE_SIZE);
    uint8_t* p = (uint8_t*)pagebuf;
    memcpy(p, &tree.order, 4); p += 4;
    memcpy(p, &tree.root, 4); p += 4;
    memcpy(p, &tree.first_leaf, 4); p += 4;
    memcpy(p, &tree.n_items, 8); p += 8;
    memcpy(p, &node_count, 4); p += 4;     
    memcpy(p, &first_data_page, 8); p += 8;
    memcpy(p, &first_value_page, 8); p += 8;
    write_page_aligned(fd, pagebuf, 0);

    {
        uint64_t total_written = 0;
        uint64_t total_entries = node_count;
        uint64_t page_index = 1;
        while (total_written < total_entries) {
            memset(pagebuf, 0, PAGE_SIZE);
            uint8_t* p = (uint8_t*)pagebuf;
            uint32_t slots = PAGE_SIZE / 8;
            uint32_t cnt = min<uint64_t>(slots, total_entries - total_written);
            for (uint32_t i = 0; i < cnt; ++i) {
                uint32_t idx = total_written + i;
                memcpy(p, &locs[idx].page, 4); p += 4;
                memcpy(p, &locs[idx].offset, 4); p += 4;
            }
            write_page_aligned(fd, pagebuf, page_index++);
            total_written += cnt;
        }
    }


    {
        uint8_t* buf = (uint8_t*)pagebuf;
        uint64_t cur_write_page = first_data_page;
        memset(buf, 0, PAGE_SIZE);

        for (uint32_t i = 0; i < node_count; ++i) {
            const Node& nd = tree.nodes[i];
            size_t sz = serialized_node_size(nd);
            vector<uint8_t> tmp(sz);
            uint8_t* q = tmp.data();

            auto w_i32 = [&](int32_t v){ memcpy(q, &v, 4); q += 4; };
            auto w_u32 = [&](uint32_t v){ memcpy(q, &v, 4); q += 4; };

            // header
            w_i32(nd.id);
            w_i32(nd.is_leaf ? 1 : 0);
            w_i32(nd.filled);
            w_i32(nd.next);

            // keys
            w_u32(nd.keys.size());
            for (auto k : nd.keys) w_i32(k);
            
            // values
            //w_u32(nd.values.size());
            //for (auto v : nd.values) w_u32(v);
            
            // children
            w_u32(nd.children.size());
            for (auto c : nd.children) w_i32(c);

            uint32_t target_page = locs[i].page;
            uint32_t target_offset = locs[i].offset;

            if (cur_write_page != target_page) {
                write_page_aligned(fd, pagebuf, cur_write_page);
                memset(buf, 0, PAGE_SIZE);
                cur_write_page = target_page;
            }
            memcpy(buf + target_offset, tmp.data(), tmp.size());
        }
        write_page_aligned(fd, pagebuf, cur_write_page);
    }


    {
        uint8_t* buf = (uint8_t*)pagebuf;
        memset(buf, 0, PAGE_SIZE);
        uint64_t cur_write_page = first_value_page;
        uint32_t offset_in_page = 0;

        int32_t cur_leaf = tree.first_leaf;
        while (cur_leaf != -1) {
            const Node& leaf = tree.nodes[cur_leaf];
            if (!leaf.is_leaf) {
                cur_leaf = leaf.next;
                cout << "error leaf not Continuous" << endl;
                continue;
            }

            
            uint32_t sz = (leaf.values.size() * 4);
            if (offset_in_page + sz > PAGE_SIZE) {
                
                write_page_aligned(fd, buf, cur_write_page);
                memset(buf, 0, PAGE_SIZE);
                ++cur_write_page;
                offset_in_page = 0;
            }

            uint8_t* p = buf + offset_in_page;

            for (uint32_t v : leaf.values) {
                memcpy(p, &v, 4);
                p += 4;
            }
            offset_in_page += sz;

            cur_leaf = leaf.next;
        }

        
        if (offset_in_page > 0)
            write_page_aligned(fd, buf, cur_write_page);
    }

    fsync(fd);
    free(pagebuf);
    close(fd);

    cout << "write down: " << filename << endl;
}



int main() {
  // create random small dataset and test
    vector<int32_t> data;
    const int N = 1000000000;
    data.reserve(N);
    std::mt19937 rng(232);
    std::uniform_int_distribution<int32_t> dist(0, 10000);
    for (int i = 0; i < N; ++i) data.push_back(dist(rng));

    BPTreeVec tree(100);
    tree.build_index(data);

    // test several predicates
    for (int t = 0; t < 10; ++t) {
        int32_t pred = dist(rng) % 1000;

        auto start_total = std::chrono::high_resolution_clock::now();
        auto bm = tree.scan_less_than(pred);
        auto end_total = std::chrono::high_resolution_clock::now();
        double time_total = std::chrono::duration<double>(end_total - start_total).count() * 1000;
        cout << "[scan] time: " << time_total  << " ms"<< endl;

        tree.check_scan(data,bm,pred);
    }
    cout << "random tests passed" << endl;

    serialize_bptree_to_file(tree,"btree.bin");

    return 0;
}

