#include "OrderBook.h"
#include "Logger.h"

#include <stdexcept>
#include <sstream>
#include <cassert>

namespace Engine {

OrderBook::OrderBook(const std::string& symbol)
    : symbol_(symbol)
{}

OrderBook::~OrderBook() = default;

// ---------------------------------------------------------------------------
// Public Interface
// ---------------------------------------------------------------------------

std::vector<Trade> OrderBook::addOrder(Order order) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<Trade> trades;

    switch (order.type) {
        case OrderType::LIMIT:  trades = matchLimit(order);  break;
        case OrderType::MARKET: trades = matchMarket(order); break;
        case OrderType::IOC:    trades = matchIOC(order);    break;
        case OrderType::FOK:    trades = matchFOK(order);    break;
    }

    return trades;
}

bool OrderBook::cancelOrder(OrderId id) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = orders_.find(id);
    if (it == orders_.end()) return false;

    Order& o = it->second;
    if (!o.isActive()) return false;

    removeFromBook(o);
    o.status = OrderStatus::CANCELLED;
    if (orderCallback_) orderCallback_(o);

    orders_.erase(it);
    return true;
}

bool OrderBook::modifyOrder(OrderId id, Price newPrice, Quantity newQty) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = orders_.find(id);
    if (it == orders_.end()) return false;

    Order& o = it->second;
    if (!o.isActive()) return false;

    // Cancel-and-replace: remove from book, update fields, reinsert.
    removeFromBook(o);
    o.price    = newPrice;
    o.quantity = newQty;
    o.filledQty = 0;  // reset fill on modify (exchange convention)
    o.timestamp = std::chrono::steady_clock::now();
    o.status   = OrderStatus::NEW;

    insertOrder(o);
    return true;
}

// ---------------------------------------------------------------------------
// Query
// ---------------------------------------------------------------------------

std::optional<Price> OrderBook::bestBid() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (bids_.empty()) return std::nullopt;
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::bestAsk() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (asks_.empty()) return std::nullopt;
    return asks_.begin()->first;
}

std::optional<Price> OrderBook::midPrice() const {
    auto bid = bestBid();
    auto ask = bestAsk();
    if (!bid || !ask) return std::nullopt;
    return (*bid + *ask) / 2.0;
}

double OrderBook::spread() const {
    auto bid = bestBid();
    auto ask = bestAsk();
    if (!bid || !ask) return 0.0;
    return *ask - *bid;
}

Quantity OrderBook::totalBidDepth() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Quantity total = 0;
    for (auto& [px, level] : bids_) total += level.totalQty;
    return total;
}

Quantity OrderBook::totalAskDepth() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Quantity total = 0;
    for (auto& [px, level] : asks_) total += level.totalQty;
    return total;
}

std::vector<OrderBook::DepthLevel> OrderBook::bidDepth(size_t levels) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<DepthLevel> out;
    for (auto& [px, level] : bids_) {
        if (out.size() >= levels) break;
        out.push_back({px, level.totalQty, level.orders.size()});
    }
    return out;
}

std::vector<OrderBook::DepthLevel> OrderBook::askDepth(size_t levels) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<DepthLevel> out;
    for (auto& [px, level] : asks_) {
        if (out.size() >= levels) break;
        out.push_back({px, level.totalQty, level.orders.size()});
    }
    return out;
}

// ---------------------------------------------------------------------------
// Matching Logic
// ---------------------------------------------------------------------------

std::vector<Trade> OrderBook::matchLimit(Order& incoming) {
    std::vector<Trade> trades;

    if (incoming.side == Side::BUY) {
        trades = executeMatch(incoming, asks_);
    } else {
        trades = executeMatch(incoming, bids_);
    }

    // If there is remaining quantity, rest the order on the book.
    if (incoming.remainingQty() > 0 && !incoming.isFilled()) {
        orders_[incoming.id] = incoming;
        insertOrder(orders_[incoming.id]);
        if (orderCallback_) orderCallback_(orders_[incoming.id]);
    }

    return trades;
}

std::vector<Trade> OrderBook::matchMarket(Order& incoming) {
    // Market order gets an extreme price to guarantee crossing.
    incoming.price = (incoming.side == Side::BUY)
                     ? std::numeric_limits<Price>::max()
                     : 0.0;

    std::vector<Trade> trades;
    if (incoming.side == Side::BUY) {
        trades = executeMatch(incoming, asks_);
    } else {
        trades = executeMatch(incoming, bids_);
    }

    // Any unfilled remainder is cancelled (no resting market orders).
    if (!incoming.isFilled()) {
        incoming.status = OrderStatus::CANCELLED;
    }
    orders_[incoming.id] = incoming;
    if (orderCallback_) orderCallback_(orders_[incoming.id]);

    return trades;
}

std::vector<Trade> OrderBook::matchIOC(Order& incoming) {
    // IOC fills what it can immediately, cancels the rest.
    std::vector<Trade> trades;
    if (incoming.side == Side::BUY) {
        trades = executeMatch(incoming, asks_);
    } else {
        trades = executeMatch(incoming, bids_);
    }

    if (!incoming.isFilled()) {
        incoming.status = OrderStatus::CANCELLED;
    }
    orders_[incoming.id] = incoming;
    if (orderCallback_) orderCallback_(orders_[incoming.id]);

    return trades;
}

std::vector<Trade> OrderBook::matchFOK(Order& incoming) {
    // FOK must be fully filled immediately or entirely cancelled.
    // First, check whether full fill is possible.
    Quantity available = 0;
    auto checkFill = [&](auto& oppSide) {
        for (auto& [px, level] : oppSide) {
            bool crosses = (incoming.side == Side::BUY)
                           ? (px <= incoming.price)
                           : (px >= incoming.price);
            if (!crosses) break;
            available += level.totalQty;
            if (available >= incoming.quantity) break;
        }
    };

    if (incoming.side == Side::BUY)  checkFill(asks_);
    else                              checkFill(bids_);

    if (available < incoming.quantity) {
        incoming.status = OrderStatus::CANCELLED;
        orders_[incoming.id] = incoming;
        if (orderCallback_) orderCallback_(orders_[incoming.id]);
        return {};
    }

    return matchIOC(incoming);  // Execute knowing full fill is guaranteed.
}

template<typename BookSide>
std::vector<Trade> OrderBook::executeMatch(Order& incoming, BookSide& oppSide) {
    std::vector<Trade> trades;

    auto levelIt = oppSide.begin();
    while (levelIt != oppSide.end() && incoming.remainingQty() > 0) {
        Price levelPrice = levelIt->first;

        // Check crossing condition.
        bool crosses = (incoming.side == Side::BUY)
                       ? (levelPrice <= incoming.price)
                       : (levelPrice >= incoming.price);

        if (!crosses) break;

        PriceLevel& level = levelIt->second;

        auto orderIt = level.orders.begin();
        while (orderIt != level.orders.end() && incoming.remainingQty() > 0) {
            Order* resting = *orderIt;
            Quantity fillQty = std::min(incoming.remainingQty(),
                                        resting->remainingQty());

            // Build trade record.
            Trade t = (incoming.side == Side::BUY)
                      ? makeTrade(incoming, *resting, levelPrice, fillQty)
                      : makeTrade(*resting, incoming, levelPrice, fillQty);

            trades.push_back(t);
            if (tradeCallback_) tradeCallback_(t);

            // Update fill quantities.
            incoming.filledQty += fillQty;
            resting->filledQty += fillQty;
            level.totalQty     -= fillQty;

            updateStatus(incoming);
            updateStatus(*resting);

            if (orderCallback_) orderCallback_(incoming);
            if (orderCallback_) orderCallback_(*resting);

            if (resting->isFilled()) {
                orders_.erase(resting->id);
                orderIt = level.orders.erase(orderIt);
            } else {
                ++orderIt;
            }
        }

        if (level.orders.empty()) {
            levelIt = oppSide.erase(levelIt);
        } else {
            ++levelIt;
        }
    }

    updateStatus(incoming);
    return trades;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

void OrderBook::insertOrder(Order& o) {
    if (o.side == Side::BUY) {
        auto it = bids_.find(o.price);
        if (it == bids_.end()) {
            bids_.emplace(o.price, PriceLevel(o.price));
            it = bids_.find(o.price);
        }
        it->second.add(&orders_[o.id]);
    } else {
        auto it = asks_.find(o.price);
        if (it == asks_.end()) {
            asks_.emplace(o.price, PriceLevel(o.price));
            it = asks_.find(o.price);
        }
        it->second.add(&orders_[o.id]);
    }
}

void OrderBook::removeFromBook(Order& o) {
    if (o.side == Side::BUY) {
        auto it = bids_.find(o.price);
        if (it != bids_.end()) {
            it->second.remove(&o);
            if (it->second.orders.empty()) bids_.erase(it);
        }
    } else {
        auto it = asks_.find(o.price);
        if (it != asks_.end()) {
            it->second.remove(&o);
            if (it->second.orders.empty()) asks_.erase(it);
        }
    }
}

void OrderBook::updateStatus(Order& o) {
    if (o.isFilled()) {
        o.status = OrderStatus::FILLED;
    } else if (o.filledQty > 0) {
        o.status = OrderStatus::PARTIALLY_FILLED;
    }
}

Trade OrderBook::makeTrade(Order& buy, Order& sell, Price px, Quantity qty) {
    return Trade(nextTradeId_++, symbol_, buy.id, sell.id, px, qty);
}

} // namespace Engine
