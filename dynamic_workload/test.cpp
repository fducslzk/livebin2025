#include <iostream>
#include <vector>
#include <fstream>
#include <algorithm>
#include <random>
#include <thread>
#include <immintrin.h>
#include <stdexcept> 
#include <x86intrin.h>
#include <unordered_set>

#include "bindex.hpp"
#include "timer.hpp"

using namespace std;

typedef int32_t KeyType;

uint32_t pack_now = PACK_NUM;
mutex insert_mtx;

auto rand_per = std::bind(std::uniform_int_distribution<uint32_t>(0, 100U),std::default_random_engine(232));
int32_t predicate = 5000;
uint32_t t_time = 5000;
uint32_t trans_nums = 100;


void insert_1_per(vector<Bindex<KeyType>>& bindex_list){
    insert_mtx.lock();

    uint32_t before_num = pack_now;
    uint32_t after_num = before_num + 10U;
    for(uint32_t i = before_num ; i < after_num ; i++ ){
        bindex_list[i].buildBindex(STANDARD_VECTOR_SIZE);
        bindex_list[i].init_mvcc_info();
    }
    pack_now = after_num;

    insert_mtx.unlock();
}


void thread_task(vector<Bindex<KeyType>>* bindex_list, uint32_t udi_ratio ,vector<uint64_t>* result){
    double time_l = 0;
    //HybridTimer t3{};

    for(uint32_t i = 0 ; i < trans_nums ;i++){
        uint32_t randv = rand_per();
        if( randv > udi_ratio ){
            //t3.Start();
            for(size_t p = 0 ; p < pack_now ; p++){
                (*bindex_list)[p].mvcc_scan_lessthan(predicate,t_time,*result);
            }
            //t3.Stop();
            //time_l = t3.GetSeconds();
            //std::cout << "scan: " <<  time_l *1000 << std::endl;
        }
        else if( randv < (udi_ratio / 3U) ){
            //t3.Start();
            for(size_t p = 0 ; p < pack_now ; p++){
                (*bindex_list)[p].update_1_per();
            }
            //t3.Stop();
            //time_l = t3.GetSeconds();
            //std::cout << "update: " <<  time_l *1000 << std::endl;    
        }
        else if( randv < (udi_ratio / 3U)*2 ){
            //t3.Start();
            for(size_t p = 0 ; p < pack_now ; p++){
                (*bindex_list)[p].delete_1_per();
            }
            //t3.Stop();
            //time_l = t3.GetSeconds();
            //std::cout << "delete: " <<  time_l *1000 << std::endl; 
        }
        else{
            //t3.Start();
            insert_1_per(*bindex_list);  
            //t3.Stop();
            //time_l = t3.GetSeconds();
            //std::cout << "insert: " <<  time_l *1000 << std::endl;
        }

    }
}


int main(int argc, char* argv[]) {

    uint32_t udi_ratio = 0;

    if (argc < 2) {
        return 1;
    }else{
        udi_ratio = std::stoi(argv[1]);
    }


    cout << "[Info] start !" << endl;

    // insert raw data
    auto dice = std::bind(std::uniform_int_distribution<KeyType>(0, 10000),std::default_random_engine(232));
    vector<Bindex<KeyType>> bindex_list(MAX_PACK);
    for(size_t p = 0 ; p < MAX_PACK ; p++){
        bindex_list[p].Init("lineitem",0,p);
        for (size_t i = 0; i < PACK_ROW_NUM; i++) {
            KeyType k = dice();
            bindex_list[p].insertPair( k, i );
        }
    }
    std::cout << "[Info] insert data end " << std::endl;


    // create bindex
    HybridTimer t2{};
    t2.Start();
    for( size_t p = 0 ; p < pack_now ; p++){
        bindex_list[p].buildBindex(STANDARD_VECTOR_SIZE);
        bindex_list[p].init_mvcc_info();
    }
    t2.Stop();
    double sumTime2 = t2.GetSeconds();
    std::cout << "[Info] build time : " << sumTime2 *1000 << std::endl;
    


    std::vector<std::thread> threads;
    const int NUM_THREADS = 8;

    // result and valid array
    vector<vector<uint64_t>> result(NUM_THREADS);
    for(int i = 0 ; i < NUM_THREADS ;i++){
        result[i].resize(bit_array_size,0U);
    }
    

    HybridTimer t1{};
    
    t1.Start();
    for (int i = 0; i < NUM_THREADS; ++i) {
        threads.emplace_back(thread_task, &bindex_list,udi_ratio,&(result[i]));
    }

    for (auto& t : threads) {
        t.join();
    }

    t1.Stop();

    double sumTime1 = t1.GetSeconds();
    std::cout << udi_ratio <<  ", t: " << sumTime1 *1000 << ", tps: " << (double)(trans_nums*NUM_THREADS)/sumTime1  << std::endl;
    
    return 0;
}