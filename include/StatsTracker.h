#pragma once

#include "Trade.h"
#include <vector>
#include <deque>
#include <numeric>
#include <cmath>
#include <mutex>
#include <optional>

namespace Engine {

// Computes rolling and session-level market statistics from trade feed.
class StatsTracker {
public:
    explicit StatsTracker(size_t rollingWindow = 100);

    void recordTrade(const Trade& t);

    // Session stats
    std::optional<Price> openPrice()  const;
    std::optional<Price> closePrice() const;
    Price                highPrice()  const;
    Price                lowPrice()   const;
    uint64_t             totalVolume()const;
    uint64_t             tradeCount() const;
    double               vwap()       const;  // Volume-Weighted Average Price

    // Rolling window stats
    double rollingVol()      const;  // Annualised volatility estimate
    double rollingAvgSpread()const;

    void recordSpread(double spread);
    void reset();

private:
    mutable std::mutex mutex_;

    size_t             windowSize_;
    std::deque<Trade>  recentTrades_;
    std::vector<Trade> allTrades_;
    std::deque<double> recentSpreads_;

    Price    high_         = 0.0;
    Price    low_          = std::numeric_limits<Price>::max();
    uint64_t totalVolume_  = 0;
    double   vwapNumerator_= 0.0;
};

} // namespace Engine
