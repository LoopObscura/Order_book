#include "MatchingEngine.h"
#include "MarketSimulator.h"
#include "StatsTracker.h"
#include "Logger.h"

#include <iostream>
#include <iomanip>
#include <sstream>
#include <thread>
#include <chrono>
#include <csignal>
#include <atomic>

// ---- Signal handling for clean shutdown ----
static std::atomic<bool> gRunning{true};

void signalHandler(int) {
    gRunning.store(false);
}

// ---- Console rendering helpers ----
void clearScreen() {
    std::cout << "\033[2J\033[H";
}

void printSeparator(char c = '-', int width = 60) {
    std::cout << std::string(width, c) << "\n";
}

std::string fmtPrice(double p) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << p;
    return oss.str();
}

std::string fmtQty(uint64_t q) {
    std::ostringstream oss;
    oss << std::setw(8) << q;
    return oss.str();
}

void printBookSnapshot(const Engine::OrderBook* book, int depthLevels = 8) {
    if (!book) return;

    auto asks    = book->askDepth(depthLevels);
    auto bids    = book->bidDepth(depthLevels);
    auto bestBid = book->bestBid();
    auto bestAsk = book->bestAsk();
    auto mid     = book->midPrice();

    printSeparator('=');
    std::cout << "  ORDER BOOK  |  " << book->symbol() << "\n";
    printSeparator('=');

    std::cout << std::left
              << std::setw(12) << "  PRICE"
              << std::setw(12) << "  QTY"
              << std::setw(10) << "  ORDERS"
              << "\n";
    printSeparator();

    // Print asks in reverse (highest ask at top).
    for (int i = static_cast<int>(asks.size()) - 1; i >= 0; --i) {
        auto& lvl = asks[i];
        std::cout << "\033[31m"  // red for ask
                  << "  " << std::setw(10) << fmtPrice(lvl.price)
                  << "  " << std::setw(10) << lvl.qty
                  << "  " << std::setw(8)  << lvl.orderCount
                  << "\033[0m\n";
    }

    // Mid-price separator
    if (mid) {
        printSeparator();
        std::cout << "  MID: " << fmtPrice(*mid);
        if (bestBid && bestAsk) {
            std::cout << "   SPREAD: " << fmtPrice(*bestAsk - *bestBid);
        }
        std::cout << "\n";
        printSeparator();
    } else {
        printSeparator();
    }

    // Bids
    for (auto& lvl : bids) {
        std::cout << "\033[32m"  // green for bid
                  << "  " << std::setw(10) << fmtPrice(lvl.price)
                  << "  " << std::setw(10) << lvl.qty
                  << "  " << std::setw(8)  << lvl.orderCount
                  << "\033[0m\n";
    }

    printSeparator('=');
}

void printStats(const Engine::StatsTracker& stats,
                const Engine::MatchingEngine& engine) {
    std::cout << "\n  SESSION STATISTICS\n";
    printSeparator();

    auto open  = stats.openPrice();
    auto close = stats.closePrice();

    std::cout << "  Open       : " << (open  ? fmtPrice(*open)  : "N/A") << "\n"
              << "  Last       : " << (close ? fmtPrice(*close) : "N/A") << "\n"
              << "  High       : " << fmtPrice(stats.highPrice())         << "\n"
              << "  Low        : " << fmtPrice(stats.lowPrice())          << "\n"
              << "  VWAP       : " << fmtPrice(stats.vwap())              << "\n"
              << "  Volume     : " << stats.totalVolume()                 << "\n"
              << "  Trades     : " << stats.tradeCount()                  << "\n"
              << "  Orders     : " << engine.totalOrdersSubmitted()       << "\n"
              << "  Ann. Vol   : " << std::fixed << std::setprecision(1)
                                   << stats.rollingVol() * 100 << "%"    << "\n"
              << "  Avg Spread : " << fmtPrice(stats.rollingAvgSpread())  << "\n";
    printSeparator();
}

// ---- Main ----
int main() {
    std::signal(SIGINT,  signalHandler);
    std::signal(SIGTERM, signalHandler);

    Engine::Logger::instance().setLevel(Engine::LogLevel::WARN);

    Engine::MatchingEngine engine;

    Engine::StatsTracker stats(200);

    engine.onTrade([&stats](const Engine::Trade& t) {
        stats.recordTrade(t);
    });

    // ---- Configure simulator ----
    Engine::MarketSimulator::Config cfg;
    cfg.symbol          = "XBTUSDT";
    cfg.initialPrice    = 65000.0;
    cfg.tickSize        = 0.50;
    cfg.volatility      = 0.0008;
    cfg.meanReversion   = 0.03;
    cfg.minOrderQty     = 1;
    cfg.maxOrderQty     = 50;
    cfg.marketOrderProb = 0.20;
    cfg.cancelProb      = 0.12;
    cfg.ordersPerStep   = 4;
    cfg.stepInterval    = std::chrono::milliseconds(80);

    Engine::MarketSimulator simulator(engine, cfg);

    simulator.onStep([&](uint64_t step, Engine::Price price) {
        // Record current spread for statistics.
        const auto* book = engine.book(cfg.symbol);
        if (book) stats.recordSpread(book->spread());
    });

    simulator.start();

    std::cout << "\n  Order Book + Trading Simulation Engine\n";
    std::cout << "  Press Ctrl+C to exit.\n\n";
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    // ---- Render loop ----
    while (gRunning.load()) {
        clearScreen();

        const auto* book = engine.book(cfg.symbol);
        printBookSnapshot(book, 8);
        printStats(stats, engine);

        std::cout << "\n  Step: " << simulator.stepCount()
                  << "  |  Ref Price: " << fmtPrice(simulator.lastPrice())
                  << "\n";

        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    simulator.stop();
    std::cout << "\nSimulation terminated.\n";
    return 0;
}
