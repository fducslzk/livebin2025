# System Integration (DuckDB)

This is the source code for integrating LiveBin into DuckDB



## LiveBin
- Complie
    ```
    cd duckdb_livebin/
    DISABLE_SANITIZER=1 GEN=ninja BUILD_TPCH=1 BUILD_JSON=1 BUILD_AUTOCOMPLETE=1 make
    ```

- Test
    ```
    cd build/release/
    ./duckdb tpch_20

    load tpch;
    call dbgen(sf=20);    -- generate data of tpch 20G

    .timer on
    create index idx_price on lineitem(l_extendedprice);            -- create index LiveBin
    create index idx_shipdate on lineitem(l_shipdate);
    create index idx_discount on lineitem(l_discount);
    create index idx_quantity on lineitem(l_quantity);

    set threads = 1;        -- run tpch Q6 with raw scan
    pragma tpch(6);
    pragma tpch(6);
    pragma tpch(6);

    set enable_selection_vector_bitmap = true ;     -- run tpch Q6 with LiveBin
    pragma tpch(6);
    pragma tpch(6);
    pragma tpch(6);
    ```

## Note
We have removed the "extension/httpfs" directory. If the code compilation fails, you need to download the corresponding code section.