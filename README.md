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
  - Zero-allocation hot path： Use a memory_pool to manage allocation of order object. Use a open addressing Flat_map to map orderId to order object so we can avoid the allocation of object when we use unordered_map.
  - Price Level Indexing：TickBookSide - use a Tick indexed array(O(1) access) as BookSide for hot prices. For out of ranged cold prices, we use FlatBookSide as a backup
  - OS / Hardware Determinism：isolcpus / nohz_full / rcu_nocbs + IRQ affinity + /dev/cpu_dma_latency=0 + SCHED_FIFO

    
- Iterative Optimization & Benchmarks

  
| Version | P50 (ns) | P90 (ns) | P99 (ns) | P99.99 (ns) | P99.999 (ns) | Max (ns) | imissed / Gaps | Samples |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :---: | ---: |
| V1.1 Baseline | 315 | 492 | 828 | 12,964 | 26,168 | 685,262 | — | 8,000,000 |
| V1.2 No Dynamic Allocation | 318 | 486 | 774 | 13,378 | 26,106 | 113,648 | — | 8,000,000 |
| V1.3 `isolcpus=6-7`, RX=8192 | 316 | 481 | 770 | 16,070 | 26,136 | 36,376 | 0 / 0 | 8,000,000 |
| V1.4 `TickBookSide` | 322 | 482 | 671 | 3,873 | 25,675 | 34,516 | 0 / 0 | 8,000,000 |
| **V1.5 PM-QoS + `chrt -f 50`** | **323** | **483** | **675** | **2,145** | **3,449** | **23,684** | **0 / 0** | **8,000,000** |


V1.1 → V1.5: P99 -18.5% | P99.99 -83.5% | P99.999 -86.8% | Max -96.5% (out of 8,244,737 total RX packets, 0 drops, 0 sequence gaps).

- Benchmark Methodology & Testbed
    - Hardware specification :
    - CPU isolation and run-time configuration:
    - Compilation flag :

- Build & Run :


  ## Roadmap
- [x] V1.1–V1.2: DPDK zero-copy RX, `Flat_map` + `Memory_pool`
- [x] V1.3–V1.5: CPU isolation, `TickBookSide` O(1) bitmap, PM-QoS + `SCHED_FIFO`
- [ ] V1.6: Lock-free `SPSCQueue` & MoldUDP64 gap recovery (mock rewind server)
- [ ] V1.7: Isolated Strategy Engine & end-to-end Tick-to-Trade latency

  





