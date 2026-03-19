#include "MatchingEngine.h"
#include "Logger.h"

#include <sstream>
#include <stdexcept>

namespace Engine {

MatchingEngine::MatchingEngine() = default;

void MatchingEngine::addSymbol(const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (books_.count(symbol)) {
        LOG_WARN("Symbol already registered: " + symbol);
        return;
    }

    auto book = std::make_unique<OrderBook>(symbol);

    if (globalTradeCallback_) {
        book->onTrade(globalTradeCallback_);
    }
    if (globalOrderCallback_) {
        book->onOrderUpdate(globalOrderCallback_);
    }

    books_[symbol] = std::move(book);
    LOG_INFO("Symbol registered: " + symbol);
}

bool MatchingEngine::hasSymbol(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return books_.count(symbol) > 0;
}

std::vector<Trade> MatchingEngine::submitOrder(const std::string& symbol,
                                                Side side, OrderType type,
                                                Price price, Quantity qty) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = books_.find(symbol);
    if (it == books_.end()) {
        LOG_ERROR("Unknown symbol: " + symbol);
        return {};
    }

    OrderId id = nextOrderId_.fetch_add(1, std::memory_order_relaxed);
    Order o(id, symbol, side, type, price, qty);

    totalOrders_.fetch_add(1, std::memory_order_relaxed);

    auto trades = it->second->addOrder(std::move(o));

    totalTrades_.fetch_add(trades.size(), std::memory_order_relaxed);

    return trades;
}

bool MatchingEngine::cancelOrder(const std::string& symbol, OrderId id) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = books_.find(symbol);
    if (it == books_.end()) return false;

    return it->second->cancelOrder(id);
}

bool MatchingEngine::modifyOrder(const std::string& symbol, OrderId id,
                                  Price newPrice, Quantity newQty) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = books_.find(symbol);
    if (it == books_.end()) return false;

    return it->second->modifyOrder(id, newPrice, newQty);
}

const OrderBook* MatchingEngine::book(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = books_.find(symbol);
    return (it != books_.end()) ? it->second.get() : nullptr;
}

void MatchingEngine::onTrade(TradeCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    globalTradeCallback_ = cb;
    for (auto& [sym, book] : books_) {
        book->onTrade(cb);
    }
}

void MatchingEngine::onOrderUpdate(OrderCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    globalOrderCallback_ = cb;
    for (auto& [sym, book] : books_) {
        book->onOrderUpdate(cb);
    }
}

} // namespace Engine
