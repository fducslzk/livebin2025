#include <iostream>
#include <vector>
#include <fstream>
#include "ColSkt.hpp"
#include <algorithm>
#include <random>
#include <thread>
#include "timer.hpp"
#include <functional>

using namespace std;

#define PACK_ROW_NUM 1000000000
typedef int32_t KeyType;


int main() {

    
    auto dice = std::bind(std::uniform_int_distribution<KeyType>(0,10000),std::default_random_engine(232));
    ColSkt<KeyType> column_sketches;

    
    column_sketches.Init("tablename",0,0);
    for (size_t id = 0; id < PACK_ROW_NUM; id++) {
        KeyType k = dice();
        column_sketches.insertPair( k, id );
    }
    
    std::cout << "[Info] insert data end " << std::endl;


    HybridTimer t2{};
    t2.Start();
    column_sketches.buildColSkt(256);    
    t2.Stop();
    double sumTime2 = t2.GetSeconds();
    std::cout << "[Info] build time (msec): " << sumTime2 *1000 << std::endl;
    

    
    uint32_t bitmap_n = (PACK_ROW_NUM+63) / 64 ;
    vector<uint64_t> result;
    result.resize(bitmap_n ,0UL );
    
    HybridTimer t1{};
    t1.Start();
    for(int i = 0 ; i < 100 ;i++){
        KeyType predicate =  i*100 ;
        column_sketches.scanLessEqual(predicate,result);
    }
    t1.Stop();
    double sumTime1 = t1.GetSeconds();
    std::cout << "[Info] scan time (msec): " << sumTime1 *1000/100 << std::endl;
    
    return 0;
}