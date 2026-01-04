# Column Sketches on static workload

This is the source code for Column Sketches.

Brian Hentschel, Michael S. Kester, and Stratos Idreos. 2018. Column Sketches: A Scan Accelerator for Rapid and Robust Predicate Evaluation. In Proceedings of the 2018 International Conference on Management of Data (SIGMOD '18). Association for Computing Machinery, New York, NY, USA, 857–872. https://doi.org/10.1145/3183713.3196911

## Complie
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