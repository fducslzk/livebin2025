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

#define PACK_ROW_NUM 1000000000
#define STANDARD_VECTOR_SIZE 31250000
typedef int32_t KeyType;



int main() {

    auto dice = std::bind(std::uniform_int_distribution<KeyType>(0,10000),std::default_random_engine(232));
    Bindex<KeyType> bindex;

    bindex.Init("tablename",0,0);
    for (size_t id = 0; id < PACK_ROW_NUM; id++) {
        KeyType k = dice();
        //cout << value << endl;
        bindex.insertPair( k, id );
    }
    std::cout << "[Info] insert data end " << std::endl;

    HybridTimer t2{};
    t2.Start();
    bindex.buildBindex(STANDARD_VECTOR_SIZE);    
    t2.Stop();
    double sumTime2 = t2.GetSeconds();
    std::cout << "[Info] build time (msec): " << sumTime2 *1000 << std::endl;
    

    vector<uint64_t> result;
    result.resize( bindex.filter_bit_vector[0].size(),0U );

    HybridTimer t1{};
    t1.Start();

    for(int i = 0 ; i < 100 ;i++){
        KeyType predicate =  i*100 ;
        bindex.scanLessEqual(predicate,result);       
    }
    
    t1.Stop();
    double sumTime1 = t1.GetSeconds();
    std::cout << "[Info] scan time (msec): " << sumTime1 *1000/100 << std::endl;

    return 0;
}