#pragma once

#include <iostream>
#include <vector>
#include <algorithm>
#include <immintrin.h>
#include <thread>
#include <unordered_set>
#include <random>

#include "simd_compute.hpp"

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

    uint32_t refine_num = 0;

    string table_name;
    uint32_t key_column_id;
    uint32_t pack_id;

    vector<BindexPair<KeyType>>  raw_data;
    
    SimdCompute simd;
    
    uint32_t value_num;
    uint32_t group_num;
    uint32_t code_width;
    uint32_t area_num;
    uint32_t filter_vector_num;
    uint32_t bitmap_vector_num;

    vector<uint32_t> code_list;
    vector<KeyType> area_bound;
    vector<uint32_t> area_pos;
    vector<uint32_t> position_array;
    vector<vector<uint64_t>> filter_sketches;
    vector<KeyType> raw_data_key;

    
    Bindex() = default;
    Bindex(string tableName,uint32_t keyColumnId, uint32_t packId);
    void Init(string tableName,uint32_t keyColumnId, uint32_t packId);

    void insertPair(KeyType key , uint32_t rowid);

    void createPostitionArray();
    void createAreaMap();
    void createFilterSketches();
    void buildBindex(uint32_t group_num);
    string getInfo();


    uint32_t scanAreaMapLessThan(KeyType& predicate);
    uint32_t scanPositionArrayLessThan(KeyType& predicate ,uint32_t& area_idx);

    uint32_t scanAreaMapLessEqual(KeyType& predicate);
    uint32_t scanPositionArrayLessEqual(KeyType& predicate ,uint32_t& area_idx);

    void generateDraft(uint32_t& area_idx, vector<uint64_t>& result);
    void refineDraft(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne);

    void scanLessThan(KeyType predicate , vector<uint64_t>& vector_bitmap );  
    void scanLessEqual(KeyType predicate, vector<uint64_t>& vector_bitmap );

    void negationBitmap(vector<uint64_t>& vector_bitmap);
    void scanGreaterThan(KeyType predicate, vector<uint64_t>& vector_bitmap );
    void scanGreaterEqual(KeyType predicate, vector<uint64_t>& vector_bitmap );
    void scanEqual(KeyType predicate, vector<uint64_t>& vector_bitmap);
    void scanNotEqual(KeyType predicate, vector<uint64_t>& vector_bitmap);
    void scanBetween(KeyType left_pred, KeyType right_pred, vector<uint64_t>& res1 , vector<uint64_t>& res2 );   // [left_pred,right_pred]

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
            + ",\nareaNum:" + to_string(area_num) 
            + "\n";
}


template <typename KeyType>
void Bindex<KeyType>::createPostitionArray(){
    for(size_t i = 0 ; i < raw_data.size() ;i++){
        raw_data_key.push_back( raw_data[i].key  );
    }
    
    std::sort( raw_data.begin() , raw_data.end() , 
                [](const BindexPair<KeyType>& a , const BindexPair<KeyType>& b){return a.key < b.key ;} );

    for(size_t i = 0 ; i< raw_data.size() ;i++){
        position_array.push_back(  raw_data[i].rowid );
    }
    std::vector<BindexPair<KeyType>>().swap(raw_data);
}

template <typename KeyType>
void Bindex<KeyType>::createAreaMap(){
    area_bound.resize(area_num,0);
    area_pos.resize(area_num,0);

    size_t outer_arean = value_num / filter_vector_num;
    size_t num_inner = (area_num / filter_vector_num)-1;
    size_t inner_arean = outer_arean / (area_num / filter_vector_num);

    size_t index = 0;
    for(uint32_t i = 0; i < filter_vector_num-1; i++) {
        size_t p = i * outer_arean;
        area_bound[index] = raw_data_key[position_array[p]];
        area_pos[index] = p;
        index++;
        for(size_t k = 0; k < num_inner; k++) {
            p += inner_arean;
            area_bound[index] = raw_data_key[position_array[p]];
            area_pos[index] = p;
            index++;
        }
    }
    size_t p = (filter_vector_num-1) * outer_arean;
    area_bound[index] = raw_data_key[position_array[p]];
    area_pos[index] = p;
    index++;
    size_t last_index = area_num - index;
    size_t last_inner_arean = (value_num - p) / (last_index+1);
    for(size_t k = 0; k < last_index; k++) {
        p += last_inner_arean;
        area_bound[index] = raw_data_key[position_array[p]];
        area_pos[index] = p;
        index++;
    }

    /*
    cout << "area_num: " << area_num << endl;
    for(int i = 0 ; i < area_num ;i++){
        cout << "area " << i << ", bound: " << area_bound[i] << ", pos: " << area_pos[i] << endl;
    }
    */
}


template <typename KeyType>
void Bindex<KeyType>::createFilterSketches(){
    bitmap_vector_num = (value_num + 63) / 64 ; 
    filter_sketches.resize(filter_vector_num, vector<uint64_t>(bitmap_vector_num,0ULL) ); 

    uint32_t area_id = 0;
    area_pos.push_back(value_num);
    for(uint32_t pos = 0 ; pos < value_num ; pos++){
        uint32_t rowid = position_array[pos];
        
        if(pos == area_pos[area_id+1]){
            area_id++;
        }
        
        uint32_t i_group_id = area_id / 14U ;
        uint32_t i_code_id = area_id % 14U ;
        uint32_t i_code = code_list[i_code_id+1U];

        //cout << "pos: " <<  pos << ", val: "  <<   raw_data_key[rowid] << ", areaid: " << area_id 
        //     << ", code: " << i_code << endl;

        uint32_t entry_id = rowid / 64U;
        uint32_t id_in_entry = rowid % 64U;
        //cout << rowid << ", entry_id: " << entry_id << ", id_in_entry: " << id_in_entry << "\t";

        for(uint32_t c = 0; c < code_width; c++){
            uint32_t f = i_group_id * code_width + c;
            //cout << f << endl;
            filter_sketches[f][entry_id] |= ( ((i_code >> c) & 1ULL) << id_in_entry );
        }
        for(uint32_t g = i_group_id + 1 ; g < group_num ; g++){
            for(uint32_t c = 0; c < code_width; c++){
                uint32_t f = g * code_width + c;
                //cout << f << endl;
                filter_sketches[f][entry_id] |= ( (1ULL) << id_in_entry );
            }
        }
    }

}


template <typename KeyType>
void Bindex<KeyType>::buildBindex(uint32_t group_num){
    value_num = raw_data.size();
    this->group_num = group_num;
    this->code_width = 4 ;
    area_num = group_num * 14 ;
    filter_vector_num = group_num * code_width;

    code_list.resize(16);
    for(uint32_t i = 0; i < 16U; i++)
    {
        code_list[i] = 15U - i;
    }

    createPostitionArray();
    createAreaMap();
    createFilterSketches();
}

//! return the first area whose values all greater than predicate
//! need to conside < min  and > max  before this function
template <typename KeyType>
uint32_t Bindex<KeyType>::scanAreaMapLessThan(KeyType& predicate){
    auto it = std::lower_bound( area_bound.begin() , area_bound.end() , predicate,
                                [&](const KeyType& bound , const KeyType& pred)
                                    { return bound < pred;  } ) ;
    return (  std::distance(area_bound.begin(), it) - 1  );
}

template <typename KeyType>
uint32_t Bindex<KeyType>::scanPositionArrayLessThan(KeyType& predicate ,uint32_t& area_idx){
    uint32_t left = area_pos[area_idx];
    uint32_t right = area_pos[area_idx+1] - 1;
    
    auto it = std::lower_bound( position_array.begin() + left , position_array.begin() + right + 1 ,
                        predicate , [&](const uint32_t& rowid , const KeyType& pred)
                                    { return raw_data_key[rowid] < pred;  } ) ;
    
    return ( std::distance(position_array.begin(), it)  - 1 ) ;
}


//! return the first area whose values all greater than predicate
//! need to conside < min  and > max  before this function
template <typename KeyType>
uint32_t Bindex<KeyType>::scanAreaMapLessEqual(KeyType& predicate){
    auto it = std::lower_bound( area_bound.begin() , area_bound.end() , predicate,
                                [&](const KeyType& bound , const KeyType& pred)
                                    { return bound <= pred;  } ) ;
    return (  std::distance(area_bound.begin(), it) - 1  );
}

template <typename KeyType>
uint32_t Bindex<KeyType>::scanPositionArrayLessEqual(KeyType& predicate ,uint32_t& area_idx){
    uint32_t left = area_pos[area_idx];
    uint32_t right = area_pos[area_idx+1] - 1;
    
    auto it = std::lower_bound( position_array.begin() + left , position_array.begin() + right + 1 ,
                        predicate , [&](const uint32_t& rowid , const KeyType& pred)
                                    { return raw_data_key[rowid] <= pred;  } ) ;
    
    return ( std::distance(position_array.begin(), it)  - 1 ) ;
}


template <typename KeyType>
void Bindex<KeyType>::generateDraft(uint32_t& area_idx, vector<uint64_t>& result){
    //cout << "generate draft for area: " << area_idx << endl;

    uint64_t* sv =  (uint64_t*)(result.data()) ; 
    uint32_t group_id = area_idx / 14U ;
    uint32_t code_id = area_idx % 14U ;

    __m256i code_array[4];
    uint64_t bitmap_array[4];

    uint64_t* address[4];
    for(uint32_t c = 0 ;  c < code_width ; c++){
        address[c] =(uint64_t*)(filter_sketches[group_id * code_width + c].data()) ;
    }

    uint32_t SIMDUnitNum = ( bitmap_vector_num -1 ) / 4;

    for (size_t unit = 0; unit < SIMDUnitNum; unit++) {
        for(uint32_t i = 0; i < code_width; i++) {
            code_array[i] = _mm256_loadu_si256((__m256i const *) (address[i] + (unit<<2)));
        }
        // change x
        (simd.*(simd.SIMD256_COMPUTE_CN4[code_id]))(code_array);
        _mm256_storeu_si256((__m256i *) (sv + (unit<<2)), simd.tmp);
    }

    for (uint32_t remain = SIMDUnitNum*4; remain < bitmap_vector_num; remain++) {
        for(uint32_t i = 0; i < code_width; i++) {
            bitmap_array[i] = address[i][remain];
        }
        // change x
        (simd.*(simd.BITMAP_COMPUTE_CN4[code_id]))(bitmap_array);
        uint64_t tmpBitMap = simd.tmp_bm;
        //tmpBitMap &= (remain == bitmap_vector_num-1) ? (~0ULL >> (bmn_ * BITMAPWIDTH - value_num_)) : ~0ULL;
        sv[remain] = tmpBitMap;
    }

    /*
    for(uint32_t pos = 0; pos < value_num; pos++){
        uint32_t idx = position_array[pos];
        KeyType value = raw_data_key[idx];
        cout << pos << "    " << value << "    ";

        uint32_t entry_id = idx / 64U;
        uint32_t id_in_entry = idx % 64U;
        
        if( (result[entry_id] & (1UL << id_in_entry)) == 0 ){
            cout << "0"; 
        }else{
            cout << "1";
        }
        
        cout << endl; 
    }
    */
}

template <typename KeyType>
void Bindex<KeyType>::refineDraft(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne){

    refine_num += ( right_pos - left_pos + 1 );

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

    /*
    for(uint32_t pos = 0; pos < value_num; pos++){
        uint32_t idx = position_array[pos];
        KeyType value = raw_data_key[idx];
        cout << pos << "    " << idx << "    " << value << "    ";

        uint32_t entry_id = idx / 64U;
        uint32_t id_in_entry = idx % 64U;
        
        if( (result[entry_id] & (1UL << id_in_entry)) == 0 ){
            cout << "0"; 
        }else{
            cout << "1";
        }
        
        cout << endl; 
    }
    */
}



template <typename KeyType>
void Bindex<KeyType>::scanLessThan(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    if( predicate <= area_bound[0] ){
        vector_bitmap.clear();
        vector_bitmap.resize( (value_num + 63) / 64 , 0UL );
        return;
    }

    uint32_t area_idx = scanAreaMapLessThan(predicate);
    uint32_t pos_idx = scanPositionArrayLessThan(predicate,area_idx);

    uint32_t left_pos = 0;
    uint32_t right_pos = 0;
    bool refineToOne = true;
    if( (pos_idx - area_pos[area_idx]) <=  ( (area_pos[area_idx+1] - area_pos[area_idx]) / 2) ){
        left_pos = area_pos[area_idx];
        right_pos = pos_idx;
    }else{
        area_idx++;
        left_pos = pos_idx+1;
        right_pos = area_pos[area_idx] - 1;
        refineToOne = false;
    }
    //cout << "refine: " <<  refineToOne  << " left: " << left_pos << " right: " << right_pos << endl;
    generateDraft(area_idx,vector_bitmap);
    refineDraft(left_pos,right_pos,vector_bitmap,refineToOne);
}

template <typename KeyType>
void Bindex<KeyType>::scanLessEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    if( predicate < area_bound[0] ){
        vector_bitmap.clear();
        vector_bitmap.resize( (value_num + 63) / 64 , 0UL );
        return;
    }

    uint32_t area_idx = scanAreaMapLessEqual(predicate);
    uint32_t pos_idx = scanPositionArrayLessEqual(predicate,area_idx);

    uint32_t left_pos = 0;
    uint32_t right_pos = 0;
    bool refineToOne = true;
    if( (pos_idx - area_pos[area_idx]) <=  ( (area_pos[area_idx+1] - area_pos[area_idx]) / 2) ){
        left_pos = area_pos[area_idx];
        right_pos = pos_idx;
    }else{
        area_idx++;
        left_pos = pos_idx+1;
        right_pos = area_pos[area_idx] - 1;
        refineToOne = false;
    }
    //cout << "refine: " <<  refineToOne  << " left: " << left_pos << " right: " << right_pos << endl;
    generateDraft(area_idx,vector_bitmap);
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
void Bindex<KeyType>::scanGreaterThan(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    scanLessEqual(predicate,vector_bitmap);
    negationBitmap(vector_bitmap);
}

template <typename KeyType>
void Bindex<KeyType>::scanGreaterEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    scanLessThan(predicate,vector_bitmap);
    negationBitmap(vector_bitmap);
}

template <typename KeyType>
void Bindex<KeyType>::scanEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    uint32_t lower_area_idx = scanAreaMapLessThan(predicate) - 1;
    uint32_t lower_pos_idx = scanPositionArrayLessThan(predicate,lower_area_idx) + 1 ;
    uint32_t upper_area_idx = scanAreaMapLessEqual(predicate) - 1;
    uint32_t upper_pos_idx = scanPositionArrayLessEqual(predicate,upper_area_idx);
    
    // !need to consider skew data!
    uint32_t bitmap_size = filter_sketches[0].size();
    vector_bitmap.resize(bitmap_size,0u);
    refineDraft(lower_pos_idx,upper_pos_idx,vector_bitmap,true);
}

template <typename KeyType>
void Bindex<KeyType>::scanNotEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    uint32_t lower_area_idx = scanAreaMapLessThan(predicate) - 1;
    uint32_t lower_pos_idx = scanPositionArrayLessThan(predicate,lower_area_idx) + 1 ;
    uint32_t upper_area_idx = scanAreaMapLessEqual(predicate) - 1;
    uint32_t upper_pos_idx = scanPositionArrayLessEqual(predicate,upper_area_idx);
    
    // !need to consider skew data!
    uint32_t bitmap_size = filter_sketches[0].size();
    vector_bitmap.resize(bitmap_size,0xFFFFFFFFFFFFFFFF);
    refineDraft(lower_pos_idx,upper_pos_idx,vector_bitmap,false);
}

template <typename KeyType>
void Bindex<KeyType>::scanBetween(KeyType left_pred ,KeyType right_pred , vector<uint64_t>& res1 , vector<uint64_t>& res2 ){
    scanGreaterThan(left_pred-1,res1);
    scanLessThan(right_pred+1,res2);
    uint32_t total_size = res1.size();
    uint32_t i = 0;
    for (; i + 3 < total_size; i += 4) {
        __m256i vec1 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(&res1[i]));
        __m256i vec2 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(&res2[i]));
        vec1 =_mm256_and_si256(vec1, vec2);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(&res1[i]), vec1);
    }
    for (; i < total_size; ++i) {
        res1[i] = res1[i] & res2[i] ;
    }
}



