#define CATCH_CONFIG_MAIN
#include "catch2/catch.hpp"

#include "OrderBook.h"
#include "MatchingEngine.h"
#include "StatsTracker.h"

using namespace Engine;

// ============================================================
// OrderBook Tests
// ============================================================

TEST_CASE("OrderBook: basic limit order insertion", "[orderbook]") {
    OrderBook book("TEST");

    Order bid(1, "TEST", Side::BUY,  OrderType::LIMIT, 100.0, 10);
    Order ask(2, "TEST", Side::SELL, OrderType::LIMIT, 101.0, 10);

    auto t1 = book.addOrder(bid);
    auto t2 = book.addOrder(ask);

    REQUIRE(t1.empty());
    REQUIRE(t2.empty());
    REQUIRE(book.bestBid().has_value());
    REQUIRE(book.bestAsk().has_value());
    REQUIRE(book.bestBid().value()  == Approx(100.0));
    REQUIRE(book.bestAsk().value()  == Approx(101.0));
    REQUIRE(book.spread()           == Approx(1.0));
}

TEST_CASE("OrderBook: matching crossing limit orders", "[orderbook]") {
    OrderBook book("TEST");

    Order bid(1, "TEST", Side::BUY,  OrderType::LIMIT, 100.0, 10);
    Order ask(2, "TEST", Side::SELL, OrderType::LIMIT, 100.0, 10);

    auto t1 = book.addOrder(bid);
    REQUIRE(t1.empty());

    auto t2 = book.addOrder(ask);
    REQUIRE(t2.size() == 1);
    REQUIRE(t2[0].price    == Approx(100.0));
    REQUIRE(t2[0].quantity == 10);

    // Book should be empty after full fill.
    REQUIRE_FALSE(book.bestBid().has_value());
    REQUIRE_FALSE(book.bestAsk().has_value());
}

TEST_CASE("OrderBook: partial fill leaves remainder", "[orderbook]") {
    OrderBook book("TEST");

    Order bid(1, "TEST", Side::BUY,  OrderType::LIMIT, 100.0, 20);
    Order ask(2, "TEST", Side::SELL, OrderType::LIMIT, 100.0, 10);

    book.addOrder(bid);
    auto trades = book.addOrder(ask);

    REQUIRE(trades.size() == 1);
    REQUIRE(trades[0].quantity == 10);

    // Remaining 10 units of the bid should still be on the book.
    REQUIRE(book.bestBid().has_value());
    REQUIRE(book.totalBidDepth() == 10);
}

TEST_CASE("OrderBook: market order matches aggressively", "[orderbook]") {
    OrderBook book("TEST");

    // Seed the ask side.
    book.addOrder(Order(1, "TEST", Side::SELL, OrderType::LIMIT, 101.0, 5));
    book.addOrder(Order(2, "TEST", Side::SELL, OrderType::LIMIT, 102.0, 5));

    // Market buy should sweep both levels.
    Order mkt(3, "TEST", Side::BUY, OrderType::MARKET, 0.0, 10);
    auto trades = book.addOrder(mkt);

    REQUIRE(trades.size() == 2);
    REQUIRE_FALSE(book.bestAsk().has_value());
}

TEST_CASE("OrderBook: FOK cancelled when insufficient liquidity", "[orderbook]") {
    OrderBook book("TEST");

    book.addOrder(Order(1, "TEST", Side::SELL, OrderType::LIMIT, 100.0, 5));

    // FOK for 20 units when only 5 available.
    Order fok(2, "TEST", Side::BUY, OrderType::FOK, 100.0, 20);
    auto trades = book.addOrder(fok);

    REQUIRE(trades.empty());
    // The resting ask should remain untouched.
    REQUIRE(book.totalAskDepth() == 5);
}

TEST_CASE("OrderBook: IOC fills partial and cancels rest", "[orderbook]") {
    OrderBook book("TEST");

    book.addOrder(Order(1, "TEST", Side::SELL, OrderType::LIMIT, 100.0, 5));

    Order ioc(2, "TEST", Side::BUY, OrderType::IOC, 100.0, 20);
    auto trades = book.addOrder(ioc);

    REQUIRE(trades.size() == 1);
    REQUIRE(trades[0].quantity == 5);
    // IOC remainder is cancelled, not rested.
    REQUIRE_FALSE(book.bestBid().has_value());
}

TEST_CASE("OrderBook: cancel removes order from book", "[orderbook]") {
    OrderBook book("TEST");

    Order bid(1, "TEST", Side::BUY, OrderType::LIMIT, 100.0, 10);
    book.addOrder(bid);

    REQUIRE(book.totalBidDepth() == 10);
    REQUIRE(book.cancelOrder(1));
    REQUIRE(book.totalBidDepth() == 0);
    REQUIRE_FALSE(book.cancelOrder(1));  // Cannot cancel twice.
}

TEST_CASE("OrderBook: price-time priority respected", "[orderbook]") {
    OrderBook book("TEST");

    // Two bids at same price; first should fill first.
    book.addOrder(Order(1, "TEST", Side::BUY, OrderType::LIMIT, 100.0, 5));
    book.addOrder(Order(2, "TEST", Side::BUY, OrderType::LIMIT, 100.0, 5));

    std::vector<TradeId> filledBuyIds;
    book.onTrade([&](const Trade& t) {
        filledBuyIds.push_back(t.buyOrderId);
    });

    Order ask(3, "TEST", Side::SELL, OrderType::LIMIT, 100.0, 5);
    book.addOrder(ask);

    REQUIRE(filledBuyIds.size() == 1);
    REQUIRE(filledBuyIds[0] == 1);  // Order 1 should fill first (FIFO).
}

TEST_CASE("OrderBook: best bid/ask and mid price", "[orderbook]") {
    OrderBook book("TEST");

    book.addOrder(Order(1, "TEST", Side::BUY,  OrderType::LIMIT, 99.0,  10));
    book.addOrder(Order(2, "TEST", Side::BUY,  OrderType::LIMIT, 100.0, 10));
    book.addOrder(Order(3, "TEST", Side::SELL, OrderType::LIMIT, 101.0, 10));
    book.addOrder(Order(4, "TEST", Side::SELL, OrderType::LIMIT, 102.0, 10));

    REQUIRE(book.bestBid().value()  == Approx(100.0));
    REQUIRE(book.bestAsk().value()  == Approx(101.0));
    REQUIRE(book.midPrice().value() == Approx(100.5));
}

// ============================================================
// MatchingEngine Tests
// ============================================================

TEST_CASE("MatchingEngine: symbol registration", "[engine]") {
    MatchingEngine engine;
    REQUIRE_FALSE(engine.hasSymbol("AAPL"));
    engine.addSymbol("AAPL");
    REQUIRE(engine.hasSymbol("AAPL"));
}

TEST_CASE("MatchingEngine: order submission and trade generation", "[engine]") {
    MatchingEngine engine;
    engine.addSymbol("AAPL");

    engine.submitOrder("AAPL", Side::BUY,  OrderType::LIMIT, 150.0, 10);
    auto trades = engine.submitOrder("AAPL", Side::SELL, OrderType::LIMIT, 150.0, 10);

    REQUIRE(trades.size() == 1);
    REQUIRE(trades[0].price    == Approx(150.0));
    REQUIRE(trades[0].quantity == 10);
    REQUIRE(engine.totalTradesExecuted() == 1);
}

TEST_CASE("MatchingEngine: trade callback fires", "[engine]") {
    MatchingEngine engine;
    engine.addSymbol("SPY");

    std::vector<Trade> captured;
    engine.onTrade([&captured](const Trade& t) {
        captured.push_back(t);
    });

    engine.submitOrder("SPY", Side::BUY,  OrderType::LIMIT, 400.0, 5);
    engine.submitOrder("SPY", Side::SELL, OrderType::LIMIT, 400.0, 5);

    REQUIRE(captured.size() == 1);
}

// ============================================================
// StatsTracker Tests
// ============================================================

TEST_CASE("StatsTracker: basic trade recording", "[stats]") {
    StatsTracker tracker;

    Trade t1(1, "X", 1, 2, 100.0, 10);
    Trade t2(2, "X", 3, 4, 102.0, 20);

    tracker.recordTrade(t1);
    tracker.recordTrade(t2);

    REQUIRE(tracker.tradeCount()   == 2);
    REQUIRE(tracker.totalVolume()  == 30);
    REQUIRE(tracker.highPrice()    == Approx(102.0));
    REQUIRE(tracker.lowPrice()     == Approx(100.0));
    REQUIRE(tracker.openPrice().value()  == Approx(100.0));
    REQUIRE(tracker.closePrice().value() == Approx(102.0));

    // VWAP = (100*10 + 102*20) / 30 = 3040/30 = 101.333...
    REQUIRE(tracker.vwap() == Approx(101.333).epsilon(0.001));
}
