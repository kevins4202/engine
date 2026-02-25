# Order Book Matching Engine

A limit order book and matching engine written in C++20. Supports limit, market, IOC, and FOK order types with price-time priority matching, self-trade prevention, and a binary protocol over TCP.

## Building

Requires CMake 3.20+ and a C++20 compiler.

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Dependencies (GoogleTest, Google Benchmark, standalone ASIO) are fetched automatically via CMake FetchContent.

## Running

Start the exchange server:

```bash
./build/exchange [port]
```

Default port is 9000. The server logs all order activity and trades to stdout.

Connect with the interactive client:

```bash
./build/client [host] [port] [client_id]
```

Client commands:

```
buy  <price> <qty> [limit|market|ioc|fok]
sell <price> <qty> [limit|market|ioc|fok]
cancel <order_id>
read
quit
```

Run a load test:

```bash
./build/load_generator [host] [port] [num_orders] [client_id]
```

## Tests

Build and run with sanitizers (ASan + UBSan enabled automatically in Debug):

```bash
cmake -B build/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --target tests
ctest --test-dir build/debug --output-on-failure
```

111 tests across 7 files, organized bottom-up by layer:

| File | What it covers |
|------|----------------|
| `test_types.cpp` | `Price`, `Quantity`, `OrderId` — arithmetic, comparisons, fixed-point round-trips |
| `test_price_level.cpp` | FIFO ordering, `total_quantity` bookkeeping, mid-queue removal |
| `test_order_book.cpp` | Bid/ask ordering, cancel, `order_locations` index correctness |
| `test_matching.cpp` | All order types, price-time priority, STP, status codes |
| `test_protocol.cpp` | Encoder/decoder round-trips, message sizes, decoder edge cases |
| `test_request_queue.cpp` | Thread-safe push/pop, blocking pop, shutdown, multi-producer |
| `test_integration.cpp` | Multi-step scenarios: book sweeps, partial fill then cancel, STP across clients, FOK boundaries |

## Benchmarks

```bash
./build/bench_orderbook
./build/bench_matching
```

## Project Structure

```
src/
  core/           Types, Order, Trade
  orderbook/      PriceLevel, OrderBook, MatchingEngine
  protocol/       Binary message format, encoder, decoder
  gateway/        TCP server, session management, thread-safe queue
  main.cpp        Exchange server entry point

test/             Unit, integration, and protocol tests
bench/            Google Benchmark microbenchmarks
tools/
  client/         Interactive CLI client
  load_generator/ Synthetic order flow generator
```

## Design

- **Single-threaded matching.** The matching engine runs on one thread with no locks in the hot path. Network I/O runs on a separate thread. A mutex-protected queue connects them.
- **Price-time priority.** Orders are matched best price first, FIFO within each price level. Bids are stored in a `std::map` sorted descending, asks sorted ascending.
- **O(1) cancel.** An `unordered_map` from order ID to price/side allows direct lookup without scanning the book.
- **Fixed-point prices.** Prices are stored as `int64_t` with 8 decimal places to avoid floating-point comparison issues.
- **Strong types.** `Price`, `Quantity`, `OrderId`, and `ClientId` are distinct types that prevent accidental misuse.
- **Self-trade prevention.** Cancel-resting mode: if an incoming order would match against the same client's resting order, the resting order is cancelled instead.
- **Fixed-size binary protocol.** All messages have a known size determined by the 8-byte header. No external serialization dependencies.

## Order Types

| Type | Behavior |
|------|----------|
| LIMIT | Matches against the book, remainder rests at the specified price |
| MARKET | Matches at any available price, remainder is cancelled |
| IOC | Matches what it can immediately, remainder is cancelled |
| FOK | Fills entirely or is rejected. Does not modify the book on rejection |
