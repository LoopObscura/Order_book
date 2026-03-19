#pragma once

#include "Order.h"
#include <cstdint>
#include <string>

namespace Engine {

using TradeId = uint64_t;

struct Trade {
    TradeId    id;
    std::string symbol;
    OrderId    buyOrderId;
    OrderId    sellOrderId;
    Price      price;
    Quantity   quantity;
    Timestamp  timestamp;

    Trade(TradeId id_, const std::string& symbol_,
          OrderId buyId, OrderId sellId,
          Price price_, Quantity qty_)
        : id(id_)
        , symbol(symbol_)
        , buyOrderId(buyId)
        , sellOrderId(sellId)
        , price(price_)
        , quantity(qty_)
        , timestamp(std::chrono::steady_clock::now())
    {}
};

} // namespace Engine
