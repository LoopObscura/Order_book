#pragma once

#include "Order.h"
#include "Trade.h"

#include <map>
#include <unordered_map>
#include <list>
#include <vector>
#include <functional>
#include <optional>
#include <mutex>

namespace Engine {

// A PriceLevel holds all orders at a single price point,
// maintained in FIFO order for time-price priority matching.
struct PriceLevel {
    Price              price;
    std::list<Order*>  orders;
    Quantity           totalQty = 0;

    explicit PriceLevel(Price p) : price(p) {}

    void add(Order* o)    { orders.push_back(o);  totalQty += o->remainingQty(); }
    void remove(Order* o) { orders.remove(o);      totalQty -= o->remainingQty(); }
};

// Callbacks fired on significant book events.
using TradeCallback  = std::function<void(const Trade&)>;
using OrderCallback  = std::function<void(const Order&)>;

class OrderBook {
public:
    explicit OrderBook(const std::string& symbol);
    ~OrderBook();

    // Disable copy; the book owns raw order pointers.
    OrderBook(const OrderBook&)            = delete;
    OrderBook& operator=(const OrderBook&) = delete;

    // ---- Public Interface ----
    std::vector<Trade> addOrder(Order order);
    bool               cancelOrder(OrderId id);
    bool               modifyOrder(OrderId id, Price newPrice, Quantity newQty);

    // ---- Query ----
    std::optional<Price> bestBid()  const;
    std::optional<Price> bestAsk()  const;
    std::optional<Price> midPrice() const;
    double               spread()   const;

    Quantity totalBidDepth() const;
    Quantity totalAskDepth() const;

    // Returns up to `levels` price levels on each side.
    struct DepthLevel { Price price; Quantity qty; size_t orderCount; };
    std::vector<DepthLevel> bidDepth(size_t levels = 10) const;
    std::vector<DepthLevel> askDepth(size_t levels = 10) const;

    // ---- Callbacks ----
    void onTrade(TradeCallback cb)  { tradeCallback_  = std::move(cb); }
    void onOrderUpdate(OrderCallback cb) { orderCallback_ = std::move(cb); }

    const std::string& symbol() const { return symbol_; }
    size_t orderCount()         const { return orders_.size(); }

private:
    // Bids: descending by price (highest first).
    using BidMap = std::map<Price, PriceLevel, std::greater<Price>>;
    // Asks: ascending by price (lowest first).
    using AskMap = std::map<Price, PriceLevel, std::less<Price>>;

    std::string  symbol_;
    BidMap       bids_;
    AskMap       asks_;

    std::unordered_map<OrderId, Order> orders_;  // Order storage
    mutable std::mutex                 mutex_;

    TradeId      nextTradeId_ = 1;

    TradeCallback  tradeCallback_;
    OrderCallback  orderCallback_;

    // ---- Internal Matching ----
    std::vector<Trade> matchLimit (Order& incoming);
    std::vector<Trade> matchMarket(Order& incoming);
    std::vector<Trade> matchIOC   (Order& incoming);
    std::vector<Trade> matchFOK   (Order& incoming);

    template<typename BookSide>
    std::vector<Trade> executeMatch(Order& incoming, BookSide& oppositeSide);

    void insertOrder(Order& o);
    void removeFromBook(Order& o);
    void updateStatus(Order& o);
    Trade makeTrade(Order& buy, Order& sell, Price px, Quantity qty);
};

} // namespace Engine
