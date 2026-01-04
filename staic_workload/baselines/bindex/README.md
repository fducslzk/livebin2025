# BinDex on static workload

This is the source code for BinDex.

Linwei Li, Kai Zhang, Jiading Guo, Wen He, Zhenying He, Yinan Jing, Weili Han, and X. Sean Wang. 2020. BinDex: A Two-Layered Index for Fast and Robust Scans. In Proceedings of the 2020 ACM SIGMOD International Conference on Management of Data (SIGMOD '20). Association for Computing Machinery, New York, NY, USA, 909–923. https://doi.org/10.1145/3318464.3380563

## Compile
```
mkdir build
cd build
cmake ../
make
```

## Test
```
./test
```

**Default Configuration：** ： 1 billion uniform int32_t, selectivity from 0% to 99% (report average time),  operator: <=

You can adjust the experimental configuration in `test.cpp`