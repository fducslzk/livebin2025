# LiveBin on static workload

This is the source code for index proposed in this paper on static workloads. 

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

You can adjust the experimental configuration in `LiveBin::doScanTest()`