#pragma once

#include <iostream>
#include <vector>
#include <algorithm>
#include <immintrin.h>
#include <thread>
#include <unordered_set>
#include <random>
#include <cstdint>
#include <mutex>
#include <thread>
#include <shared_mutex>
#include <functional>
#include <memory>
#include <cstdlib>
#include <cstring>   


using namespace std;

#define MAX_PACK 2000
#define PACK_NUM 1000
#define PACK_ROW_NUM 1000000
#define STANDARD_VECTOR_SIZE 31250

const size_t avx_alignment = 32;
const size_t bit_array_size = (PACK_ROW_NUM + 63) / 64;

auto dice_value = std::bind(std::uniform_int_distribution<int32_t>(0, 10000),std::default_random_engine(232));
auto dice_id = std::bind(std::uniform_int_distribution<uint32_t>(0U, PACK_ROW_NUM-10),std::default_random_engine(232));


template<typename T>
T* aligned_alloc(size_t alignment, size_t size) {
    void* ptr = nullptr;
    
    #if defined(_WIN32) || defined(_WIN64)
        ptr = _aligned_malloc(size * sizeof(T), alignment);
    #elif __STDC_VERSION__ >= 201112L
        ptr = std::aligned_alloc(alignment, size * sizeof(T));
    #else
        if (posix_memalign(&ptr, alignment, size * sizeof(T)) != 0) {
            ptr = nullptr;
        }
    #endif

    if (!ptr) throw std::bad_alloc();
    return static_cast<T*>(ptr);
}

void aligned_free(void* ptr) {
    #if defined(_WIN32) || defined(_WIN64)
        _aligned_free(ptr);
    #else
        free(ptr);
    #endif
}


template <typename KeyType>
class BindexPair{
public:
    KeyType key;
    uint32_t rowid;

    BindexPair(KeyType k, uint32_t v){
        key = k;
        rowid = v;
    }
};  

template <typename KeyType>
class Bindex{
public:

    string table_name;
    uint32_t key_column_id;
    uint32_t pack_id;

    vector<uint32_t> position_array;
    vector<BindexPair<KeyType>>  raw_data;
    vector<KeyType> raw_data_key;

    vector<KeyType> area_map_lower_bound;
    uint32_t area_size;
    uint32_t area_num;
    vector<vector<uint64_t>> filter_bit_vector;

    // mvcc delete
    uint32_t* delete_ids;
    uint32_t* delete_times;
    uint64_t* valid_draft;
    uint32_t  draft_num;
    uint32_t  delete_num;
    std::shared_mutex draft_mutex;
    mutex delete_mtx;
    
    // mvcc update
    uint32_t* update_ids;
    uint32_t* update_starts;
    uint32_t* update_ends;
    int32_t*  update_values;
    uint32_t  update_num;
    mutex update_mtx;

    
    Bindex() = default;
    Bindex(string tableName,uint32_t keyColumnId, uint32_t packId);
    void Init(string tableName,uint32_t keyColumnId, uint32_t packId);
    void insertPair(KeyType key , uint32_t rowid);

    void createPostitionArray();
    void createAreaMap(uint32_t area_size);
    void createFilterBitVector();
    void buildBindex(uint32_t area_size);
    string getInfo();

    uint32_t scanAreaMapLessThan(KeyType& predicate);
    uint32_t scanPositionArrayLessThan(KeyType& predicate ,uint32_t& area_idx);
    uint32_t scanAreaMapLessEqual(KeyType& predicate);
    uint32_t scanPositionArrayLessEqual(KeyType& predicate ,uint32_t& area_idx);

    void copyDraft(uint32_t& area_idx, vector<uint64_t>& result);
    void refineDraft(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne);
    void scanLessThan(KeyType& predicate , vector<uint64_t>& vector_bitmap );  
    void scanLessEqual(KeyType& predicate, vector<uint64_t>& vector_bitmap );
    void negationBitmap(vector<uint64_t>& vector_bitmap);
    void scanGreaterThan(KeyType& predicate, vector<uint64_t>& vector_bitmap );
    void scanGreaterEqual(KeyType& predicate, vector<uint64_t>& vector_bitmap );
    void scanEqual(KeyType& predicate, vector<uint64_t>& vector_bitmap);
    void scanNotEqual(KeyType& predicate, vector<uint64_t>& vector_bitmap);

    void init_mvcc_info();
    void update_1_per();
    void delete_1_per();
    void mvcc_update(uint32_t t_time , int32_t predicate , vector<uint64_t>& result, uint32_t size );
    void mvcc_delete(uint32_t t_time , vector<uint64_t>& result);
    void mvcc_scan_lessthan(KeyType& predicate,uint32_t& t_time,vector<uint64_t>& vector_bitmap);
    
};


template <typename KeyType>
Bindex<KeyType>::Bindex(string tableName,uint32_t keyColumnId, uint32_t packId){
    table_name = tableName;
    key_column_id = keyColumnId;
    pack_id = packId;
    raw_data.clear();
    raw_data_key.clear();
}

template <typename KeyType>
void Bindex<KeyType>::Init(string tableName,uint32_t keyColumnId, uint32_t packId){
    table_name = tableName;
    key_column_id = keyColumnId;
    pack_id = packId;
    raw_data.clear();
    raw_data_key.clear();
}

template <typename KeyType>
void Bindex<KeyType>::insertPair(KeyType key , uint32_t rowid){
    raw_data.push_back(BindexPair<KeyType>(key,rowid));
}

template <typename KeyType>
string Bindex<KeyType>::getInfo(){
    return "Bindex,\nTable:" + table_name + ",\nKeyColumn:" + to_string(key_column_id) 
            + ",\npackId:" + to_string(pack_id) + ",\nTotalRow:" + to_string(raw_data_key.size())
            + ",\nareaSize:" + to_string(area_size) + ",\nareaNum:" + to_string(area_num) 
            + "\n";
}


template <typename KeyType>
void Bindex<KeyType>::createPostitionArray(){
    vector<BindexPair<KeyType>> data_tmp(raw_data.begin(),raw_data.end());

    std::sort( data_tmp.begin() , data_tmp.end() , 
                [](const BindexPair<KeyType>& a , const BindexPair<KeyType>& b){return a.key < b.key ;} );

    for(size_t i = 0 ; i< data_tmp.size() ;i++){
        position_array.push_back(  data_tmp[i].rowid );
    }
}

template <typename KeyType>
void Bindex<KeyType>::createAreaMap(uint32_t area_size){
    this->area_size = area_size;
    this->area_num = position_array.size() / area_size ;
    if( position_array.size() % area_size  ){
        this->area_num++;
    }

    for(size_t i = 0 ; i  < area_num ;i++ ){
        KeyType key = raw_data[ position_array [i * area_size] ].key;
        area_map_lower_bound.push_back( key );
    }

}

template <typename KeyType>
void Bindex<KeyType>::createFilterBitVector(){
    uint32_t uint_count = position_array.size() / 64;
    if( position_array.size() % 64 ){
        uint_count++;
    }
    vector<uint64_t> filter_bit_tmp(uint_count,0u);
    for(size_t i = 0 ; i < position_array.size() ;i++){
        if( i % area_size == 0 ){
            filter_bit_vector.push_back(filter_bit_tmp);
        }
        uint32_t row_id = position_array[i];
        uint32_t entry_id = row_id / 64;
        uint32_t id_in_entry = row_id % 64;
        filter_bit_tmp[entry_id]  |=  (1UL << id_in_entry);
    }
    //! NOTE!
    filter_bit_vector.push_back(filter_bit_tmp); 
}


template <typename KeyType>
void Bindex<KeyType>::buildBindex(uint32_t area_size){
    createPostitionArray();
    createAreaMap(area_size);
    createFilterBitVector();
    for(size_t i = 0 ; i < raw_data.size() ;i++){
        raw_data_key.push_back( raw_data[i].key  );
    }
    std::vector<BindexPair<KeyType>>().swap(raw_data);
}

//! return the first area whose values all greater than predicate
//! need to conside < min  and > max  before this function
template <typename KeyType>
uint32_t Bindex<KeyType>::scanAreaMapLessThan(KeyType& predicate){
    uint32_t i = 0;
    for( ; i < area_map_lower_bound.size() ;i++){
        if( predicate <= area_map_lower_bound[i]  ){
            return i;
        }
    }
    return area_map_lower_bound.size() ;
}

template <typename KeyType>
uint32_t Bindex<KeyType>::scanPositionArrayLessThan(KeyType& predicate ,uint32_t& area_idx){
    uint32_t left = area_idx * area_size;
    uint32_t right = (area_idx + 1) * area_size - 1;
    if( right > position_array.size() ){
        right = position_array.size() - 1;
    }

    auto it = std::lower_bound( position_array.begin() + left , position_array.begin() + right + 1 ,
                        predicate , [&](const uint32_t& rowid , const KeyType& pred)
                                    { return raw_data_key[rowid] < pred;  } ) ;
    
    return ( std::distance(position_array.begin(), it)  - 1 ) ;
}


//! return the first area whose values all greater than predicate
//! need to conside < min  and > max  before this function
template <typename KeyType>
uint32_t Bindex<KeyType>::scanAreaMapLessEqual(KeyType& predicate){
    uint32_t i = 0;
    for( ; i < area_map_lower_bound.size() ;i++){
        if( predicate < area_map_lower_bound[i]  ){
            return i;
        }
    }
    return area_map_lower_bound.size() ;
}

template <typename KeyType>
uint32_t Bindex<KeyType>::scanPositionArrayLessEqual(KeyType& predicate ,uint32_t& area_idx){
    uint32_t left = area_idx * area_size;
    uint32_t right = (area_idx + 1) * area_size - 1;
    if( right > position_array.size() ){
        right = position_array.size() - 1;
    }

    auto it = std::lower_bound( position_array.begin() + left , position_array.begin() + right + 1 ,
                        predicate , [&](const uint32_t& rowid , const KeyType& pred)
                                    { return raw_data_key[rowid] <= pred;  } ) ;
    
    return ( std::distance(position_array.begin(), it)  - 1 ) ;
}


template <typename KeyType>
void Bindex<KeyType>::copyDraft(uint32_t& area_idx, vector<uint64_t>& result){
    result.clear();
    result.assign( filter_bit_vector[area_idx].begin() , filter_bit_vector[area_idx].end()  );

}

template <typename KeyType>
void Bindex<KeyType>::refineDraft(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne){

    if( refineToOne ){
        for( uint32_t pos = left_pos ; pos <= right_pos ; pos++ ){
            uint32_t row_id = position_array[pos];
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;
            result[entry_id]  |=  (1UL << id_in_entry);
        }
    }else{
        for( uint32_t pos = left_pos ; pos <= right_pos ; pos++ ){
            uint32_t row_id = position_array[pos];
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;
            result[entry_id]  &=  (~(1UL << id_in_entry)) ;
        }
    }
}


template <typename KeyType>
void Bindex<KeyType>::scanLessThan(KeyType& predicate ,vector<uint64_t>& vector_bitmap ){
    uint32_t area_idx = scanAreaMapLessThan(predicate) - 1;
    uint32_t pos_idx = scanPositionArrayLessThan(predicate,area_idx);

    uint32_t left_pos = 0;
    uint32_t right_pos = 0;
    bool refineToOne = true;
    if( (pos_idx - area_idx * area_size) <=  (area_size / 2)  ){
        left_pos = area_idx * area_size;
        right_pos = pos_idx;
    }else{
        area_idx++;
        left_pos = pos_idx+1;
        right_pos = area_idx * area_size - 1;
        if( right_pos > position_array.size() ){
            right_pos = position_array.size() - 1 ;
        }
        refineToOne = false;
    }
    //cout << "refine: " <<  refineToOne  << " left: " << left_pos << " right: " << right_pos << endl;
    copyDraft(area_idx,vector_bitmap);
    refineDraft(left_pos,right_pos,vector_bitmap,refineToOne);
}

template <typename KeyType>
void Bindex<KeyType>::scanLessEqual(KeyType& predicate ,vector<uint64_t>& vector_bitmap ){
    //cout << predicate << endl;
    uint32_t area_idx = scanAreaMapLessEqual(predicate) - 1;
    //cout << "area_idx:" << area_idx << endl;
    uint32_t pos_idx = scanPositionArrayLessEqual(predicate,area_idx);
    //cout << "pos_idx:" << pos_idx << endl;
    
    uint32_t left_pos = 0;
    uint32_t right_pos = 0;
    bool refineToOne = true;
    if( (pos_idx - area_idx * area_size) <=  (area_size / 2)  ){
        left_pos = area_idx * area_size;
        right_pos = pos_idx;
    }else{
        area_idx++;
        left_pos = pos_idx+1;
        right_pos = area_idx * area_size - 1;
        if( right_pos > position_array.size() ){
            right_pos = position_array.size() - 1 ;
        }
        refineToOne = false;
    }
    //cout << "refine: " <<  refineToOne  << " left: " << left_pos << " right: " << right_pos << endl;
    copyDraft(area_idx,vector_bitmap);
    refineDraft(left_pos,right_pos,vector_bitmap,refineToOne);
}

template <typename KeyType>
void Bindex<KeyType>::negationBitmap(vector<uint64_t>& vector_bitmap ){
    size_t size = vector_bitmap.size();
    size_t i = 0;
    for (; i + 3 < size; i += 4) {
        __m256i vec = _mm256_loadu_si256((__m256i *)(&vector_bitmap[i]));
        vec = ~vec;
        //vec = _mm256_xor_si256(vec, _mm256_set1_epi64x(0xFFFFFFFFFFFFFFFF));
        _mm256_storeu_si256((__m256i *)(&vector_bitmap[i]), vec);
    }
    for (; i < size; ++i) {
        vector_bitmap[i] = ~vector_bitmap[i];
    }
}

template <typename KeyType>
void Bindex<KeyType>::scanGreaterThan(KeyType& predicate ,vector<uint64_t>& vector_bitmap ){
    scanLessEqual(predicate,vector_bitmap);
    negationBitmap(vector_bitmap);
}

template <typename KeyType>
void Bindex<KeyType>::scanGreaterEqual(KeyType& predicate ,vector<uint64_t>& vector_bitmap ){
    scanLessThan(predicate,vector_bitmap);
    negationBitmap(vector_bitmap);
}

template <typename KeyType>
void Bindex<KeyType>::scanEqual(KeyType& predicate ,vector<uint64_t>& vector_bitmap ){
    uint32_t lower_area_idx = scanAreaMapLessThan(predicate) - 1;
    uint32_t lower_pos_idx = scanPositionArrayLessThan(predicate,lower_area_idx) + 1 ;
    uint32_t upper_area_idx = scanAreaMapLessEqual(predicate) - 1;
    uint32_t upper_pos_idx = scanPositionArrayLessEqual(predicate,upper_area_idx);
    
    // !need to consider skew data!
    uint32_t bitmap_size = filter_bit_vector[0].size();
    vector_bitmap.resize(bitmap_size,0u);
    refineDraft(lower_pos_idx,upper_pos_idx,vector_bitmap,true);
}

template <typename KeyType>
void Bindex<KeyType>::scanNotEqual(KeyType& predicate ,vector<uint64_t>& vector_bitmap ){
    uint32_t lower_area_idx = scanAreaMapLessThan(predicate) - 1;
    uint32_t lower_pos_idx = scanPositionArrayLessThan(predicate,lower_area_idx) + 1 ;
    uint32_t upper_area_idx = scanAreaMapLessEqual(predicate) - 1;
    uint32_t upper_pos_idx = scanPositionArrayLessEqual(predicate,upper_area_idx);
    
    // !need to consider skew data!
    uint32_t bitmap_size = filter_bit_vector[0].size();
    vector_bitmap.resize(bitmap_size,0xFFFFFFFFFFFFFFFF);
    refineDraft(lower_pos_idx,upper_pos_idx,vector_bitmap,false);
}



template <typename KeyType>
void Bindex<KeyType>::init_mvcc_info(){
    delete_ids = aligned_alloc<uint32_t>(avx_alignment, PACK_ROW_NUM);
    delete_times = aligned_alloc<uint32_t>(avx_alignment, PACK_ROW_NUM);
    valid_draft = aligned_alloc<uint64_t>(avx_alignment, bit_array_size);
    for (size_t i = 0; i < bit_array_size; ++i) {
        valid_draft[i] = UINT64_MAX;
    }

    
    delete_num = 0;
    draft_num = 0;
    
    update_ids = aligned_alloc<uint32_t>(avx_alignment, PACK_ROW_NUM);
    update_starts = aligned_alloc<uint32_t>(avx_alignment, PACK_ROW_NUM);
    update_ends = aligned_alloc<uint32_t>(avx_alignment, PACK_ROW_NUM);
    update_values = aligned_alloc<int32_t>(avx_alignment, PACK_ROW_NUM);
    update_num = 0;
}

template <typename KeyType>
void Bindex<KeyType>::update_1_per(){
    update_mtx.lock();

    uint32_t before_num = update_num;
    uint32_t after_num = before_num + PACK_ROW_NUM/100U;
    for(uint32_t i = before_num ; i < after_num ; i++ ){
        update_ids[i] = dice_id();
        update_starts[i] = i;
        update_ends[i] = UINT32_MAX;
        update_values[i] = dice_value();
    }
    update_num = after_num;

    update_mtx.unlock();

}

template <typename KeyType>
void Bindex<KeyType>::delete_1_per(){
    delete_mtx.lock();

    uint32_t before_num = delete_num;
    uint32_t after_num = before_num + PACK_ROW_NUM/100U;
    for(uint32_t i = before_num ; i < after_num ; i++ ){
        delete_ids[i] = dice_id();
        delete_times[i] = i;
    }
    delete_num = after_num;

    if( delete_num % 50000U == 0  && delete_num > 0U ){
        std::unique_lock wlock(draft_mutex);
        for(uint32_t idx = draft_num ; idx < delete_num ; idx++){
            uint32_t row_id = delete_ids[idx];
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;
            valid_draft[entry_id]  &=  (~(1UL << id_in_entry)) ;
        }
        draft_num = delete_num;
    }

    delete_mtx.unlock();

}

template <typename KeyType>
void Bindex<KeyType>::mvcc_update(uint32_t t_time , int32_t predicate , vector<uint64_t>& result, uint32_t size ){
    const __m256i v_t_time = _mm256_set1_epi32(t_time);
    const __m256i v_predicate = _mm256_set1_epi32(predicate);

    for (uint32_t i = 0; i < size; i += 8) {
        __m256i v_start = _mm256_load_si256((__m256i*)&update_starts[i]);
        __m256i v_end = _mm256_load_si256((__m256i*)&update_ends[i]);

        __m256i time_mask = _mm256_and_si256(
            _mm256_cmpgt_epi32(v_t_time, v_start), // t_time > start
            _mm256_cmpgt_epi32(v_end, v_t_time)    // end > t_time
        );

        __m256i v_val = _mm256_load_si256((__m256i*)&update_values[i]);
        __m256i val_mask = _mm256_cmpgt_epi32(v_predicate, v_val); // predicate > val


        int time_bits = _mm256_movemask_ps(_mm256_castsi256_ps(time_mask));
        int val_cond_bits = _mm256_movemask_ps(_mm256_castsi256_ps(val_mask));

        while (time_bits) {
            int idx = __builtin_ctz(time_bits);
            uint32_t id = update_ids[i + idx];
            uint32_t entry = id >> 6;
            uint64_t bit = 1ULL << (id & 0x3F);

            if ((val_cond_bits >> idx) & 1) {
                result[entry] |= bit;    
            } else {
                result[entry] &= ~bit;   
            }

            time_bits ^= (1 << idx);    
        }

        if (i + 64 < size) {
            _mm_prefetch((char*)&update_starts[i + 64], _MM_HINT_T0);
            _mm_prefetch((char*)&update_ends[i + 64], _MM_HINT_T0);
            _mm_prefetch((char*)&update_values[i + 64], _MM_HINT_T0);
        }
    }

    for (uint32_t i = (size & ~0x7); i < size; ++i) {
        if (update_starts[i] < t_time && t_time < update_ends[i]) {
            uint32_t id = update_ids[i];
            uint32_t entry = id >> 6;
            uint64_t bit = 1ULL << (id & 0x3F);

            if (update_values[i] < predicate) {
                result[entry] |= bit;
            } else {
                result[entry] &= ~bit;
            }
        }
    }
}

template <typename KeyType>
void Bindex<KeyType>::mvcc_delete(uint32_t t_time , vector<uint64_t>& result){
    uint32_t upper_num = min(t_time,delete_num) ;
    for( uint32_t pos = draft_num ; pos < upper_num ; pos++ ){
        uint32_t row_id = delete_ids[pos];
        uint32_t entry_id = row_id / 64;
        uint32_t id_in_entry = row_id % 64;
        result[entry_id]  &=  (~(1UL << id_in_entry)) ;
    }
    
    std::shared_lock lock(draft_mutex); // read lock for valid draft
    uint32_t total_size = result.size();
    for (uint32_t i = 0; i + 3 < total_size; i += 4) {
        __m256i vec1 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(&result[i]));
        __m256i vec2 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(&valid_draft[i]));
        vec1 =_mm256_and_si256(vec1, vec2);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(&result[i]), vec1);
    }
}


template <typename KeyType>
void Bindex<KeyType>::mvcc_scan_lessthan(KeyType& predicate,uint32_t& t_time,vector<uint64_t>& vector_bitmap){
    scanLessThan(predicate,vector_bitmap);
    mvcc_update(t_time,predicate,vector_bitmap,update_num);

    std::shared_lock rlock(draft_mutex);
    mvcc_delete(t_time,vector_bitmap);

}