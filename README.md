A ultra low latency NASDAQ ITCH market data parser
- Metrics
    - Throughput/Scale: 8.24M MoldUDP64 packets（11.76 GB）1.66M AAPL NASDAQ ITCH 5.0 events，0 packet drops (imissed=0)，0 sequence gaps, processed by (Intel X520) NIC at 10Gbps.
    - Latency (n=8,000,000)：p50 = 323 ns | p99 = 675 ns | p99.99 = 2.15 µs | p99.999 = 3.45 µs
    - Correctness：End-of-day book reconciliation Active orders: 0（validation success)
- System Architecture
```mermaid
flowchart LR
    NIC[/"NIC"/]
    PMD["DPDK PMD<br/>RX Ring 8192 · Burst 64"]
    Mold["MoldUDP64 Parser"]
    ITCH["ITCH 5.0 Decoder"]

    subgraph Book["Level2_Order_Book"]
        direction TB
        Map["Flat_map"]
        Pool["Memory_pool"]
        Tick["TickBookSide<br/>O(1) Bitmap"]
    end

    NIC ==> PMD
    PMD ==> Mold
    Mold ==> ITCH
    ITCH ==> Book
    Map --- Pool
    Map --- Tick
```

- Key Engineering Highlights
  - Zero-allocation hot path： Memory_pool open addressing Flat_map
  - Price Level Indexing：TickBookSide 用直接定址数组 + 64-bit 位图覆盖热区价格，冷区平滑降级到 FlatBookSide；
  - OS / Hardware Determinism：isolcpus / nohz_full / rcu_nocbs + IRQ 亲和性迁移 + /dev/cpu_dma_latency=0 + SCHED_FIFO。










