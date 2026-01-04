#include <iostream>
#include <vector>
#include <fstream>
#include "bindex.hpp"
#include <algorithm>
#include <random>
#include <thread>
#include "timer.hpp"
#include <functional>

using namespace std;

#define PACK_NUM 20000
#define PACK_ROW_NUM 50000
#define STANDARD_VECTOR_SIZE 12500
typedef int32_t KeyType;

uint32_t build_num = 8000;
double pos_array_ratio = 1.0;

int main() {
    
    auto dice = std::bind(std::uniform_int_distribution<KeyType>(0,10000),std::default_random_engine(232));
    vector<Bindex<KeyType>> bindex_list(PACK_NUM);

    for(size_t p = 0 ; p < PACK_NUM ; p++){
        bindex_list[p].Init("lineitem",0,p);
        for (size_t id = 0; id < PACK_ROW_NUM; id++) {
            KeyType k = dice();
            //cout << value << endl;
            bindex_list[p].insertPair( k, id );
        }
    }
    

    std::cout << "[Info] insert data end " << std::endl;

    HybridTimer t2{};
    t2.Start();
    for( size_t p = 0 ; p < PACK_NUM ; p++){
        bindex_list[p].buildBindex(STANDARD_VECTOR_SIZE,build_num,pos_array_ratio);
        //std::cout << bindex_list[p].getInfo() << std::endl;
    }
    t2.Stop();
    double sumTime2 = t2.GetSeconds();
    std::cout << "[Info] build time (msec): " << sumTime2 *1000 << std::endl;
    
    //getchar();


    vector<uint64_t> result;
    result.resize( bindex_list[0].filter_bit_vector[0].size(),0U );

    HybridTimer t1{};
    t1.Start();

    for(int i = 0 ; i < 100 ;i++){
        KeyType predicate =  i*100 ;
    //t1.Start();
    for(size_t p = 0 ; p < PACK_NUM ; p++){
        //bindex_list[p].scanBetween2(lowers[i],uppers[i],result,result2);
        bindex_list[p].scanLessThan(predicate,result);
        
        /*
        vector<uint64_t> ground(result.size() , 0UL );
        for(size_t i = 0 ; i < bindex_list[p].raw_data_key.size() ;i++){
            if( bindex_list[p].raw_data_key[i] < predicate  ){
                uint32_t row_id = i;
                uint32_t entry_id = row_id / 64;
                uint32_t id_in_entry = row_id % 64;
                ground[entry_id]  |=  (1UL << id_in_entry);
            }
        }
        cout << "predicate: " << predicate <<  endl;
        
        for(size_t i = 0 ; i < bindex_list[p].raw_data_key.size() ;i++){
            uint32_t row_id = i;
            uint32_t entry_id = row_id / 64;
            uint32_t id_in_entry = row_id % 64;

            int ground_bit = ( ground[entry_id] & (1UL << id_in_entry) ) ? 1 :0 ;
            int result_bit = ( result[entry_id] & (1UL << id_in_entry) ) ? 1 :0 ;

            if(  ground_bit  != result_bit  ){
                cout << "error at: " << i << ", data: " << bindex_list[p].raw_data_key[i] 
                << ", ground : " << ground_bit << ", result : " << result_bit << endl;
            }
        }
        cout << "success" << endl;
        */
    }
    //t1.Stop();
    //double sumTime1 = t1.GetSeconds();
    //std::cout << (predicate*1.0/10000) << "," << sumTime1 *1000 << std::endl;
    
    
    }
    
    t1.Stop();
    double sumTime1 = t1.GetSeconds();
    std::cout << "[Info] total time (msec): " << sumTime1 *1000 << std::endl;

    
    uint32_t total_check_scan = 0;
    uint32_t total_part_scan = 0;
    for(size_t p = 0 ; p < PACK_NUM ; p++){
        total_check_scan +=  bindex_list[p].check_scan;
        total_part_scan +=  bindex_list[p].part_scan;
    }
    cout  << "check scan: " << total_check_scan << endl;
    cout  << "part scan: " << total_part_scan << endl;
    

    /*
    uint32_t total_refine = 0;
    double total_gen_time = 0;
    double total_refine_time = 0;

    for(size_t p = 0 ; p < PACK_NUM ; p++){
        total_refine += bindex_list[p].refine_num ;
        total_gen_time += bindex_list[p].gen_time ;
        total_refine_time += bindex_list[p].refine_time ;
    }  

    std::cout << "[Info] refine times : " << total_refine << std::endl;
    std::cout << "[Info] gen : " << total_gen_time << std::endl;
    std::cout << "[Info] refine : " << total_refine_time << std::endl;
    */

    return 0;
}