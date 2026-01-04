#pragma once

#include <iostream>
#include <vector>
#include <algorithm>
#include <immintrin.h>
#include <thread>
#include <unordered_set>
#include <random>
#include "timer.hpp"
#include <functional>

using namespace std;

#define PACK_NUM 1000
#define PACK_ROW_NUM 1000000
#define STANDARD_VECTOR_SIZE 31250



template <typename KeyType>
class SubIndexPair{
public:
    KeyType key;
    uint32_t rowid;

    SubIndexPair(KeyType k, uint32_t v){
        key = k;
        rowid = v;
    }
};  

template <typename KeyType>
class SubIndex{
public:

    HybridTimer t3;
    double gen_time;
    double refine_time;

    string table_name;
    uint32_t key_column_id;
    uint32_t pack_id;

    vector<uint32_t> position_array;
    vector<SubIndexPair<KeyType>>  raw_data;
    vector<KeyType> raw_data_key;

    vector<KeyType> area_map_lower_bound;
    uint32_t area_size;
    uint32_t area_num;
    vector<vector<uint64_t>> filter_bit_vector;

    uint32_t refine_num = 0;

    SubIndex() = default;
    SubIndex(string tableName,uint32_t keyColumnId, uint32_t packId);
    void Init(string tableName,uint32_t keyColumnId, uint32_t packId);

    void insertPair(KeyType key , uint32_t rowid);

    void createPostitionArray();
    void createAreaMap(uint32_t area_size);
    void createFilterBitVector();
    void buildSubIndex(uint32_t area_size);
    string getInfo();


    uint32_t scanAreaMapLessThan(KeyType& predicate);
    uint32_t scanPositionArray(KeyType& predicate ,uint32_t& area_idx);
    uint32_t scanPositionArrayLessThan(KeyType& predicate ,uint32_t& area_idx);

    uint32_t scanAreaMapLessEqual(KeyType& predicate);
    uint32_t scanPositionArrayLessEqual(KeyType& predicate ,uint32_t& area_idx);

    void copyDraft(uint32_t& area_idx, vector<uint64_t>& result);
    void refineScanBitmapForGreater(uint32_t area_idx, uint32_t pos_idx , vector<uint64_t>& result);

    void refineDraft(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne);

    void scanLessThan(KeyType predicate , vector<uint64_t>& vector_bitmap );  
    void scanLessEqual(KeyType predicate, vector<uint64_t>& vector_bitmap );

    void negationBitmap(vector<uint64_t>& vector_bitmap);
    void scanGreaterThan(KeyType predicate, vector<uint64_t>& vector_bitmap );
    void scanGreaterEqual(KeyType predicate, vector<uint64_t>& vector_bitmap );
    void scanEqual(KeyType predicate, vector<uint64_t>& vector_bitmap);
    void scanNotEqual(KeyType predicate, vector<uint64_t>& vector_bitmap);
    void scanBetween(KeyType left_pred, KeyType right_pred, vector<uint64_t>& res1 , vector<uint64_t>& res2 );   // [left_pred,right_pred]
    void scanBetween2(KeyType left_pred, KeyType right_pred, vector<uint64_t>& res1, vector<uint64_t>& res2);

};


template <typename KeyType>
SubIndex<KeyType>::SubIndex(string tableName,uint32_t keyColumnId, uint32_t packId){
    table_name = tableName;
    key_column_id = keyColumnId;
    pack_id = packId;
    raw_data.clear();
    raw_data_key.clear();
}

template <typename KeyType>
void SubIndex<KeyType>::Init(string tableName,uint32_t keyColumnId, uint32_t packId){
    table_name = tableName;
    key_column_id = keyColumnId;
    pack_id = packId;
    raw_data.clear();
    raw_data_key.clear();
}

template <typename KeyType>
void SubIndex<KeyType>::insertPair(KeyType key , uint32_t rowid){
    raw_data.push_back(SubIndexPair<KeyType>(key,rowid));
}

template <typename KeyType>
string SubIndex<KeyType>::getInfo(){
    return "SubIndex,\nTable:" + table_name + ",\nKeyColumn:" + to_string(key_column_id) 
            + ",\npackId:" + to_string(pack_id) + ",\nTotalRow:" + to_string(raw_data_key.size())
            + ",\nareaSize:" + to_string(area_size) + ",\nareaNum:" + to_string(area_num) 
            + "\n";
}


template <typename KeyType>
void SubIndex<KeyType>::createPostitionArray(){
    for(size_t i = 0 ; i < raw_data.size() ;i++){
        raw_data_key.push_back( raw_data[i].key  );
    }
    
    std::sort( raw_data.begin() , raw_data.end() , 
                [](const SubIndexPair<KeyType>& a , const SubIndexPair<KeyType>& b){return a.key < b.key ;} );

    for(size_t i = 0 ; i< raw_data.size() ;i++){
        position_array.push_back(  raw_data[i].rowid );
    }
    std::vector<SubIndexPair<KeyType>>().swap(raw_data);
}

template <typename KeyType>
void SubIndex<KeyType>::createAreaMap(uint32_t area_size){
    this->area_size = area_size;
    this->area_num = position_array.size() / area_size ;
    if( position_array.size() % area_size  ){
        this->area_num++;
    }

    for(size_t i = 0 ; i  < area_num ;i++ ){
        KeyType key = raw_data_key[ position_array [i * area_size] ];
        area_map_lower_bound.push_back( key );
    }

}

template <typename KeyType>
void SubIndex<KeyType>::createFilterBitVector(){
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
void SubIndex<KeyType>::buildSubIndex(uint32_t area_size){
    gen_time = 0;
    refine_time = 0;

    createPostitionArray();
    createAreaMap(area_size);
    createFilterBitVector();
}

//! return the first area whose values all greater than predicate
//! need to conside < min  and > max  before this function
template <typename KeyType>
uint32_t SubIndex<KeyType>::scanAreaMapLessThan(KeyType& predicate){
    uint32_t i = 0;
    for( ; i < area_map_lower_bound.size() ;i++){
        if( predicate <= area_map_lower_bound[i]  ){
            return i;
        }
    }
    return area_map_lower_bound.size() ;
}

template <typename KeyType>
uint32_t SubIndex<KeyType>::scanPositionArrayLessThan(KeyType& predicate ,uint32_t& area_idx){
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
uint32_t SubIndex<KeyType>::scanAreaMapLessEqual(KeyType& predicate){
    uint32_t i = 0;
    for( ; i < area_map_lower_bound.size() ;i++){
        if( predicate < area_map_lower_bound[i]  ){
            return i;
        }
    }
    return area_map_lower_bound.size() ;
}

template <typename KeyType>
uint32_t SubIndex<KeyType>::scanPositionArrayLessEqual(KeyType& predicate ,uint32_t& area_idx){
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
void SubIndex<KeyType>::copyDraft(uint32_t& area_idx, vector<uint64_t>& result){
    result.clear();
    result.assign( filter_bit_vector[area_idx].begin() , filter_bit_vector[area_idx].end()  );

    /*
    size_t size = filter_bit_vector[area_idx].size();
    result.resize(size);
    size_t i = 0;
    for (; i + 3 < size; i += 4) {
        __m256i vec = _mm256_loadu_si256(reinterpret_cast<__m256i*>(&filter_bit_vector[area_idx][i]));
        //vec =_mm256_xor_si256(vec, _mm256_set1_epi64x(0xFFFFFFFFFFFFFFFF));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(&result[i]), vec);
    }
    for (; i < size; ++i) {
        result[i] = filter_bit_vector[area_idx][i];
    }
    */
}

template <typename KeyType>
void SubIndex<KeyType>::refineDraft(uint32_t& left_pos, uint32_t& right_pos, vector<uint64_t>& result, bool refineToOne){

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
}

template <typename KeyType>
void SubIndex<KeyType>::refineScanBitmapForGreater(uint32_t area_idx, uint32_t pos_idx , vector<uint64_t>& result){
    result.clear();
    size_t size = filter_bit_vector[area_idx].size();
    result.resize( size );

    size_t i = 0;
    for (; i + 3 < size; i += 4) {
        __m256i vec = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&filter_bit_vector[area_idx][i]));
        vec = _mm256_xor_si256(vec, _mm256_set1_epi64x(0xFFFFFFFFFFFFFFFF));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(&result[i]), vec);
    }
    for (; i < size; ++i) {
        result[i] = ~filter_bit_vector[area_idx][i];
    }

    size_t left = area_idx * area_size;
    size_t right  = pos_idx;
    for(size_t pos = left ; pos <= right ; pos++ ){
        uint32_t row_id = position_array[pos];
        size_t arrayIndex = row_id / 64;
        size_t bitIndex = row_id % 64;
        result[arrayIndex] &=  (~(1ULL << bitIndex)) ;
    }

    /*
    uint32_t upper = (area_idx + 1) * area_size - 1;
    cout << "left: " << left << " pos_idx: " << pos_idx << " upper: " << upper << endl;
    if( upper > position_array.size() ){
        upper = position_array.size() - 1;
    }
    for(size_t i = left ; i < upper ;i++){
        uint32_t row_id = position_array[i];
        uint32_t entry_id = row_id / 64;
        uint32_t id_in_entry = row_id % 64;
        if( i == pos_idx){
            cout << "=================" << endl;
        }
        int result_bit = ( result[entry_id] & (1UL << id_in_entry) ) ? 1 :0 ;
        cout << "data: " << raw_data_key[row_id] <<" : " << result_bit << endl;
    }
    */

}

template <typename KeyType>
void SubIndex<KeyType>::scanLessThan(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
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
void SubIndex<KeyType>::scanLessEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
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
    //t3.Start();
    copyDraft(area_idx,vector_bitmap);
    //t3.Stop();
    //gen_time += (t3.GetSeconds() * 1000);

    //t3.Start();
    refineDraft(left_pos,right_pos,vector_bitmap,refineToOne);
    //t3.Stop();
    //refine_time += (t3.GetSeconds() * 1000) ;
}

template <typename KeyType>
void SubIndex<KeyType>::negationBitmap(vector<uint64_t>& vector_bitmap ){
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
void SubIndex<KeyType>::scanGreaterThan(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    scanLessEqual(predicate,vector_bitmap);
    negationBitmap(vector_bitmap);
}

template <typename KeyType>
void SubIndex<KeyType>::scanGreaterEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
    scanLessThan(predicate,vector_bitmap);
    negationBitmap(vector_bitmap);
}

template <typename KeyType>
void SubIndex<KeyType>::scanEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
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
void SubIndex<KeyType>::scanNotEqual(KeyType predicate ,vector<uint64_t>& vector_bitmap ){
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
void SubIndex<KeyType>::scanBetween(KeyType left_pred ,KeyType right_pred , vector<uint64_t>& res1 , vector<uint64_t>& res2 ){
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

template <typename KeyType>
void SubIndex<KeyType>::scanBetween2(KeyType left_pred ,KeyType right_pred , vector<uint64_t>& res1 ,vector<uint64_t>& res2 ){
    uint32_t lower_area_idx = scanAreaMapLessThan(left_pred) - 1;
    uint32_t lower_pos_idx = scanPositionArrayLessThan(left_pred,lower_area_idx) + 1 ;
    uint32_t upper_area_idx = scanAreaMapLessEqual(right_pred) - 1;
    uint32_t upper_pos_idx = scanPositionArrayLessEqual(right_pred,upper_area_idx);
    
    if(  (upper_pos_idx - lower_pos_idx) <= 100U ){
        uint32_t bitmap_size = filter_bit_vector[0].size();
        res1.resize(bitmap_size,0u);
        refineDraft(lower_pos_idx,upper_pos_idx,res1,true);
    }else{
        uint32_t left_pos = 0;
        uint32_t right_pos = 0;
        bool refineToOne = true;
        if( (lower_pos_idx - lower_area_idx * area_size) <=  (area_size / 2)  ){
            left_pos = lower_area_idx * area_size;
            right_pos = lower_pos_idx;
        }else{
            lower_area_idx++;
            left_pos = lower_pos_idx+1;
            right_pos = lower_area_idx * area_size - 1;
            if( right_pos > position_array.size() ){
                right_pos = position_array.size() - 1 ;
            }
            refineToOne = false;
        }
        copyDraft(lower_area_idx,res1);
        refineDraft(left_pos,right_pos,res1,refineToOne);
        //negationBitmap(res1);

        if( (upper_pos_idx - upper_area_idx * area_size) <=  (area_size / 2)  ){
            left_pos = upper_area_idx * area_size;
            right_pos = upper_pos_idx;
        }else{
            upper_area_idx++;
            left_pos = upper_pos_idx+1;
            right_pos = upper_area_idx * area_size - 1;
            if( right_pos > position_array.size() ){
                right_pos = position_array.size() - 1 ;
            }
            refineToOne = false;
        }
        copyDraft(upper_area_idx,res2);
        refineDraft(left_pos,right_pos,res2,refineToOne);

        uint32_t total_size = res1.size();
        uint32_t i = 0;
        for (; i + 3 < total_size; i += 4) {
            __m256i vec1 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(&res1[i]));
            __m256i vec2 = _mm256_loadu_si256(reinterpret_cast<__m256i*>(&res2[i]));
            vec1 = _mm256_and_si256(~vec1,vec2);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(&res1[i]), vec1);
        }
        for (; i < total_size; ++i) {
            res1[i] = (~res1[i]) & res2[i] ;
        }
        
    }
    
}

//! return the first position arrray index that this area and before  all < predicate
//! area_idx is the area where the predicate in (not directly from scanAreaMap)
template <typename KeyType>
uint32_t SubIndex<KeyType>::scanPositionArray(KeyType& predicate ,uint32_t& area_idx){
    uint32_t left = area_idx * area_size;
    uint32_t right = (area_idx + 1) * area_size - 1;
    if( right > position_array.size() ){
        right = position_array.size() - 1;
    }

    if( left == right ){
        if( raw_data_key[ position_array[left] ]  < predicate ) {
            return left;
        }else{
            return left - 1;
        }
    }

    while( left < right ){
        if( left == right -1 ){
            if(  raw_data_key[ position_array[right] ]  < predicate ){
                return right;
            }else if( raw_data_key[ position_array[left] ]  < predicate ) {
                return left;
            }else{
                return left - 1;
            } 
        }
        uint32_t mid = (left + right) / 2 ;
        if( raw_data_key[ position_array[mid] ] < predicate ){
            left = mid ;
        }else{
            right = mid;
        }
    }
    return left;
}




template <typename KeyType>
class LiveBin{
public:
    vector<SubIndex<KeyType>> SubIndex_list;

    LiveBin(){
        SubIndex_list.resize(PACK_NUM);
    }

    void inputData(){
        auto dice = std::bind(std::uniform_int_distribution<KeyType>(0,10000),std::default_random_engine(232));
        for(size_t p = 0 ; p < PACK_NUM ; p++){
            SubIndex_list[p].Init("tablename",0,p);
            for (size_t id = 0; id < PACK_ROW_NUM; id++) {
                KeyType k = dice();
                //cout << value << endl;
                SubIndex_list[p].insertPair( k, id );
            }
        }
        std::cout << "[Info] insert data end " << std::endl;
    }

    void buildIndex(){
        HybridTimer t2{};
        t2.Start();
        for( size_t p = 0 ; p < PACK_NUM ; p++){
            SubIndex_list[p].buildSubIndex(STANDARD_VECTOR_SIZE);
            //std::cout << SubIndex_list[p].getInfo() << std::endl;
        }
        t2.Stop();
        double sumTime2 = t2.GetSeconds();
        std::cout << "[Info] build time (msec): " << sumTime2 *1000 << std::endl;
    }

    void doScanTest(){
        vector<uint64_t> result;
        result.resize( SubIndex_list[0].filter_bit_vector[0].size(),0U );
        
        HybridTimer t1{};
        t1.Start();

        for(int i = 0 ; i < 100 ;i++){
            KeyType predicate =  i*100 ;
            for(size_t p = 0 ; p < PACK_NUM ; p++){
                //SubIndex_list[p].scanBetween2(lowers[i],uppers[i],result,result2);
                SubIndex_list[p].scanLessEqual(predicate,result);
                
                /*
                // check result
                vector<uint64_t> ground(result.size() , 0UL );
                for(size_t i = 0 ; i < SubIndex_list[p].raw_data_key.size() ;i++){
                    if( SubIndex_list[p].raw_data_key[i] <= predicate  ){
                        uint32_t row_id = i;
                        uint32_t entry_id = row_id / 64;
                        uint32_t id_in_entry = row_id % 64;
                        ground[entry_id]  |=  (1UL << id_in_entry);
                    }
                }
                cout << "predicate: " << predicate <<  endl;
                
                for(size_t i = 0 ; i < SubIndex_list[p].raw_data_key.size() ;i++){
                    uint32_t row_id = i;
                    uint32_t entry_id = row_id / 64;
                    uint32_t id_in_entry = row_id % 64;

                    int ground_bit = ( ground[entry_id] & (1UL << id_in_entry) ) ? 1 :0 ;
                    int result_bit = ( result[entry_id] & (1UL << id_in_entry) ) ? 1 :0 ;

                    if(  ground_bit  != result_bit  ){
                        cout << "error at: " << i << ", data: " << SubIndex_list[p].raw_data_key[i] 
                        << ", ground : " << ground_bit << ", result : " << result_bit << endl;
                    }
                }
                cout << "success" << endl;
                */
            }
        
        }
        
        t1.Stop();
        double sumTime1 = t1.GetSeconds();
        std::cout << "[Info] scan time (msec): " << sumTime1 *1000 /100 << std::endl;
    }

};  



// Zipf distribution
template<class IntType = unsigned long, class RealType = double>
class zipf_distribution
{
public:
    typedef IntType result_type;

    static_assert(std::numeric_limits<IntType>::is_integer, "");
    static_assert(!std::numeric_limits<RealType>::is_integer, "");

    /// zipf_distribution(N, s, q)
    /// Zipf distribution for `N` items, in the range `[1,N]` inclusive.
    /// The distribution follows the power-law 1/(n+q)^s with exponent
    /// `s` and Hurwicz q-deformation `q`.
    zipf_distribution(const IntType n=std::numeric_limits<IntType>::max(),
                      const RealType s=1.0,
                      const RealType q=0.0)
            : n(n)
            , _s(s)
            , _q(q)
            , oms(1.0-s)
            , spole(abs(oms) < epsilon)
            , rvs(spole ? 0.0 : 1.0/oms)
            , H_x1(H(1.5) - h(1.0))
            , H_n(H(n + 0.5))
            , cut(1.0 - H_inv(H(1.5) - h(1.0)))
            , dist(H_x1, H_n)
    {
        if (-0.5 >= q)
            throw std::runtime_error("Range error: Parameter q must be greater than -0.5!");
    }
    void reset() {}

    IntType operator()(std::mt19937& rng)
    {
        while (true)
        {
            const RealType u = dist(rng);
            const RealType x = H_inv(u);
            const IntType  k = std::round(x);
            if (k - x <= cut) return k;
            if (u >= H(k + 0.5) - h(k))
                return k;
        }
    }

    /// Returns the parameter the distribution was constructed with.
    RealType s() const { return _s; }
    /// Returns the Hurwicz q-deformation parameter.
    RealType q() const { return _q; }
    /// Returns the minimum value potentially generated by the distribution.
    result_type min() const { return 1; }
    /// Returns the maximum value potentially generated by the distribution.
    result_type max() const { return n; }


private:
    IntType    n;     ///< Number of elements
    RealType   _s;    ///< Exponent
    RealType   _q;    ///< Deformation
    RealType   oms;   ///< 1-s
    bool       spole; ///< true if s near 1.0
    RealType   rvs;   ///< 1/(1-s)
    RealType   H_x1;  ///< H(x_1)
    RealType   H_n;   ///< H(n)
    RealType   cut;   ///< rejection cut
    std::uniform_real_distribution<RealType> dist;  ///< [H(x_1), H(n)]

    // This provides 16 decimal places of precision,
    // i.e. good to (epsilon)^4 / 24 per expanions log, exp below.
    static constexpr RealType epsilon = 2e-5;

    /** (exp(x) - 1) / x */
    static double
    expxm1bx(const double x)
    {
        if (std::abs(x) > epsilon)
            return std::expm1(x) / x;
        return (1.0 + x/2.0 * (1.0 + x/3.0 * (1.0 + x/4.0)));
    }

    /** log(1 + x) / x */
    static RealType
    log1pxbx(const RealType x)
    {
        if (std::abs(x) > epsilon)
            return std::log1p(x) / x;
        return 1.0 - x * ((1/2.0) - x * ((1/3.0) - x * (1/4.0)));
    }
    /**
     * The hat function h(x) = 1/(x+q)^s
     */
    const RealType h(const RealType x)
    {
        return std::pow(x + _q, -_s);
    }

    /**
     * H(x) is an integral of h(x).
     *     H(x) = [(x+q)^(1-s) - (1+q)^(1-s)] / (1-s)
     * and if s==1 then
     *     H(x) = log(x+q) - log(1+q)
     *
     * Note that the numerator is one less than in the paper
     * order to work with all s. Unfortunately, the naive
     * implementation of the above hits numerical underflow
     * when q is larger than 10 or so, so we split into
     * different regimes.
     *
     * When q != 0, we shift back to what the paper defined:

     *    H(x) = (x+q)^{1-s} / (1-s)
     * and for q != 0 and also s==1, use
     *    H(x) = [exp{(1-s) log(x+q)} - 1] / (1-s)
     */
    const RealType H(const RealType x)
    {
        if (not spole)
            return std::pow(x + _q, oms) / oms;

        const RealType log_xpq = std::log(x + _q);
        return log_xpq * expxm1bx(oms * log_xpq);
    }

    /**
     * The inverse function of H(x).
     *    H^{-1}(y) = [(1-s)y + (1+q)^{1-s}]^{1/(1-s)} - q
     * Same convergence issues as above; two regimes.
     *
     * For s far away from 1.0 use the paper version
     *    H^{-1}(y) = -q + (y(1-s))^{1/(1-s)}
     */
    const RealType H_inv(const RealType y)
    {
        if (not spole)
            return std::pow(y * oms, rvs) - _q;

        return std::exp(y * log1pxbx(oms * y)) - _q;
    }
};