# LiveBin: A Localized and Version-Aware Binned Scan Index

This repository contains the source code and experimental frameworks for the LiveBin paper.

## Abstract

Recent advancements in Binned Scan Index have demonstrated significant potential for accelerating scan operators in main memory analytical databases. This capability stems from the Draft-Refine paradigm – a two-phase approach that first generates approximate draft results, then refines them using auxiliary metadata stored in the index. Despite achieving state-of-the-art scan performance, current designs still suffer from two major inefficiencies: (1) Refinement-phase overhead: While modern techniques improve draft accuracy to reduce refinement iterations, each refinement operation incurs substantial random memory access costs, and (2) Dynamic data inefficiency: When considering MVCC, scan operators need to determine the visible version of records for current transaction. The overhead of visibility checking is substantially greater than the cost of predicate evaluation. Consequently, leveraging a Binned Scan Index for scans yields only marginal improvements in total execution time.

We propose LiveBin, a localized and version-aware Binned Scan Index that addresses these challenges through two key techniques: (1) Localization partitions a complete index into logically independent sub-indexes. While prior work strives to reduce refinement frequency through more complex draft generation, LiveBin employs Localization to decrease per-refinement random memory access overhead. This effectively reduces refinement-phase overhead while maintaining efficient draft generation. (2) Version-aware indexing embeds a hierarchical versioning structure, which extends the Draft-Refine paradigm to visibility checking. This integration consequently minimizes visibility validation and version chain traversal overhead. Experimental results demonstrate that LiveBin achieves 2.2–2.6× faster scan performance than state-of-the-art methods under identical memory budgets. We further integrated LiveBin into DuckDB, and the enhanced system achieved end-to-end speedups of 2.4–5.0× compared to the original DuckDB on TPC-H Q6 and SSB Q1 queries.

## Repository Structure

```
livebin2025/
├── staic_workload/        # Micro-benchmarks on static (immutable) data
│   ├── livebin/           # LiveBin index
│   ├── livebin_low_memory/# LiveBin under a reduced memory budget
│   └── baselines/         # BinDex, Cabin, Column Sketches, SIMD Scan
├── dynamic_workload/      # Micro-benchmark on dynamic data (MVCC, UDI transactions)
├── duckdb_integration/    # DuckDB with LiveBin integrated (end-to-end TPC-H / SSB)
└── ssd_experiment/        # Scan experiments where the index resides on SSD
    ├── livebin_ssd/
    ├── bptree_ssd/
    ├── cabin_ssd/
    ├── column_sketch_ssd/
    └── simd_ssd/
```

Each subdirectory contains its own `README.md` with method-specific details. This document gives an overall guide on how to build and run every part of the repository.

## Requirements

- Linux (the code and build scripts are developed and tested on Linux)
- A C++ compiler with C++11 support or newer (GCC or Clang)
- [CMake](https://cmake.org) (>= 3.10 recommended)
- Make (or Ninja for the DuckDB build)
- Python 3 (only needed for the DuckDB integration build)

For the SSD experiments, an SSD device (or a mounted path on SSD) is required to store the generated index files.

---

## 1. Static Workload Micro-benchmark (`staic_workload/`)

This experiment compares LiveBin against four baselines (BinDex, Cabin, Column Sketches, SIMD Scan) on static, immutable data. All methods follow the same build-and-run procedure.

### 1.1 Build

Enter any method's directory (e.g., `livebin`) and build with CMake:

```bash
cd staic_workload/livebin
mkdir build
cd build
cmake ../
make
```

Repeat the same steps for the other directories (`livebin_low_memory`, `baselines/bindex`, `baselines/cabin`, `baselines/column_sketches`, `baselines/simd_scan`).

### 1.2 Run

Most methods are run without arguments:

```bash
./test
```

Cabin takes extra command-line parameters (data size, bits, algorithm variant, memory budget):

```bash
./Cabin -s 1000000000 -p 3 -a 0 -m 0.00075
```

### 1.3 Default configuration

- Data: 1 billion uniformly distributed `int32_t` values
- Predicate: `<=` with selectivity swept from 0% to 99% (the average scan time is reported)

### 1.4 Changing the configuration

- LiveBin: adjust the experimental configuration in `LiveBin::doScanTest()`
- Baselines: adjust the experimental configuration in each directory's `test.cpp`

---

## 2. Dynamic Workload Micro-benchmark (`dynamic_workload/`)

This experiment evaluates LiveBin under MVCC with concurrent update/delete/insert (UDI) transactions and MVCC scans.

### 2.1 Build

```bash
cd dynamic_workload
mkdir build
cd build
cmake ../
make
```

### 2.2 Run

```bash
./test 10
```

The second parameter represents the proportion of UDI transactions.

### 2.3 Transaction types

The benchmark interleaves **four types** of transactions:

1. Insert 1% of the data
2. Delete 1% of the data
3. Update 1% of the data
4. Execute the MVCC scan query

### 2.4 Changing the configuration

You can adjust the experimental configuration in `thread_task()` in `test.cpp`.

---

## 3. DuckDB Integration (`duckdb_integration/`)

This is a fork of DuckDB with LiveBin integrated as the underlying index structure, used for end-to-end query evaluation (e.g., TPC-H Q6, SSB Q1). A technical report describing the integration is provided in `duckdb_integration/technical_report.pdf`.

> **Note:** The `extension/httpfs` directory has been removed from this fork. If compilation fails, download the corresponding code section from the official DuckDB repository.

### 3.1 Build

```bash
cd duckdb_integration/duckdb_livebin_static
DISABLE_SANITIZER=1 GEN=ninja BUILD_TPCH=1 BUILD_JSON=1 BUILD_AUTOCOMPLETE=1 make
```

This produces the DuckDB CLI in `build/release/`.

### 3.2 Run (TPC-H Q6 example)

```bash
cd build/release/
./duckdb tpch_20

load tpch;
call dbgen(sf=20);    -- generate data of tpch 20G

.timer on
create index idx_price on lineitem(l_extendedprice);   -- create LiveBin index
create index idx_shipdate on lineitem(l_shipdate);
create index idx_discount on lineitem(l_discount);
create index idx_quantity on lineitem(l_quantity);

set threads = 1;        -- run tpch Q6 with raw scan
pragma tpch(6);
pragma tpch(6);
pragma tpch(6);

set enable_selection_vector_bitmap = true;     -- run tpch Q6 with LiveBin
pragma tpch(6);
pragma tpch(6);
pragma tpch(6);
```

The first three runs use DuckDB's original raw scans; the last three use LiveBin via the `enable_selection_vector_bitmap` switch. Comparing the reported timings of the two groups yields the end-to-end speedup.

### 3.3 Running SSB

To evaluate SSB Q1, generate SSB data (e.g., with the `ssb-dbgen` tool) and create LiveBin indexes on the relevant `lineorder` columns, following the same pattern as above.

---

## 4. SSD Experiments (`ssd_experiment/`)

These experiments evaluate each method when the index is too large for memory and resides on SSD. Each method directory (`livebin_ssd`, `bptree_ssd`, `cabin_ssd`, `column_sketch_ssd`, `simd_ssd`) follows the same two-step procedure. Below we use `livebin_ssd` as an example; for the other methods, just modify the directory names accordingly.

### 4.1 Step 1: Generate the index and write it to the SSD

```bash
cd ssd_experiment/livebin_ssd
```

Edit lines 14–17 of `CMakeLists.txt` to select the generation source:

```cmake
set(SOURCES
    gen.cpp
    BufferPoolManager.cpp
)
```

Then build and run:

```bash
mkdir build
cd build
cmake ..
make
./test
```

### 4.2 Step 2: Read the index from the SSD on demand and perform scans

Edit lines 14–17 of `CMakeLists.txt` again to select the scan source:

```cmake
set(SOURCES
    test.cpp
    BufferPoolManager.cpp
)
```

Then rebuild and run:

```bash
cd build
cmake ..
make
./test
```

---

## Baselines

- Binned Scan Index:
    - `Bindex`:
        Linwei Li, Kai Zhang, Jiading Guo, Wen He, Zhenying He, Yinan Jing, Weili Han, and X. Sean Wang. 2020. BinDex: A Two-Layered Index for Fast and Robust Scans. In Proceedings of the 2020 ACM SIGMOD International Conference on Management of Data (SIGMOD '20). Association for Computing Machinery, New York, NY, USA, 909–923. https://doi.org/10.1145/3318464.3380563
    - `Cabin`:
        Yiyuan Chen and Shimin Chen. 2024. Cabin: A Compressed Adaptive Binned Scan Index. Proc. ACM Manag. Data 2, 1, Article 57 (February 2024), 26 pages. https://doi.org/10.1145/3639312
- Lossy Compression:
    - `Column Sketches`:
        Brian Hentschel, Michael S. Kester, and Stratos Idreos. 2018. Column Sketches: A Scan Accelerator for Rapid and Robust Predicate Evaluation. In Proceedings of the 2018 International Conference on Management of Data (SIGMOD '18). Association for Computing Machinery, New York, NY, USA, 857–872. https://doi.org/10.1145/3183713.3196911
- Tree-based index:
    - `B+ tree`
    - `BwTree`:
        J. J. Levandoski, D. B. Lomet and S. Sengupta, "The Bw-Tree: A B-tree for new hardware platforms," 2013 IEEE 29th International Conference on Data Engineering (ICDE), Brisbane, QLD, Australia, 2013, pp. 302-313, doi: 10.1109/ICDE.2013.6544834.
- SIMD Scan:
    -   Thomas Willhalm, Nicolae Popovici, Yazan Boshmaf, Hasso Plattner, Alexander Zeier, and Jan Schaffner. 2009. SIMD-scan: ultra fast in-memory table scan using on-chip vector processing units. Proc. VLDB Endow. 2, 1 (August 2009), 385–394. https://doi.org/10.14778/1687627.1687671

## Reproduction Guide (Summary)

| Experiment | Directory | Key commands | Config location |
|---|---|---|---|
| Static workload | `staic_workload/<method>` | `mkdir build && cd build && cmake ../ && make && ./test` | `LiveBin::doScanTest()` / `test.cpp` |
| Dynamic workload | `dynamic_workload` | same as above, then `./test <udi_ratio>` | `thread_task()` in `test.cpp` |
| DuckDB end-to-end | `duckdb_integration/duckdb_livebin_static` | `DISABLE_SANITIZER=1 GEN=ninja BUILD_TPCH=1 BUILD_JSON=1 BUILD_AUTOCOMPLETE=1 make` | DuckDB session pragmas |
| SSD experiment | `ssd_experiment/<method>_ssd` | build with `gen.cpp` then rebuild with `test.cpp` | lines 14–17 of `CMakeLists.txt` |

For method-specific details, refer to the `README.md` inside each subdirectory.
