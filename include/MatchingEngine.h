#pragma once

#include "OrderBook.h"
#include "Trade.h"

#include <string>
#include <unordered_map>
#include <memory>
#include <vector>
#include <atomic>
#include <mutex>

namespace Engine {

class MatchingEngine {
public:
    MatchingEngine();
    ~MatchingEngine() = default;

    // Register a tradeable symbol.
    void addSymbol(const std::string& symbol);
    bool hasSymbol(const std::string& symbol) const;

    // Submit an order; returns all trades generated.
    std::vector<Trade> submitOrder(const std::string& symbol, Side side,
                                   OrderType type, Price price, Quantity qty);

    bool cancelOrder(const std::string& symbol, OrderId id);
    bool modifyOrder(const std::string& symbol, OrderId id,
                     Price newPrice, Quantity newQty);

    // Book access (read-only through const ref)
    const OrderBook* book(const std::string& symbol) const;

    // Global callbacks forwarded to all books
    void onTrade(TradeCallback cb);
    void onOrderUpdate(OrderCallback cb);

    // Statistics
    uint64_t totalOrdersSubmitted() const { return totalOrders_.load(); }
    uint64_t totalTradesExecuted()  const { return totalTrades_.load(); }

private:
    std::unordered_map<std::string, std::unique_ptr<OrderBook>> books_;
    mutable std::mutex                                           mutex_;

    std::atomic<OrderId>  nextOrderId_{1};
    std::atomic<uint64_t> totalOrders_{0};
    std::atomic<uint64_t> totalTrades_{0};

    TradeCallback  globalTradeCallback_;
    OrderCallback  globalOrderCallback_;
};

} // namespace Engine
