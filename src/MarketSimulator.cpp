#include "MarketSimulator.h"
#include "Logger.h"

#include <sstream>
#include <algorithm>
#include <cmath>

namespace Engine {

MarketSimulator::MarketSimulator(MatchingEngine& engine, Config cfg)
    : engine_(engine)
    , cfg_(std::move(cfg))
    , rng_(std::random_device{}())
    , normalDist_(0.0, 1.0)
    , uniformDist_(0.0, 1.0)
{
    lastPrice_.store(cfg_.initialPrice);

    if (!engine_.hasSymbol(cfg_.symbol)) {
        engine_.addSymbol(cfg_.symbol);
    }
}

MarketSimulator::~MarketSimulator() {
    stop();
}

void MarketSimulator::start() {
    if (running_.load()) return;
    running_.store(true);
    simThread_ = std::thread(&MarketSimulator::runLoop, this);
    LOG_INFO("MarketSimulator started for " + cfg_.symbol);
}

void MarketSimulator::stop() {
    if (!running_.load()) return;
    running_.store(false);
    if (simThread_.joinable()) simThread_.join();
    LOG_INFO("MarketSimulator stopped for " + cfg_.symbol);
}

void MarketSimulator::runLoop() {
    while (running_.load()) {
        Price ref = lastPrice_.load();
        Price next = nextPrice(ref);
        lastPrice_.store(next);

        randomCancels();
        injectOrders(next);

        uint64_t step = stepCount_.fetch_add(1) + 1;
        if (stepCallback_) stepCallback_(step, next);

        std::this_thread::sleep_for(cfg_.stepInterval);
    }
}

Price MarketSimulator::nextPrice(Price current) {
    double shock    = normalDist_(rng_) * cfg_.volatility * current;
    double revert   = cfg_.meanReversion * (cfg_.initialPrice - current);
    Price  raw      = current + shock + revert;
    // Snap to tick grid.
    Price  snapped  = std::round(raw / cfg_.tickSize) * cfg_.tickSize;
    return std::max(snapped, cfg_.tickSize);  // price cannot go below one tick
}

Quantity MarketSimulator::randomQty() {
    std::uniform_int_distribution<Quantity> dist(cfg_.minOrderQty, cfg_.maxOrderQty);
    return dist(rng_);
}

OrderType MarketSimulator::randomOrderType() {
    return (uniformDist_(rng_) < cfg_.marketOrderProb)
           ? OrderType::MARKET
           : OrderType::LIMIT;
}

void MarketSimulator::injectOrders(Price refPrice) {
    for (int i = 0; i < cfg_.ordersPerStep; ++i) {
        Side      side = (uniformDist_(rng_) < 0.5) ? Side::BUY : Side::SELL;
        OrderType type = randomOrderType();
        Quantity  qty  = randomQty();
        Price     px   = refPrice;

        if (type == OrderType::LIMIT) {
            // Spread bids below and asks above the reference price,
            // with a random offset of 1-5 ticks.
            double tickOffset = std::uniform_int_distribution<int>(1, 5)(rng_);
            if (side == Side::BUY) {
                px = refPrice - tickOffset * cfg_.tickSize;
            } else {
                px = refPrice + tickOffset * cfg_.tickSize;
            }
            px = std::round(px / cfg_.tickSize) * cfg_.tickSize;
            px = std::max(px, cfg_.tickSize);
        }

        auto trades = engine_.submitOrder(cfg_.symbol, side, type, px, qty);

        if (type == OrderType::LIMIT && trades.empty()) {
            // The order rested; track its ID for potential cancellation.
            // We infer the last assigned ID from the engine counter.
            // In a real system this would be returned explicitly.
            activeOrderIds_.push_back(engine_.totalOrdersSubmitted());
        }
    }
}

void MarketSimulator::randomCancels() {
    if (activeOrderIds_.empty()) return;

    std::vector<OrderId> remaining;
    for (OrderId id : activeOrderIds_) {
        if (uniformDist_(rng_) < cfg_.cancelProb) {
            engine_.cancelOrder(cfg_.symbol, id);
        } else {
            remaining.push_back(id);
        }
    }
    activeOrderIds_ = std::move(remaining);

    // Keep tracked list bounded to avoid unbounded memory growth.
    if (activeOrderIds_.size() > 5000) {
        activeOrderIds_.erase(activeOrderIds_.begin(),
                              activeOrderIds_.begin() + 2500);
    }
}

} // namespace Engine
