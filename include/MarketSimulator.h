#pragma once

#include "MatchingEngine.h"

#include <string>
#include <random>
#include <functional>
#include <thread>
#include <atomic>
#include <chrono>

namespace Engine {

// Simulates realistic order flow using a mean-reverting random walk
// for price discovery and configurable order arrival rates.
class MarketSimulator {
public:
    struct Config {
        std::string symbol;
        Price       initialPrice    = 100.0;
        Price       tickSize        = 0.01;
        double      volatility      = 0.002;   // per-step std dev as fraction of price
        double      meanReversion   = 0.05;    // strength of pull toward initial price
        Quantity    minOrderQty     = 1;
        Quantity    maxOrderQty     = 100;
        double      marketOrderProb = 0.15;    // probability order is MARKET type
        double      cancelProb      = 0.10;    // probability a resting order is cancelled
        int         ordersPerStep   = 3;       // orders injected per simulation step
        std::chrono::milliseconds stepInterval{50};
    };

    explicit MarketSimulator(MatchingEngine& engine, Config cfg);
    ~MarketSimulator();

    void start();
    void stop();
    bool running() const { return running_.load(); }

    Price    lastPrice()    const { return lastPrice_.load(); }
    uint64_t stepCount()    const { return stepCount_.load();  }

    void onStep(std::function<void(uint64_t step, Price price)> cb) {
        stepCallback_ = std::move(cb);
    }

private:
    MatchingEngine& engine_;
    Config          cfg_;

    std::mt19937                          rng_;
    std::normal_distribution<double>      normalDist_;
    std::uniform_real_distribution<double> uniformDist_;

    std::atomic<bool>     running_{false};
    std::atomic<Price>    lastPrice_;
    std::atomic<uint64_t> stepCount_{0};
    std::thread           simThread_;

    std::vector<OrderId>  activeOrderIds_;
    std::function<void(uint64_t, Price)> stepCallback_;

    void runLoop();
    void injectOrders(Price refPrice);
    void randomCancels();
    Price nextPrice(Price current);
    Quantity randomQty();
    OrderType randomOrderType();
};

} // namespace Engine
