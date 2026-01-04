
This is the source code for Cabin.

The implementation of the original paper code is in https://github.com/schencoding/Cabin

Yiyuan Chen and Shimin Chen. 2024. Cabin: A Compressed Adaptive Binned Scan Index. Proc. ACM Manag. Data 2, 1, Article 57 (February 2024), 26 pages. https://doi.org/10.1145/3639312

## Complie
```
mkdir build
cd build
cmake ../
make
```

## Test
```
./Cabin -s 1000000000 -p 3 -a 0 -m 0.00075
```

**Default Configuration：** ： 1 billion uniform int32_t, selectivity from 0% to 99% (report average time),  operator: <=

You can adjust the experimental configuration in `test.cpp`