An ultra low latency NASDAQ ITCH market data parser
## Metrics
    - Throughput/Scale: 8.24M MoldUDP64 packets（11.76 GB）1.66M AAPL NASDAQ ITCH 5.0 events，0 packet drops (imissed=0)，0 sequence gaps,processed via an Intel X520 10GbE NIC.
    - Latency (n=8,000,000)：p50 = 323 ns | p99 = 675 ns | p99.99 = 2.15 µs | p99.999 = 3.45 µs
    - Correctness：End-of-day book reconciliation Active orders: 0（validation success)
## System Architecture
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

## Key Engineering Highlights
  - Zero-allocation hot path： Use a memory_pool to manage allocation of order object. Use an open addressing Flat_map to map orderId to order object so we can avoid the allocation of object when we use unordered_map.
  - Price Level Indexing：TickBookSide - use a tick-indexed array(O(1) access) as BookSide for hot prices. For out-of-range cold prices, we use FlatBookSide as a backup
  - OS / Hardware Determinism：isolcpus / nohz_full / rcu_nocbs + IRQ affinity + /dev/cpu_dma_latency=0 + SCHED_FIFO

## Iterative Optimization & Benchmarks
  
| Version | P50 (ns) | P90 (ns) | P99 (ns) | P99.99 (ns) | P99.999 (ns) | Max (ns) | imissed / Gaps | Samples |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :---: | ---: |
| V1.1 Baseline | 315 | 492 | 828 | 12,964 | 26,168 | 685,262 | — | 8,000,000 |
| V1.2 No Dynamic Allocation | 318 | 486 | 774 | 13,378 | 26,106 | 113,648 | — | 8,000,000 |
| V1.3 `isolcpus=6-7`, RX=8192 | 316 | 481 | 770 | 16,070 | 26,136 | 36,376 | 0 / 0 | 8,000,000 |
| V1.4 `TickBookSide` | 322 | 482 | 671 | 3,873 | 25,675 | 34,516 | 0 / 0 | 8,000,000 |
| **V1.5 PM-QoS + `chrt -f 50`** | **323** | **483** | **675** | **2,145** | **3,449** | **23,672** | **0 / 0** | **8,000,000** |

V1.4 (TickBookSide + Replace_order in-place node reuse) broke the cache/binary-search bottleneck and cut P99.99 from 16.1 µs to 3.9 µs.

V1.5 (PM-QoS + SCHED_FIFO) eliminated the ~25.7 µs OS preemption/wakeup wall and collapsed P99.999 from 25.7 µs to 3.45 µs.

V1.1 → V1.5: P99 -18.5% | P99.99 -83.5% | P99.999 -86.8% | Max -96.5% (out of 8,244,737 total RX packets, 0 drops, 0 sequence gaps).

## Benchmark Methodology & Testbed
    - Hardware specification : i7-14700K(5.6Ghz) Ubuntu 24.04.4 LTS 
    - CPU isolation: GRUB_CMDLINE_LINUX_DEFAULT="quiet splash isolcpus=domain,6-7 nohz_full=6-7 rcu_nocbs=6-7 irqaffinity=0"
    - Compilation flag :g++ -std=c++20 -O3 -march=native -Wall -Wextra $(pkg-config --cflags --libs libdpdk)
    - Scope : Currently single-symbol (AAPL) replay; multi-symbol scaling, gap recovery, and strategy engine are tracked below.”
## Build & Run :
    - run parser command : ```bash sudo chrt -f 50 ./dpdk_market_data_handler -l 6 ```
    - packet replay command : ```bash ./itch_replay_sender 01302019.NASDAQ_ITCH50 10.10.10.2 5000 10.10.10.1 ```
<details>
<summary>Sample Output (V1.5, 8.24M packets)</summary>

```text
DPDK RX stats:
ipackets: 8244737
ibytes:   11757056786
imissed:  0
ierrors:  0
rx_nombuf:0

Order book summary for AAPL:
Active orders: 0
validation success
latency of parsing mold64udp (n=8000000)
p50: 323 ns
p90: 483 ns
p99: 675 ns
p99.99: 2145 ns
p99.999: 3449 ns
max: 23672 ns
```

</details>



  ## Roadmap
- [x] V1.1–V1.2: DPDK zero-copy RX, `Flat_map` + `Memory_pool`
- [x] V1.3–V1.5: CPU isolation, `TickBookSide` O(1) bitmap, PM-QoS + `SCHED_FIFO`
- [ ] V1.6: Lock-free `SPSCQueue` & MoldUDP64 gap recovery (mock rewind server)
- [ ] V1.7: Isolated Strategy Engine & end-to-end Tick-to-Trade latency

  





