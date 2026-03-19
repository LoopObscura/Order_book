#pragma once

#include <cstdint>
#include <string>
#include <chrono>

namespace Engine {

using OrderId    = uint64_t;
using Price      = double;
using Quantity   = uint64_t;
using Timestamp  = std::chrono::time_point<std::chrono::steady_clock>;

enum class Side : uint8_t {
    BUY  = 0,
    SELL = 1
};

enum class OrderType : uint8_t {
    LIMIT  = 0,
    MARKET = 1,
    IOC    = 2,   // Immediate Or Cancel
    FOK    = 3    // Fill Or Kill
};

enum class OrderStatus : uint8_t {
    NEW            = 0,
    PARTIALLY_FILLED = 1,
    FILLED         = 2,
    CANCELLED      = 3,
    REJECTED       = 4
};

struct Order {
    OrderId    id;
    std::string symbol;
    Side       side;
    OrderType  type;
    OrderStatus status;
    Price      price;
    Quantity   quantity;
    Quantity   filledQty;
    Timestamp  timestamp;

    Order() = default;

    Order(OrderId id_, const std::string& symbol_, Side side_,
          OrderType type_, Price price_, Quantity qty_)
        : id(id_)
        , symbol(symbol_)
        , side(side_)
        , type(type_)
        , status(OrderStatus::NEW)
        , price(price_)
        , quantity(qty_)
        , filledQty(0)
        , timestamp(std::chrono::steady_clock::now())
    {}

    Quantity remainingQty() const { return quantity - filledQty; }
    bool     isFilled()     const { return filledQty >= quantity; }
    bool     isActive()     const {
        return status == OrderStatus::NEW ||
               status == OrderStatus::PARTIALLY_FILLED;
    }
};

} // namespace Engine
