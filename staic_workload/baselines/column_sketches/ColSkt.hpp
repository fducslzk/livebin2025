#pragma once

#include <iostream>
#include <vector>
#include <algorithm>
#include <immintrin.h>
#include <thread>
#include <unordered_set>
#include <random>
#include "timer.hpp"
#include <cstdint>
#include <cstring>

using namespace std;

template <typename KeyType>
class ColSktPair{
public:
    KeyType key;
    uint32_t rowid;

    ColSktPair(KeyType k, uint32_t v){
        key = k;
        rowid = v;
    }
};  

template <typename KeyType>
class ColSkt{
public:

    string table_name;
    uint32_t key_column_id;
    uint32_t pack_id;


    vector<ColSktPair<KeyType>>  raw_data;
    vector<KeyType> raw_data_key;

    vector<KeyType> code_lower_bound;  // code i value range:  [code_lower_bound[i], code_lower_bound[i+1] )
    vector<int8_t> data_code;

    vector<uint32_t> res_32;
    

   
    ColSkt() = default;
    ColSkt(string tableName,uint32_t keyColumnId, uint32_t packId);
    void Init(string tableName,uint32_t keyColumnId, uint32_t packId);
    void insertPair(KeyType key , uint32_t rowid);

    void buildColSkt(uint32_t area_size);
    string getInfo();
    int8_t getCode(KeyType key);

    void convert32to64(vector<uint32_t>& from, vector<uint64_t>& to );
    void scanLessThan(KeyType predicate , vector<uint64_t>& vector_bitmap );  
    void scanLessEqual(KeyType predicate, vector<uint64_t>& vector_bitmap );

    void scanGreaterThan(KeyType predicate, vector<uint64_t>& vector_bitmap );
    void scanGreaterEqual(KeyType predicate, vector<uint64_t>& vector_bitmap );
    void scanEqual(KeyType predicate, vector<uint64_t>& vector_bitmap);
    void scanNotEqual(KeyType predicate, vector<uint64_t>& vector_bitmap);
    void scanBetween(KeyType left_pred, KeyType right_pred, vector<uint64_t>& res1 , vector<uint64_t>& res2 );   // [left_pred,right_pred]
};


template <typename KeyType>
ColSkt<KeyType>::ColSkt(string tableName,uint32_t keyColumnId, uint32_t packId){
    table_name = tableName;
    key_column_id = keyColumnId;
    pack_id = packId;
    raw_data.clear();
    raw_data_key.clear();
}

template <typename KeyType>
void ColSkt<KeyType>::Init(string tableName,uint32_t keyColumnId, uint32_t packId){
    table_name = tableName;
    key_column_id = keyColumnId;
    pack_id = packId;
    raw_data.clear();
    raw_data_key.clear();
}

template <typename KeyType>
void ColSkt<KeyType>::insertPair(KeyType key , uint32_t rowid){
    raw_data.push_back(ColSktPair<KeyType>(key,rowid));
}

template <typename KeyType>
string ColSkt<KeyType>::getInfo(){
    for(int32_t i = 0 ; i < 256 ; i++ ){
        cout << "code: " << i-128 << " lower_bound: " << code_lower_bound[i] << endl; 
    }
    return "Column Sketches!";
}

template <typename KeyType>
int8_t ColSkt<KeyType>::getCode(KeyType key){
    auto it = std::lower_bound( code_lower_bound.begin(), code_lower_bound.end() , key ) ;
    int32_t idx =  std::distance(code_lower_bound.begin(), it) - 1  ;
    if(idx < 255 && key == code_lower_bound[idx+1]  ) idx++;
    return static_cast<int8_t>(idx - 128);
}

template <typename KeyType>
void ColSkt<KeyType>::buildColSkt(uint32_t area_size){
    for(size_t i = 0 ; i < raw_data.size() ;i++){
        raw_data_key.push_back( raw_data[i].key  );
    }
    
    std::sort( raw_data.begin() , raw_data.end() , 
                [](const ColSktPair<KeyType>& a , const ColSktPair<KeyType>& b){return a.key < b.key ;} );

    
    uint32_t code_num = 256U;
    uint32_t stride = raw_data.size() / code_num;
    for(uint32_t i = 0 ; i < code_num ;i++){
        uint32_t idx = i * stride;
        code_lower_bound.push_back( raw_data[idx].key );
    }

    for(uint32_t i = 0 ; i < raw_data_key.size() ; i++){
        data_code.push_back( getCode(raw_data_key[i]));
    }
    std::vector<ColSktPair<KeyType>>().swap(raw_data);
    uint32_t num_int32 = (raw_data_key.size() + 31)/32;
    res_32.resize(num_int32);
}

template <typename KeyType>
void ColSkt<KeyType>::convert32to64(vector<uint32_t>& from, vector<uint64_t>& to ){
    size_t n = from.size();
    //size_t to_size = (n + 1) / 2;  
    //to.resize(to_size,0U);  

    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&from[i]));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(&to[i/2]), v);
    }

    for (; i + 4 <= n; i += 4) {
        __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(&from[i]));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(&to[i/2]), v);
    }
  
    for (; i < n; i += 2) {
        if (i + 1 < n) {
            to[i/2] = (static_cast<uint64_t>(from[i+1]) << 32) | from[i];
        } else {
            to[i/2] = from[i]; 
        }
    }
    
    /*
    for (uint64_t k = 0; k < n * 32; k++) {
        uint64_t entry_id = k / 64;
        uint64_t bit_pos = k % 64;
        int bit_64 = (to[entry_id] & (1ULL << bit_pos)) ? 1 : 0; 

        uint32_t from_idx = k / 32;
        uint32_t from_bit = k % 32;
        int bit_32 = (from[from_idx] & (1U << from_bit)) ? 1 : 0;

        if (bit_32 != bit_64) {
            cout << "error at: " << k << ", " << bit_32 << ":" << bit_64 << endl;
        }
    }
    cout << "convert success" << endl;
    */
}


template <typename KeyType>
void ColSkt<KeyType>::scanLessThan(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    int8_t pred_code = getCode(predicate);
    size_t n = raw_data_key.size();
    const __m256i v_pred_code = _mm256_set1_epi8(pred_code);
    vector<uint32_t> equal_candidates; 

    uint32_t idx = 0;
    for(; idx + 32 <= n ; idx += 32){
        __m256i v_codes = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&data_code[idx]));

        __m256i v_lt_mask = _mm256_cmpgt_epi8(v_pred_code, v_codes); 
        uint32_t lt_mask = _mm256_movemask_epi8(v_lt_mask);
        res_32[idx / 32] = lt_mask;

        __m256i v_eq_mask = _mm256_cmpeq_epi8(v_pred_code, v_codes);
        uint32_t eq_mask = _mm256_movemask_epi8(v_eq_mask);
        uint32_t tmp = eq_mask;

        while (tmp) {
            uint32_t mask = tmp & -tmp;  
            uint32_t j = __builtin_ctz(tmp);
            tmp ^= mask;  
            equal_candidates.push_back(idx + j);
        }
    }

    for(uint32_t pos : equal_candidates) {
        if (raw_data_key[pos] < predicate) {
            uint32_t entry_id = pos / 32;
            uint32_t bit_pos = pos % 32;
            res_32[entry_id] |= (1U << bit_pos);
        }
    }

    if( idx < n ){
        uint32_t tail_bitmap = 0;
        uint32_t tail_start = idx / 32;
        for( ; idx < n; ++idx) {
            if (raw_data_key[idx] < predicate) {
                tail_bitmap |= (1U << (idx % 32));
            }
        }
        if(tail_bitmap) 
            res_32[tail_start] = tail_bitmap;
    }
    
    convert32to64(res_32,vector_bitmap);
}

template <typename KeyType>
void ColSkt<KeyType>::scanLessEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    int8_t pred_code = getCode(predicate);
    size_t n = raw_data_key.size();
    const __m256i v_pred_code = _mm256_set1_epi8(pred_code);
    vector<uint32_t> equal_candidates; 

    uint32_t idx = 0;
    for(; idx + 32 <= n ; idx += 32){
        __m256i v_codes = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&data_code[idx]));

        __m256i v_lt_mask = _mm256_cmpgt_epi8(v_pred_code, v_codes); 
        uint32_t lt_mask = _mm256_movemask_epi8(v_lt_mask);
        res_32[idx / 32] = lt_mask;

        __m256i v_eq_mask = _mm256_cmpeq_epi8(v_pred_code, v_codes);
        uint32_t eq_mask = _mm256_movemask_epi8(v_eq_mask);
        uint32_t tmp = eq_mask;

        while (tmp) {
            uint32_t mask = tmp & -tmp;  
            uint32_t j = __builtin_ctz(tmp);
            tmp ^= mask;  
            equal_candidates.push_back(idx + j);
        }
    }

    for(uint32_t pos : equal_candidates) {
        if (raw_data_key[pos] <= predicate) {
            uint32_t entry_id = pos / 32;
            uint32_t bit_pos = pos % 32;
            res_32[entry_id] |= (1U << bit_pos);
        }
    }

    if( idx < n ){
        uint32_t tail_bitmap = 0;
        uint32_t tail_start = idx / 32;
        for( ; idx < n; ++idx) {
            if (raw_data_key[idx] <= predicate) {
                tail_bitmap |= (1U << (idx % 32));
            }
        }
        if(tail_bitmap) 
            res_32[tail_start] = tail_bitmap;
    }
    
    convert32to64(res_32,vector_bitmap);
}



template <typename KeyType>
void ColSkt<KeyType>::scanGreaterThan(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    int8_t pred_code = getCode(predicate);
    size_t n = raw_data_key.size();
    const __m256i v_pred_code = _mm256_set1_epi8(pred_code);
    vector<uint32_t> equal_candidates; 

    uint32_t idx = 0;
    for(; idx + 32 <= n ; idx += 32){
        __m256i v_codes = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&data_code[idx]));

        __m256i v_lt_mask = _mm256_cmpgt_epi8(v_codes,v_pred_code); 
        uint32_t lt_mask = _mm256_movemask_epi8(v_lt_mask);
        res_32[idx / 32] = lt_mask;

        __m256i v_eq_mask = _mm256_cmpeq_epi8(v_pred_code, v_codes);
        uint32_t eq_mask = _mm256_movemask_epi8(v_eq_mask);
        uint32_t tmp = eq_mask;

        while (tmp) {
            uint32_t mask = tmp & -tmp;  
            uint32_t j = __builtin_ctz(tmp);
            tmp ^= mask;  
            equal_candidates.push_back(idx + j);
        }
    }

    for(uint32_t pos : equal_candidates) {
        if (raw_data_key[pos] > predicate) {
            uint32_t entry_id = pos / 32;
            uint32_t bit_pos = pos % 32;
            res_32[entry_id] |= (1U << bit_pos);
        }
    }

    if( idx < n ) {
        uint32_t tail_bitmap = 0;
        uint32_t tail_start = idx / 32;
        for( ; idx < n; ++idx) {
            if (raw_data_key[idx] > predicate) {
                tail_bitmap |= (1U << (idx % 32));
            }
        }
        if(tail_bitmap) 
            res_32[tail_start] = tail_bitmap;
    }  

    convert32to64(res_32,vector_bitmap);
}

template <typename KeyType>
void ColSkt<KeyType>::scanGreaterEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    int8_t pred_code = getCode(predicate);
    size_t n = raw_data_key.size();
    const __m256i v_pred_code = _mm256_set1_epi8(pred_code);
    vector<uint32_t> equal_candidates; 

    uint32_t idx = 0;
    for(; idx + 32 <= n ; idx += 32){
        __m256i v_codes = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&data_code[idx]));

        __m256i v_lt_mask = _mm256_cmpgt_epi8(v_codes,v_pred_code); 
        uint32_t lt_mask = _mm256_movemask_epi8(v_lt_mask);
        res_32[idx / 32] = lt_mask;

        __m256i v_eq_mask = _mm256_cmpeq_epi8(v_pred_code, v_codes);
        uint32_t eq_mask = _mm256_movemask_epi8(v_eq_mask);
        uint32_t tmp = eq_mask;

        while (tmp) {
            uint32_t mask = tmp & -tmp;  
            uint32_t j = __builtin_ctz(tmp);
            tmp ^= mask;  
            equal_candidates.push_back(idx + j);
        }
    }

    for(uint32_t pos : equal_candidates) {
        if (raw_data_key[pos] >= predicate) {
            uint32_t entry_id = pos / 32;
            uint32_t bit_pos = pos % 32;
            res_32[entry_id] |= (1U << bit_pos);
        }
    }

    if( idx < n ){
        uint32_t tail_bitmap = 0;
        uint32_t tail_start = idx / 32;
        for( ; idx < n; ++idx) {
            if (raw_data_key[idx] >= predicate) {
                tail_bitmap |= (1U << (idx % 32));
            }
        }
        if(tail_bitmap) 
            res_32[tail_start] = tail_bitmap;
    }
    
    convert32to64(res_32,vector_bitmap);
}

template <typename KeyType>
void ColSkt<KeyType>::scanEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    int8_t pred_code = getCode(predicate);
    size_t n = raw_data_key.size();
    const __m256i v_pred_code = _mm256_set1_epi8(pred_code);
    vector<uint32_t> equal_candidates; 

    uint32_t idx = 0;
    for(; idx + 32 <= n ; idx += 32){
        __m256i v_codes = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&data_code[idx]));
        __m256i v_eq_mask = _mm256_cmpeq_epi8(v_pred_code, v_codes);
        uint32_t eq_mask = _mm256_movemask_epi8(v_eq_mask);
        uint32_t tmp = eq_mask;

        while (tmp) {
            uint32_t mask = tmp & -tmp;  
            uint32_t j = __builtin_ctz(tmp);
            tmp ^= mask;  
            equal_candidates.push_back(idx + j);
        }
    }

    for(uint32_t pos : equal_candidates) {
        if (raw_data_key[pos] == predicate) {
            uint32_t entry_id = pos / 32;
            uint32_t bit_pos = pos % 32;
            res_32[entry_id] |= (1U << bit_pos);
        }
    }

    if( idx < n ){
        uint32_t tail_bitmap = 0;
        uint32_t tail_start = idx / 32;
        for( ; idx < n; ++idx) {
            if (raw_data_key[idx] == predicate) {
                tail_bitmap |= (1U << (idx % 32));
            }
        }
        if(tail_bitmap) 
            res_32[tail_start] = tail_bitmap;
    }
    
    convert32to64(res_32,vector_bitmap);
}

template <typename KeyType>
void ColSkt<KeyType>::scanNotEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    
}

template <typename KeyType>
void ColSkt<KeyType>::scanBetween(KeyType left_pred ,KeyType right_pred , vector<uint64_t>& res1 , vector<uint64_t>& res2 ){
    
}





