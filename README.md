# gen-book

A generational order store for building a NASDAQ order book from a real ITCH 5.0 feed, designed from measured properties of the feed and benchmarked against modern hash maps.

Every execute, cancel, delete and replace message in an ITCH feed names an order only by its 64-bit reference number, so a book builder has to look the order up on almost every message. The standard tool for that lookup is a hash map. gen-book measures how reference numbers are assigned and how long orders live on one day of NASDAQ BX data, and builds a store around what it finds: recent orders live in a small array indexed directly by reference number (the *nursery*), and the few orders that outlive their slot move to a flat hash map (the *old generation*).

On 64,957,949 book messages, the nursery store takes **8.4 ns per message**, against **11.9 ns** for `ankerl::unordered_dense`, **16.5 ns** for `boost::unordered_flat_map` and **67.4 ns** for `std::unordered_map`, and every store produces the same counts, final live orders, final shares and checksum.

A full write-up with the method, a correctness proof for the nursery and all measurements is in [`paper/gen_book.pdf`](paper/gen_book.pdf).

> All numbers below are from an Apple M4 (4 performance + 6 efficiency cores, 16 MB L2 shared by the performance cores), GCC 16.2, `-O2`. The store, window and latency tables come from one back-to-back session of `tools/run_all.sh`; see [Reproducing](#reproducing).

## Results

### Stores compared

| store | ns per book message | relative to `std::unordered_map` |
|---|---|---|
| `std::unordered_map` | 67.4 | 1.0× |
| `boost::unordered_flat_map` (Boost 1.92) | 16.5 | 4.1× |
| `ankerl::unordered_dense::map` (5.3.3) | 11.9 | 5.7× |
| nursery, `std::unordered_map` old generation | 12.7 | 5.3× |
| **nursery, flat old generation** | **8.4** | **8.0×** |

Nursery stores use W = 65,536 slots per stream. The time is the median of 5 full replays, each into a fresh store, divided by the number of book messages (valid A, F, U, E, C, X and D messages).

### Where the speed comes from

Each step changes one thing and keeps the final book identical. Each was measured against the previous step in its own session, so the table shows the relative change.

| step | change in time per message |
|---|---|
| old generation: `ankerl::unordered_dense` instead of `std::unordered_map` | −33% |
| slot index by bit mask instead of `%` | −1% |
| skip the old-generation lookup for references above the stream maximum | −13% |

### Window size (nursery, flat old generation)

| W per stream | ns per book message | orders promoted |
|---|---|---|
| 1,024 | 12.9 | 9,659,070 (28.8% of new references) |
| 4,096 | 11.5 | 5,471,907 (16.3%) |
| 16,384 | 9.3 | 2,582,526 (7.7%) |
| **65,536** | **8.2** | **962,768 (2.9%)** |
| 262,144 | 8.7 | 280,030 (0.8%) |

A slot is 32 bytes, so W = 65,536 gives an 8 MiB nursery, which fits in the M4's 16 MB L2. W = 262,144 needs 32 MiB, promotes fewer orders, but no longer fits. The store comparison and this sweep are separate runs in the same session, which is why W = 65,536 shows 8.4 ns above and 8.2 ns here.

### Latency

One replay timed in batches of 1,024 consecutive book messages (63,435 full batches plus a final batch of 509), in ns per message:

| store | mean | p50 | p90 | p99 | p99.9 | max |
|---|---|---|---|---|---|---|
| nursery, flat old generation | 8.8 | 8.7 | 9.6 | 12.0 | 22.7 | 127 |
| `ankerl::unordered_dense::map` | 12.4 | 12.2 | 14.0 | 17.5 | 24.8 | 154 |

The p99.9 and maximum rest on few batches and vary between runs (in another run the nursery's p99.9 was 14.3 ns).

## What the feed looks like

All figures are for NASDAQ BX, 30 January 2019, up to 15:30 (see [Limitations](#limitations)).

**Reference numbers come from four interleaved counters.** Across all 33,572,445 new references (A, F, and the new reference of U), 73% are smaller than an earlier reference. Split by `r % 4`, every one of the four streams is strictly increasing: not a single drop in any stream. Within a stream, about one number in three appears on BX, and about half of the steps are exactly 4.

| stream (`r % 4`) | new references | below the stream maximum | largest gap |
|---|---|---|---|
| 0 | 9,128,437 | 0 | 2,256 |
| 1 | 7,244,740 | 0 | 3,528 |
| 2 | 9,729,779 | 0 | 3,204 |
| 3 | 7,469,489 | 0 | 2,356 |

**Most orders are touched while they are young.** For every touch (E, C, X, D, and the old reference of U), the age is how many numbers its own stream has handed out since the order was added: `(stream maximum − r) / 4`. Over 34,396,663 touches, none referred to an order that did not exist yet.

| age at most | share of touches |
|---|---|
| 0 | 9.4% |
| 511 | 54.6% |
| 2,047 | 70.2% |
| 32,767 | 92.2% |
| 65,535 | 95.2% |
| 524,287 | 99.3% |

**Few orders are alive at once.** 30,561,286 orders are added during the day, but at most 55,145 are live at the same moment, and 53,646 at the end of the data.

## Design

- **Streams and slots.** A reference `r` belongs to stream `r % 4` and to slot `(r / 4) & (W − 1)` of that stream. A slot holds the reference and the order (shares, price, side, stock locate).
- **Promotion.** When a new order needs a slot that holds a different live order, that order moves to the old generation, a flat hash map. Every live order is in exactly one place.
- **Lookups.** `find` and `remove` check the slot first and fall back to the old generation when the slot holds a different reference.
- **Skipping the old generation on adds.** Each stream keeps the largest reference added so far. A new reference above that maximum cannot already be live, so the duplicate check in the old generation is skipped. On this feed that is every add; any other input still takes the full check.

`run_book` replays the feed and is a template over the store, so every store runs exactly the same replay code.

## Using the store

The stores are header-only. Include `src/` (and `third_party/` for the flat old generation):

```cpp
#include "nursery_store.hpp"

// Old generation backed by std::unordered_map:
NurseryStore store(65536);                 // W = 65,536 slots per stream (a power of two)

// Or, faster, backed by ankerl::unordered_dense:
// #include <ankerl/unordered_dense.h>
// using FlatOld = MapStore<ankerl::unordered_dense::map<std::uint64_t, Order>>;
// BasicNursery<FlatOld> store(65536);

Order o{'B', /*stock_locate*/ 13, /*shares*/ 100, /*price*/ 1'250'000};
bool is_new = store.add(42, o);            // false if 42 was already live (order replaced)

if (Order* p = store.find(42)) {           // nullptr if 42 is not live
    p->shares -= 40;                       // e.g. a partial execution
}
store.remove(42);
std::size_t live = store.size();
```

Any type with the same four operations (`add`, `find`, `remove`, `size`) can be passed to `run_book`.

## Correctness

Every store produces the same statistics and the same checksum on the full file:

```
adds 30,561,286   executes 1,038,479   cancels 634,619   deletes 29,712,406   replaces 3,011,159
missing 0   duplicates 0   live_end 53,646   peak_live 55,145   shares_end 25,691,967
checksum 3459144820342162352
```

The checksum is the sum over orders live at the end of `ref × 1000003 + shares × 31 + price`, so it does not depend on the order in which a store keeps its entries.

The tests cover the feed statistics (`test_ref_order`, `test_order_age`), the replay and `HashStore` (`test_book`, 13 cases) and the nursery (`test_nursery`: the worked example, every duplicate and promotion case, and 120 randomised replays compared against `HashStore` on every counter, the final share total and the checksum, with windows from 1 to 4,096).

## Layout

| file | contents |
|---|---|
| `src/bytes.hpp`, `src/itch.hpp` | big-endian reads and ITCH message decoders (from [itch-reflect](https://github.com/Maliketh123/itch-reflect)) |
| `src/ref_order.hpp` | reference-number statistics, overall and per stream |
| `src/order_age.hpp` | order ages at every touch, as a power-of-two histogram |
| `src/order.hpp` | the stored order |
| `src/hash_store.hpp` | `MapStore<Map>`, a store over any hash map; `HashStore` uses `std::unordered_map` |
| `src/nursery_store.hpp` | `BasicNursery<Old>`, the nursery store; `NurseryStore` uses `HashStore` as its old generation |
| `src/book.hpp` | `apply_message`, `run_book` and `run_book_batched` |
| `tools/ref_order.cpp`, `tools/order_age.cpp` | the feed measurements |
| `tools/book_bench.cpp` | throughput and latency benchmarks for every store |
| `tools/run_all.sh` | reruns every measurement |

## Building

Requirements: GCC 16 (`g++-16`, the decoders use C++26 reflection), Boost 1.81 or newer, and `ankerl::unordered_dense` (both headers, `unordered_dense.h` and `stl.h`, in `third_party/ankerl/`).

```zsh
brew install gcc boost
mkdir -p third_party/ankerl
curl -L -o third_party/ankerl/unordered_dense.h https://raw.githubusercontent.com/martinus/unordered_dense/main/include/ankerl/unordered_dense.h
curl -L -o third_party/ankerl/stl.h https://raw.githubusercontent.com/martinus/unordered_dense/main/include/ankerl/stl.h

FLAGS="-std=c++26 -freflection -O2 -Wall -Wextra -I src -I third_party -I /opt/homebrew/include"
for t in ref_order order_age book nursery; do g++-16 $FLAGS tests/test_$t.cpp -o test_$t && ./test_$t; done
for t in ref_order order_age book_bench; do g++-16 $FLAGS tools/$t.cpp -o $t; done
```

## Reproducing

The data is NASDAQ's public historical TotalView-ITCH 5.0 file for BX, `20190130.BX_ITCH_50.gz`. The copy used here was damaged near its end, so the readable part was decompressed and cut just before the first broken message:

```zsh
gzip -dc 20190130.BX_ITCH_50.gz > data/20190130.BX_ITCH_50      # stops with an error at the damaged part
head -c 2128817657 data/20190130.BX_ITCH_50 > data/bx_clean.itch
```

Then:

```zsh
./ref_order data/bx_clean.itch
./order_age data/bx_clean.itch
zsh tools/run_all.sh
```

`book_bench` usage:

```
./book_bench <file> <store> [W]            5 replays, median throughput
./book_bench <file> latency <store> [W]    1 replay, latency percentiles
<store>: std | Boost | Dense | nursery | nursery_flat   (W only for the nursery stores, a power of two)
```

## Limitations

- One trading day of one market (BX), and only up to about 15:30, because of the damaged download.
- One machine. Cache sizes decide the best window, so another CPU may prefer another W.
- The replay runs back to back from memory. It does not include network input, idle gaps between messages, or queueing during bursts; latency is measured in batches of 1,024 messages, not per message.
- The four-stream property of reference numbers is measured on one day of one market and is not documented by NASDAQ.
- The skip of the old-generation lookup helps only while new references arrive in increasing order within their stream; any other input stays correct but loses that saving.

## Write-up

[`paper/gen_book.pdf`](paper/gen_book.pdf) describes the feed measurements, the store design with pseudocode and a proof that every live order younger than the window is found in the nursery, the test strategy, and all results. The LaTeX source is `paper/gen_book.tex`.

## Author

Nikhil Acharya, National Institute of Technology Hamirpur. GitHub: [@Maliketh123](https://github.com/Maliketh123). Issues and pull requests are welcome.

## License

MIT, see [LICENSE](LICENSE). `third_party/ankerl/` is `ankerl::unordered_dense` by Martin Leitner-Ankerl, also MIT-licensed; its licence text is in the header files.
