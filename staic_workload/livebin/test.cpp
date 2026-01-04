#include <iostream>
#include <vector>
#include <fstream>
#include "livebin.hpp"
#include <algorithm>
#include <random>
#include <thread>
#include "timer.hpp"
#include <functional>

using namespace std;
typedef int32_t KeyType;

int main() {

    LiveBin<KeyType> livebin;
    livebin.inputData();
    livebin.buildIndex();
    livebin.doScanTest();

    return 0;
}