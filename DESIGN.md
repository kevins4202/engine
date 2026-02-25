# Design Choices, Tradeoffs & Future Directions

## Core Data Structures

### `std::map` for price levels, not `unordered_map`
Bids and asks are stored in `std::map<Price, PriceLevel>` with custom comparators
(`std::greater` for bids, `std::less` for asks). This gives O(log n) insert/erase
but crucially supports ordered iteration — matching sweeps from the best price inward,
which requires traversing levels in sorted order. A hash map would give O(1) lookup
by exact price but cannot do this sweep efficiently.

Tradeoff: O(log n) per insert/erase vs O(1). Acceptable because the number of distinct
price levels in a real book is small (hundreds, not millions), so log n is effectively
constant in practice.

### `deque<Order>` inside `PriceLevel` for time priority
Orders at the same price are served FIFO — whoever arrived first gets filled first
(price-time priority). A deque supports O(1) push_back (new orders) and O(1) pop_front
(filling the front of queue). Cancel uses `std::find_if` which is O(n) within a level,
but cancels at the middle of a long queue are uncommon in practice.

Tradeoff: cancel within a level is O(n). Alternative would be a linked list or
intrusive list for O(1) remove, at the cost of more complex memory management.

### `order_locations_` as a parallel O(1) cancel index
An `unordered_map<OrderId, OrderLocation>` maps every resting order ID to its
`{price, side}`. This lets cancel jump directly to the right price level without
scanning the whole book. Without it, cancel would require iterating all price levels
on one side — O(levels × orders per level).

Tradeoff: every add/cancel/fill must update this map, adding a small constant overhead
to the hot path. The cost is worth it since cancels are frequent in real markets.

### Cached `total_quantity_` in `PriceLevel`
Each price level maintains a running sum of remaining quantity, updated on every fill
and remove. This makes the FOK depth check O(levels swept) instead of
O(levels × orders per level).

Tradeoff: adds bookkeeping to every operation. Only strictly necessary for FOK orders,
which are rare. A simpler design could drop this and compute on demand.

---

## Matching Engine Design

### Single-threaded matching, no locks on the engine
The matching engine is never touched by the io_thread — all network I/O is decoupled
through the `RequestQueue`. This means the engine has zero synchronization overhead.
The queue is the only shared state between threads, and it has its own mutex.

Tradeoff: only one order can be processed at a time. Multi-threaded matching (e.g.
per-symbol engines running in parallel) would require careful design to avoid races
on the book state. For a single-symbol engine this is the right tradeoff.

### Two-thread architecture (io_thread + main thread)
Network I/O is slow and unpredictable. Decoupling it from matching means the engine
never stalls waiting for a client. The io_thread handles all ASIO callbacks; the main
thread just pops from a queue and processes.

Tradeoff: introduces a queue and context switches. For latency-critical systems,
a different design (busy-polling on the socket, kernel bypass with DPDK/RDMA) would
be faster but far more complex.

### Polling loop with `try_pop` + 100µs sleep
The main thread polls the queue with a non-blocking `try_pop` and sleeps 100µs when
empty. Simple and correct, but the sleep introduces up to 100µs of artificial latency
on every order when the queue is empty.

Tradeoff: a blocking `pop` (condition variable) would eliminate this latency but makes
the shutdown sequence more complex. A busy-spin (no sleep) would minimize latency but
burns a full CPU core. The 100µs sleep is a pragmatic middle ground for a non-HFT system.

### Market orders never rest
Market orders match immediately or cancel — they never sit on the book. Resting a
market order would require assigning it a price (there is none), and any later arrival
could fill it at an arbitrary price the submitter didn't intend.

### Self-trade prevention cancels the resting order
When an incoming order would match against a resting order from the same client, the
resting order is silently cancelled and skipped. The incoming order continues matching
against other participants. Alternative approaches include cancelling the incoming order
instead, or cancelling both. Cancelling the resting order was chosen because it is the
most permissive — the client still gets filled if other liquidity exists.

Tradeoff: the current STP interacts incorrectly with FOK. The FOK depth pre-check
counts resting quantity including the client's own orders, which will be skipped during
actual matching. A FOK could pass the pre-check but fail to fill completely.

---

## Protocol & Wire Format

### Binary fixed-size messages, not text/JSON
Each message type has a fixed byte layout with a common header (type, length, sequence
number). Encoding and decoding is a memcpy — no parsing, no allocation.

Tradeoff: not human-readable (need tooling to inspect traffic). But text formats like
FIX or JSON are 10-100x larger and require parsing, which adds latency and CPU cost.

### Separate `protocol::` namespace from `engine::`
The wire format and the matching logic are independent concerns. A `DecodedNewOrder`
is not the same as an `Order` — it may carry fields the engine doesn't need (sequence
numbers, client_order_id), and the engine may have internal state the protocol doesn't
expose. Keeping them separate means either can change without touching the other.

### Session IDs for routing responses
Each TCP connection is assigned a monotonically increasing `session_id`. The
`RequestQueue` carries this ID with every inbound message, so the matching loop can
call `gateway.send_to(session_id, ...)` to route the response to the right client.
This decouples the engine from any knowledge of sockets.

### Fixed-point price with 8 decimal places
`Price` stores an `int64_t` raw value where 1 unit = 1e-8 of the base currency
(100,000,000 units = $1.00). Floating-point prices are dangerous in financial systems
because `0.1 + 0.2 != 0.3`. Fixed-point arithmetic is exact.

Tradeoff: requires discipline when converting to/from doubles for display. Overflow is
possible for very large prices × quantities, though not an issue at the scales here.

### Strong typedefs for `Price`, `Quantity`, `OrderId`, `ClientId`
These are distinct classes rather than raw `int64_t`/`uint64_t` aliases. The compiler
prevents passing a `Quantity` where a `Price` is expected, catching whole categories
of bugs at compile time.

---

## Testing Strategy

### Unit tests at every layer
Tests are layered bottom-up: types → price level → order book → matching engine →
protocol → request queue → integration. Each layer tests only its own logic using the
layer below as a black box. This makes failures easy to localize.

### Integration tests for realistic scenarios
The integration tests simulate multi-step sequences that cross component boundaries:
build a book then sweep it, STP across multiple clients, partial fill then cancel,
FOK with exact vs insufficient liquidity. These catch bugs that unit tests miss because
they only become visible when components interact.

### Sanitizers on the test binary
The test binary compiles with `-fsanitize=address,undefined` in Debug mode. Any memory
error or undefined behavior in the test suite produces an immediate, precise error
rather than silent corruption or a crash elsewhere.

---

## Future Directions

### Eliminate the 100µs polling sleep
Replace `try_pop` + sleep with a blocking `pop` on a condition variable, or use a
busy-spin with `std::atomic` for sub-microsecond latency. The sleep is the dominant
source of artificial latency in the current system.

### Thread Sanitizer in CI
Add a separate CI job that builds the tests with `-fsanitize=thread` and runs them.
TSan would catch any races in the `RequestQueue` handoff between threads. It can't run
alongside ASan, so it needs its own build.

### Multi-symbol support
The current engine handles one symbol. A real exchange runs thousands. The natural
extension is `std::unordered_map<Symbol, MatchingEngine>` in the gateway, with symbol
included in the wire protocol. Each symbol's engine is independent and could run on its
own thread.

### Market data feed
Currently only the order submitter receives execution reports. A real exchange
broadcasts trades to all participants (and to market data subscribers). This requires a
separate outbound multicast channel — UDP is standard for market data because it's
lower overhead than TCP and delivery guarantees are handled by the receiver.

### Persistent order book / crash recovery
All state is in memory. A crash loses the entire book. Recovery would require a
write-ahead log: every order add/cancel/fill is written to disk before being applied,
so the book can be replayed on restart.

### Fix the FOK + STP interaction
The `available_ask_quantity` pre-check counts resting quantity from the same client,
which will be skipped during matching. A correct FOK pre-check must exclude the
client's own orders from the depth calculation.

### Replace binary protocol with FIX or ITCH/OUCH
FIX (Financial Information eXchange) is the industry standard protocol for order entry.
ITCH/OUCH are NASDAQ's protocols — binary, low-latency, widely supported. Using a
standard protocol means clients can connect with off-the-shelf software.

### Order book snapshots and replay
Clients that connect mid-session have no view of the current book state. A snapshot
mechanism would send the full book state on connect, followed by incremental updates
(adds, cancels, fills) as a stream.

### Additional order types
- **Stop orders**: rest invisibly until a trigger price is reached, then enter the book
- **Iceberg orders**: show only a slice of the full quantity; replenish when the visible
  portion fills
- **Pegged orders**: price tracks the best bid/ask automatically

### Kernel bypass networking
For HFT-grade latency, replace ASIO TCP with kernel bypass (DPDK, RDMA, or Solarflare
OpenOnload). This eliminates kernel syscalls from the I/O path, reducing per-message
latency from ~10µs to ~1µs. The tradeoff is significant hardware and operational
complexity.
