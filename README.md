# Order Book + Trading Simulation Engine

A high-performance, limit order book and continuous trading simulation engine implemented in modern C++17. The system models the core infrastructure of an electronic exchange: order ingestion, price-time priority matching, multi-order-type execution, and real-time market statistics — all driven by a configurable stochastic market simulator.

---

## Overview

This project implements the foundational components of an exchange matching engine from first principles. It is designed for correctness, low-latency operation, and extensibility, and serves as a reference implementation for understanding how modern electronic markets process and match orders at the microstructure level.

The engine supports four order types across a price-time priority matching model, maintains a full two-sided limit order book per symbol, and emits structured trade and order-update events via a callback interface. A mean-reverting random walk simulator continuously injects synthetic order flow to drive price discovery and populate the book with realistic depth.

---

## Architecture

```
orderbook-engine/
├── include/
│   ├── Order.h             # Order, Side, OrderType, OrderStatus definitions
│   ├── Trade.h             # Trade execution record
│   ├── OrderBook.h         # Single-symbol price-level book and matching interface
│   ├── MatchingEngine.h    # Multi-symbol order router and ID sequencer
│   ├── MarketSimulator.h   # Stochastic order flow generator
│   ├── StatsTracker.h      # Rolling and session-level market statistics
│   └── Logger.h            # Thread-safe leveled logger
├── src/
│   ├── OrderBook.cpp       # Matching logic implementation
│   ├── MatchingEngine.cpp  # Engine coordination layer
│   ├── MarketSimulator.cpp # Random walk price model and order injection
│   ├── StatsTracker.cpp    # VWAP, volatility, spread computation
│   ├── Logger.cpp          # Logger implementation
│   └── main.cpp            # Simulation entry point with live console renderer
├── tests/
│   └── tests.cpp           # Catch2 unit test suite
├── scripts/
│   └── build.sh            # Convenience build script
└── CMakeLists.txt
```

### Component Breakdown

**`OrderBook`**
The central data structure. Maintains bids in a descending `std::map` and asks in an ascending `std::map`, each keyed by price. Within each price level, orders are held in a `std::list` to preserve arrival order (FIFO). Matching iterates the opposite side from the best price inward, consuming resting liquidity until the incoming order is filled or no further crossing prices exist. A `std::unordered_map<OrderId, Order>` serves as the canonical order store; price-level lists hold raw pointers into this store.

**`MatchingEngine`**
Routes incoming order submissions to the appropriate `OrderBook` by symbol. Manages a monotonically increasing atomic order ID sequence. Forwards global trade and order-update callbacks to all registered books. All public methods are mutex-protected to allow concurrent submission from multiple threads.

**`MarketSimulator`**
Runs a dedicated simulation thread that advances a mean-reverting Ornstein–Uhlenbeck-style price process on each step. At each step it injects a configurable number of synthetic orders, randomising side, order type, quantity, and price offset from the reference price. It also probabilistically cancels previously placed resting orders to model realistic order book churn.

**`StatsTracker`**
Consumes the trade feed and maintains session-level aggregates (open, high, low, close, total volume, VWAP) alongside a rolling window of recent trades from which it computes a log-return-based annualised volatility estimate.

---

## Order Types Supported

| Type | Behaviour |
|------|-----------|
| `LIMIT` | Rests on the book at the specified price if not immediately matchable; fills at the resting price of the passive order. |
| `MARKET` | Executes immediately against the best available opposite-side liquidity. Any unfilled remainder is cancelled. |
| `IOC` (Immediate Or Cancel) | Fills as much as possible immediately at the specified limit price or better; cancels any unfilled remainder. |
| `FOK` (Fill Or Kill) | Requires the entire order quantity to be fillable immediately; cancelled in full if the condition cannot be met. |

---

## Matching Algorithm

The engine applies **price-time priority** (also referred to as FIFO matching):

1. Incoming orders are matched against the best available price on the opposite side.
2. At each price level, resting orders are consumed in strict arrival order (first-in, first-out).
3. A trade is generated for each partial or full fill, recording the aggressor and passive order IDs, execution price, and filled quantity.
4. The execution price is always the **resting order's price** (passive pricing convention).
5. Cancelled or fully filled orders are removed from the price level immediately. Empty price levels are pruned from the book.

---

## Requirements

| Dependency | Version | Notes |
|------------|---------|-------|
| C++ compiler | GCC 10+ / Clang 12+ | C++17 required |
| CMake | 3.16+ | Build system |
| Catch2 | v3.x | Optional — unit tests only |
| POSIX threads | Any | `std::thread` backend |

Catch2 is automatically fetched via CMake `FetchContent` when tests are enabled. No manual installation is required.

---

## Building

### Quick Start

```bash
git clone https://github.com/YOUR_USERNAME/orderbook-engine.git
cd orderbook-engine
./scripts/build.sh
./build/orderbook_sim
```

### Manual CMake Build

```bash
mkdir build && cd build

# Release build (default)
cmake -DCMAKE_BUILD_TYPE=Release ..
cmake --build . --parallel

# Run the simulation
./orderbook_sim
```

### Debug Build with Sanitizers

```bash
./scripts/build.sh --debug
# Address and UB sanitizers are enabled automatically in Debug mode.
```

### Build with Unit Tests

```bash
./scripts/build.sh --tests
# Catch2 is fetched automatically if not found on the system.
# Tests run via CTest after compilation.
```

### Clean Build

```bash
./scripts/build.sh --clean
```

---

## Running

```bash
./build/orderbook_sim
```

The simulation renders a live terminal display showing:

- **Order Book Depth** — top 8 bid and ask price levels with quantity and order count, colour-coded by side.
- **Mid Price and Spread** — computed from the current best bid and ask.
- **Session Statistics** — open, last, high, low, VWAP, total volume, trade count, annualised volatility, and average spread.

Press `Ctrl+C` to terminate cleanly.

**Default simulation parameters (configurable in `main.cpp`):**

| Parameter | Value |
|-----------|-------|
| Symbol | `XBTUSDT` |
| Initial price | `65,000.00` |
| Tick size | `0.50` |
| Volatility (per step) | `0.08%` |
| Mean reversion strength | `0.03` |
| Orders per step | `4` |
| Market order probability | `20%` |
| Cancel probability | `12%` |
| Step interval | `80ms` |

---

## Extending the Engine

### Adding a New Symbol

```cpp
engine.addSymbol("ETHUSDT");
engine.submitOrder("ETHUSDT", Side::BUY, OrderType::LIMIT, 3200.0, 10);
```

### Subscribing to Trade Events

```cpp
engine.onTrade([](const Engine::Trade& t) {
    std::cout << "Trade: " << t.quantity << " @ " << t.price << "\n";
});
```

### Subscribing to Order Updates

```cpp
engine.onOrderUpdate([](const Engine::Order& o) {
    // Inspect o.status, o.filledQty, etc.
});
```

### Running Multiple Simulators

```cpp
Engine::MarketSimulator::Config cfgA, cfgB;
cfgA.symbol = "AAPL";  cfgA.initialPrice = 185.0;
cfgB.symbol = "TSLA";  cfgB.initialPrice = 260.0;

Engine::MarketSimulator simA(engine, cfgA);
Engine::MarketSimulator simB(engine, cfgB);

simA.start();
simB.start();
```

---

## Unit Tests

The test suite uses [Catch2 v3](https://github.com/catchorg/Catch2) and covers:

- Limit order insertion without crossing
- Full and partial fills on crossing limit orders
- Market order sweep across multiple price levels
- FOK cancellation on insufficient liquidity
- IOC partial fill and cancellation of remainder
- Cancel and re-cancellation behaviour
- Price-time priority (FIFO fill ordering)
- Best bid, best ask, and mid-price computation
- Multi-symbol engine routing and trade callbacks
- VWAP and session statistics correctness

```bash
./scripts/build.sh --tests
```

---

## Performance Notes

- The matching loop iterates price levels via `std::map` iterators, which are O(log N) per level access and O(1) for sequential traversal — appropriate for typical book depths.
- Order storage uses `std::unordered_map` for O(1) average-case lookup by ID.
- All book mutations are guarded by a per-book `std::mutex`. For ultra-low-latency use cases, this can be replaced with a lock-free structure or a single-threaded disruptor-style architecture.
- The simulator injects orders from a dedicated thread; the engine is safe for concurrent submission from multiple threads.

---

## License

MIT License. See [LICENSE](LICENSE) for full terms.
