# Experiments on SSDs
The experiments of each method on the SSD are divided into two steps.
1. Build an index and write it to the SSD
2. Read the index from the SSD on demand and perform a Scan

Let's take LiveBin as an example. For the rest of the methods, just modify the corresponding directory names.

## Generate an index
```
cd livebin_ssd
```

Modify CMakeLists.txt Lines 14-17

```
set(SOURCES
    gen.cpp
    BufferPoolManager.cpp
)
```
generate index
```
mkdir build
cd build
cmake ..
make
./test
```

## Scan on SSDs

```
cd livebin_ssd
```

Modify CMakeLists.txt Lines 14-17

```
set(SOURCES
    test.cpp
    BufferPoolManager.cpp
)
```

Run Scans

```
cd build
cmake ..
make
./test
```