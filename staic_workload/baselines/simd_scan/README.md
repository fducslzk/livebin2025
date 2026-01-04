# SIMD Scan on static workload

This is the source code for SIMD Scan.

Thomas Willhalm, Nicolae Popovici, Yazan Boshmaf, Hasso Plattner, Alexander Zeier, and Jan Schaffner. 2009. SIMD-scan: ultra fast in-memory table scan  using on-chip vector processing units. Proc. VLDB Endow. 2, 1 (August 2009), 385–394. https://doi.org/10.14778/1687627.1687671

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