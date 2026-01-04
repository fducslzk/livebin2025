#pragma once

#include <iostream>
#include <vector>
#include <algorithm>
#include <immintrin.h>
#include <thread>
#include <unordered_set>
#include <random>

using namespace std;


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

    uint32_t total_num;
    uint32_t area_size;
    uint32_t area_num;

    vector<BindexPair<KeyType>>  raw_data;
    vector<KeyType> raw_data_key;

    vector<KeyType> area_map_lower_bound;
    vector<vector<uint32_t>> position_array;
    vector<vector<uint64_t>> filter_bit_vector;

    Bindex() = default;
    Bindex(string tableName,uint32_t keyColumnId, uint32_t packId);
    void Init(string tableName,uint32_t keyColumnId, uint32_t packId);
    void insertPair(KeyType key , uint32_t rowid);

    void createFilterBitVector();
    void createMapANDPos(uint32_t area_size);
    void partialPositionArray();
    void buildBindex(uint32_t area_size);
    string getInfo();

    uint32_t scanAreaMapLessThan(KeyType& predicate);
    uint32_t scanPositionArrayLessThan(KeyType& predicate ,uint32_t& area_idx);
    void copyDraft(uint32_t& area_idx, vector<uint64_t>& result);
    void refineDraft(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne,uint32_t old_idx);
    void refinePartialPosArrLessThan(vector<uint64_t>& result, uint32_t area_idx, KeyType& predicate);
    void scanLessThan(KeyType predicate , vector<uint64_t>& vector_bitmap );  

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
void Bindex<KeyType>::createMapANDPos(uint32_t area_size){
    this->area_size = area_size;
    for(size_t i = 0 ; i < raw_data.size() ;i++){
        raw_data_key.push_back( raw_data[i].key  );
    }
    
    std::sort( raw_data.begin() , raw_data.end() , 
                [](const BindexPair<KeyType>& a , const BindexPair<KeyType>& b){return a.key < b.key ;} );


    this->area_num = ( total_num + area_size - 1) /  area_size;
    position_array.resize(area_num,vector<uint32_t>());

    uint32_t area_idx = 0;
    area_map_lower_bound.push_back( raw_data[0].key );

    for(size_t i = 0 ; i< raw_data.size() ;i++){
        if( i % area_size == 0 &&  i != 0U ){
            area_idx++;
            area_map_lower_bound.push_back( raw_data[i].key );
        }
        uint32_t temp(raw_data[i].rowid);
        position_array[area_idx].push_back( temp );
    }

    std::vector<BindexPair<KeyType>>().swap(raw_data);

    //for(size_t idx = 0 ; idx < area_num ; idx++){
    //    cout << "area " << idx << " : " <<  position_array[idx].size()  <<  " bound: " << area_map_lower_bound[idx] << endl;
    //}
}


template <typename KeyType>
void Bindex<KeyType>::createFilterBitVector(){
    uint32_t uint_count = raw_data_key.size() / 64;
    if( raw_data_key.size() % 64 ){
        uint_count++;
    }
    vector<uint64_t> filter_bit_tmp(uint_count,0u);
    for(size_t i = 0 ; i < position_array.size() ;i++){
        filter_bit_vector.push_back(filter_bit_tmp);
        for(size_t j = 0 ; j < position_array[i].size() ;j++){
            uint32_t row_id = position_array[i][j];
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;
            filter_bit_tmp[entry_id]  |=  (1UL << id_in_entry);
        }    
    }
    //! NOTE!
    filter_bit_vector.push_back(filter_bit_tmp); 
}


template <typename KeyType>
void Bindex<KeyType>::partialPositionArray(){
    //cout << "pos size: " <<  position_array.size() << endl;
    uint32_t del_step = 1;
    uint32_t del_num = position_array.size() / del_step;
    
    for(size_t i = 0 ; i < del_num ;i++){
        vector<uint32_t>().swap(position_array[i*del_step]);
    }

    //for(size_t i = 0 ; i < position_array.size() ;i++){
    //    cout << "area " << i << " : " <<  position_array[i].size() << endl;
    //}

}


template <typename KeyType>
void Bindex<KeyType>::buildBindex(uint32_t area_size){
    total_num = raw_data.size();
    createMapANDPos(area_size);
    createFilterBitVector();
    //partialPositionArray();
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

    auto it = std::lower_bound( position_array[area_idx].begin(), position_array[area_idx].end() ,
                        predicate , [&](const uint32_t& rowid , const KeyType& pred)
                                    { return raw_data_key[rowid] < pred;  } ) ;

    return ( std::distance(position_array[area_idx].begin(), it)  - 1 ) ;
}




template <typename KeyType>
void Bindex<KeyType>::copyDraft(uint32_t& area_idx, vector<uint64_t>& result){
    result.clear();
    result.assign( filter_bit_vector[area_idx].begin() , filter_bit_vector[area_idx].end()  );
}

template <typename KeyType>
void Bindex<KeyType>::refineDraft(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne, uint32_t old_idx){

    if( refineToOne ){
        for( uint32_t pos = left_pos ; pos <= right_pos ; pos++ ){
            uint32_t row_id = position_array[old_idx][pos];
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;
            result[entry_id]  |=  (1UL << id_in_entry);
        }
    }else{
        for( uint32_t pos = left_pos ; pos <= right_pos ; pos++ ){
            uint32_t row_id = position_array[old_idx][pos];
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;
            result[entry_id]  &=  (~(1UL << id_in_entry)) ;
        }
    }
}

template <typename KeyType>
void Bindex<KeyType>::refinePartialPosArrLessThan(vector<uint64_t>& result, uint32_t area_idx, KeyType& predicate){
    vector<uint64_t>& a = filter_bit_vector[area_idx];
    vector<uint64_t>& b = filter_bit_vector[area_idx + 1];

    vector<uint32_t> check_idx;
    uint32_t n = a.size();

    constexpr uint32_t simd_width = 4; // AVX2 一次处理 4个uint64_t
    uint32_t i = 0;

    for (; i + simd_width <= n; i += simd_width) {
        __m256i a_vec = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&a[i]));
        __m256i b_vec = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&b[i]));
        
        __m256i xor_result = _mm256_xor_si256(a_vec, b_vec);

        if (_mm256_testz_si256(xor_result, xor_result)) {
            continue; 
        }

        alignas(32) uint64_t xor_arr[simd_width];
        _mm256_store_si256(reinterpret_cast<__m256i*>(xor_arr), xor_result);

        for (uint32_t j = 0; j < simd_width; j++) {
            uint64_t xor_val = xor_arr[j];
            if (xor_val != 0) { 
                uint32_t base = (i + j) * 64;
                while (xor_val != 0) {
                    int bit_pos = __builtin_ctzll(xor_val);
                    check_idx.push_back(base + bit_pos);
                    xor_val &= xor_val - 1;
                }
            }
        }
    }

    for (; i < n; i++) {
        uint64_t xor_val = a[i] ^ b[i];
        if (xor_val != 0) {
            uint32_t base = i * 64;
            while (xor_val != 0) {
                int bit_pos = __builtin_ctzll(xor_val);
                check_idx.push_back(base + bit_pos);
                xor_val &= xor_val - 1;
            }
        }
    }
    
    for(uint32_t idx : check_idx ){
        if( raw_data_key[idx] < predicate ){
            uint32_t entry_id = idx / 64;
            uint32_t id_in_entry = idx % 64;
            result[entry_id]  |=  (1UL  << id_in_entry);
        }
    }

}

template <typename KeyType>
void Bindex<KeyType>::scanLessThan(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    if( predicate <= area_map_lower_bound[0]  ){
        vector_bitmap.clear();
        vector_bitmap.resize( filter_bit_vector[0].size(),0U );
        return;
    }
    
    uint32_t area_idx = scanAreaMapLessThan(predicate) - 1;
    if( position_array[area_idx].size() == 0 ){
        cout << "partial scan" << endl;
        copyDraft(area_idx,vector_bitmap);
        refinePartialPosArrLessThan(vector_bitmap,area_idx,predicate);
        return;
    }


    uint32_t pos_idx = scanPositionArrayLessThan(predicate,area_idx);
    
    uint32_t left_pos = 0;
    uint32_t right_pos = 0;
    uint32_t old_idx = area_idx;
    bool refineToOne = true;
    if( pos_idx  <=  (position_array[area_idx].size() / 2)  ){
        left_pos = 0;
        right_pos = pos_idx;
    }else{
        left_pos = pos_idx+1;
        right_pos = position_array[area_idx].size() - 1;
        area_idx++;
        refineToOne = false;
    }
    //cout << "refine: " <<  refineToOne  << " left: " << left_pos << " right: " << right_pos << endl;
    copyDraft(area_idx,vector_bitmap);
    refineDraft(left_pos,right_pos,vector_bitmap,refineToOne,old_idx);
}



