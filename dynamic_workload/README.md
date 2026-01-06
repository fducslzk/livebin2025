# LiveBin on dynamic workload

This is the source code for index proposed in this paper on dynamic workloads.(MVCC) 

## Compile
```
mkdir build
cd build
cmake ../
make
```

## Test
```
./test  10
```
The second parameter represents the proportion of UDI transactions.

There are a total of **four types** of transactions:

    Insert 1% of the data

    Delete 1% of the data
    
    Update 1% of the data
    
    Execute the MVCC Scan query


You can adjust the experimental configuration in `thread_task()`

