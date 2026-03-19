#include "StatsTracker.h"

namespace Engine {

StatsTracker::StatsTracker(size_t rollingWindow)
    : windowSize_(rollingWindow)
    , high_(0.0)
    , low_(std::numeric_limits<Price>::max())
    , totalVolume_(0)
    , vwapNumerator_(0.0)
{}

void StatsTracker::recordTrade(const Trade& t) {
    std::lock_guard<std::mutex> lock(mutex_);

    allTrades_.push_back(t);
    recentTrades_.push_back(t);
    if (recentTrades_.size() > windowSize_) recentTrades_.pop_front();

    if (t.price > high_) high_ = t.price;
    if (t.price < low_)  low_  = t.price;

    totalVolume_   += t.quantity;
    vwapNumerator_ += t.price * static_cast<double>(t.quantity);
}

std::optional<Price> StatsTracker::openPrice() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (allTrades_.empty()) return std::nullopt;
    return allTrades_.front().price;
}

std::optional<Price> StatsTracker::closePrice() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (allTrades_.empty()) return std::nullopt;
    return allTrades_.back().price;
}

Price StatsTracker::highPrice() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return high_;
}

Price StatsTracker::lowPrice() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return (low_ == std::numeric_limits<Price>::max()) ? 0.0 : low_;
}

uint64_t StatsTracker::totalVolume() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return totalVolume_;
}

uint64_t StatsTracker::tradeCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return allTrades_.size();
}

double StatsTracker::vwap() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (totalVolume_ == 0) return 0.0;
    return vwapNumerator_ / static_cast<double>(totalVolume_);
}

double StatsTracker::rollingVol() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (recentTrades_.size() < 2) return 0.0;

    // Compute log returns.
    std::vector<double> logReturns;
    logReturns.reserve(recentTrades_.size() - 1);

    auto it  = recentTrades_.begin();
    auto prev = it->price;
    ++it;
    for (; it != recentTrades_.end(); ++it) {
        if (prev > 0.0 && it->price > 0.0) {
            logReturns.push_back(std::log(it->price / prev));
        }
        prev = it->price;
    }

    if (logReturns.empty()) return 0.0;

    double mean = std::accumulate(logReturns.begin(), logReturns.end(), 0.0)
                  / logReturns.size();

    double variance = 0.0;
    for (double r : logReturns) {
        variance += (r - mean) * (r - mean);
    }
    variance /= logReturns.size();

    // Annualise: assume ~252 trading days, ~6.5 hours/day, steps at 50ms
    // => ~252 * 6.5 * 3600 / 0.05 steps/year
    double stepsPerYear = 252.0 * 6.5 * 3600.0 / 0.05;
    return std::sqrt(variance * stepsPerYear);
}

double StatsTracker::rollingAvgSpread() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (recentSpreads_.empty()) return 0.0;
    return std::accumulate(recentSpreads_.begin(), recentSpreads_.end(), 0.0)
           / recentSpreads_.size();
}

void StatsTracker::recordSpread(double spread) {
    std::lock_guard<std::mutex> lock(mutex_);
    recentSpreads_.push_back(spread);
    if (recentSpreads_.size() > windowSize_) recentSpreads_.pop_front();
}

void StatsTracker::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    allTrades_.clear();
    recentTrades_.clear();
    recentSpreads_.clear();
    high_          = 0.0;
    low_           = std::numeric_limits<Price>::max();
    totalVolume_   = 0;
    vwapNumerator_ = 0.0;
}

} // namespace Engine
