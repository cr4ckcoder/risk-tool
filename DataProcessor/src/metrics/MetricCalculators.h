#pragma once
#include "IMetric.h"
#include <iostream>
#include <map>
#include <string>
#include <mutex>

// Position State
struct PositionInfo {
    uint64_t ticket;
    uint64_t login;
    std::string symbol;
    int type; // 0=Buy, 1=Sell
    double volume;
    double openPrice;
    double priceCurrent;
    double swap;
    double commission;
    double contractSize; // Default 100,000
};

// Market Data State
struct TickInfo {
    double bid;
    double ask;
};

// User State
struct UserInfo {
    uint64_t login;
    double balance;
    double equity; // Calculated
};

// 2. PnL Metric Implementation
class PnLMetric : public IMetric {
    std::map<uint64_t, UserInfo> m_users;
    std::map<uint64_t, PositionInfo> m_positions;
    std::map<std::string, TickInfo> m_marketData;
    std::mutex m_mutex;

    const double DEFAULT_CONTRACT_SIZE = 100000.0;

    PublisherCallback m_publisher;

public:
    std::string GetName() const override { return "PnL"; }

    void SetPublisher(PublisherCallback publisher) override {
        m_publisher = publisher;
    }

    void Calculate(const json& data) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            std::string type = data.value("type", "");

            if (type == "UserUpdate") {
                HandleUserUpdate(data);
            } else if (type == "Tick") {
                HandleTick(data);
            } else if (type == "PositionAdd" || type == "PositionUpdate") {
                HandlePositionUpdate(data);
            } else if (type == "PositionDelete") {
                HandlePositionDelete(data);
            }
        } catch (const std::exception& e) {
            std::cerr << "[PnLMetric] Error: " << e.what() << std::endl;
        }
    }

private:
    // ... [HandleUserUpdate, HandleTick, HandlePositionUpdate, HandlePositionDelete, CalculatePositionProfit unchanged] ...

    void HandleUserUpdate(const json& j) {
        uint64_t login = j.value("login", 0ULL);
        if (login == 0) return;

        m_users[login].login = login;
        m_users[login].balance = j.value("balance", 0.0);
        CalculateUserEquity(login);
    }

    void HandleTick(const json& j) {
        std::string symbol = j.value("symbol", "");
        if (symbol.empty()) return;

        m_marketData[symbol].bid = j.value("bid", 0.0);
        m_marketData[symbol].ask = j.value("ask", 0.0);

        int affectedUsers = 0;
        for (auto& [ticket, pos] : m_positions) {
            if (pos.symbol == symbol) {
                CalculatePositionProfit(pos);
                CalculateUserEquity(pos.login);
                affectedUsers++;
            }
        }
    }

    void HandlePositionUpdate(const json& j) {
        uint64_t ticket = j.value("ticket", 0ULL);
        if (ticket == 0) return;

        PositionInfo& pos = m_positions[ticket];
        pos.ticket = ticket;
        pos.login = j.value("login", 0ULL);
        pos.symbol = j.value("symbol", "");
        pos.type = j.value("action", 0);
        pos.volume = j.value("volume", 0.0);
        pos.openPrice = j.value("price", 0.0);
        pos.swap = j.value("swap", 0.0); 
        pos.commission = j.value("commission", 0.0);
        pos.contractSize = DEFAULT_CONTRACT_SIZE;

        CalculatePositionProfit(pos);
        CalculateUserEquity(pos.login);
    }

    void HandlePositionDelete(const json& j) {
        uint64_t ticket = j.value("ticket", 0ULL);
        if (ticket == 0) return;
        
        uint64_t login = m_positions[ticket].login;
        m_positions.erase(ticket);

        if (login != 0) {
            CalculateUserEquity(login);
        }
    }

    void CalculatePositionProfit(PositionInfo& pos) {
        if (m_marketData.find(pos.symbol) == m_marketData.end()) return;

        double currentPrice = (pos.type == 0) ? m_marketData[pos.symbol].bid : m_marketData[pos.symbol].ask;
        pos.priceCurrent = currentPrice;
        
        double diff = 0.0;
        if (pos.type == 0) { // Buy
            diff = currentPrice - pos.openPrice;
        } else { // Sell
            diff = pos.openPrice - currentPrice;
        }

        // pos.floatingPnL could be stored here if we added it to struct
    }

    void CalculateUserEquity(uint64_t login) {
        if (m_users.find(login) == m_users.end()) return;

        double floatingPnL = 0.0;
        double swap = 0.0;
        double commission = 0.0;

        for (const auto& [ticket, pos] : m_positions) {
            if (pos.login == login) {
                 if (m_marketData.count(pos.symbol)) {
                    double currentPrice = (pos.type == 0) ? m_marketData[pos.symbol].bid : m_marketData[pos.symbol].ask;
                    double diff = (pos.type == 0) ? (currentPrice - pos.openPrice) : (pos.openPrice - currentPrice);
                    floatingPnL += diff * pos.volume * pos.contractSize;
                 }
                 swap += pos.swap;
                 commission += pos.commission;
            }
        }

        UserInfo& user = m_users[login];
        user.equity = user.balance + floatingPnL + swap + commission;

        // Publish Update to Kafka
        if (m_publisher) {
            json update;
            update["type"] = "UserUpdate"; // Original type from MT5, we reuse it or create new "ComputedUserUpdate"
            update["login"] = login;
            update["balance"] = user.balance;
            update["equity"] = user.equity;
            update["margin_free"] = user.equity; // Simple approx for now
            // Add timestamp? logic handled by DB default usually, but good for realtime
            
            // Publish to "user" topic so Dashboard picks it up
            m_publisher("user", update);
        }

        // Print Outcome (Verbose)
        // std::cout << "[PnL] User " << login << " Equity: " << user.equity << std::endl;
    }
};

// 1. Exposure Metric (Net Open Position)
class ExposureMetric : public IMetric {
    std::map<uint64_t, PositionInfo> m_positions;
    std::map<std::string, TickInfo> m_marketData; // Need prices for USD conversion
    std::mutex m_mutex;
    const double DEFAULT_CONTRACT_SIZE = 100000.0;

public:
    std::string GetName() const override { return "Exposure"; }
    
    void Calculate(const json& data) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        try {
            std::string type = data.value("type", "");
            if (type == "Tick") {
                HandleTick(data);
            } else if (type == "PositionAdd" || type == "PositionUpdate") {
                HandlePositionUpdate(data);
            } else if (type == "PositionDelete") {
                HandlePositionDelete(data);
            }
        } catch (const std::exception& e) {
             std::cerr << "[ExposureMetric] Error: " << e.what() << std::endl;
        }
    }

private:
   void HandleTick(const json& j) {
        std::string symbol = j.value("symbol", "");
        if (symbol.empty()) return;

        m_marketData[symbol].bid = j.value("bid", 0.0);
        m_marketData[symbol].ask = j.value("ask", 0.0);
        
        // Recalculate exposures? 
        // For NOP Lots, price doesn't matter. 
        // For NOP USD and Currency Aggregation, price matters.
        // To avoid excessive cpu, we could throttle or only recalc if significant change.
        // For now, let's just update price and wait for next trade or explicit print trigger.
        // Or we can print every tick for active symbols.
        if (m_positions.size() > 0) {
           CalculateAndPrintExposure();
        }
    }

    void HandlePositionUpdate(const json& j) {
        uint64_t ticket = j.value("ticket", 0ULL);
        if (ticket == 0) return;

        PositionInfo& pos = m_positions[ticket];
        pos.ticket = ticket;
        // ... Populate basic info needed for exposure
        pos.symbol = j.value("symbol", "");
        pos.type = j.value("action", 0); 
        pos.volume = j.value("volume", 0.0);
        pos.contractSize = DEFAULT_CONTRACT_SIZE;

        CalculateAndPrintExposure();
    }

    void HandlePositionDelete(const json& j) {
        uint64_t ticket = j.value("ticket", 0ULL);
        if (ticket != 0) {
            m_positions.erase(ticket);
            CalculateAndPrintExposure();
        }
    }

    void CalculateAndPrintExposure() {
        // 1. Symbol Aggregation
        std::map<std::string, double> netLots;
        std::map<std::string, double> netUSD; // Nominal Value

        // 2. Currency Aggregation
        std::map<std::string, double> currencyBucket;

        for (const auto& [ticket, pos] : m_positions) {
            // FILTER: A-Book check (Placeholder)
            // if (IsABook(pos.login)) continue;

            double volSigned = (pos.type == 0) ? pos.volume : -pos.volume;
            netLots[pos.symbol] += volSigned;

            // Get Price for Valuation
            double price = 0.0;
            if (m_marketData.count(pos.symbol)) {
                // Use Mid price for exposure valuation typically, or Bid for Long/Ask for Short
                price = (m_marketData[pos.symbol].bid + m_marketData[pos.symbol].ask) / 2.0;
            }

            netUSD[pos.symbol] += volSigned * pos.contractSize * price;

            // Currency Decomp
            // Assume format "XXXXXX" e.g. "EURUSD"
            if (pos.symbol.length() == 6) {
                std::string base = pos.symbol.substr(0, 3);
                std::string quote = pos.symbol.substr(3, 3);

                // Long Base, Short Quote (in Base terms converted? No, usually in native currency units first)
                // Base Bucket: Add Volume * ContractSize (amount of Base bought)
                double amountBase = volSigned * pos.contractSize;
                currencyBucket[base] += amountBase;

                // Quote Bucket: Subtract AmountBase * Price (amount of Quote sold)
                // Note: This logic assumes Price is Base/Quote
                double amountQuote = amountBase * price; 
                currencyBucket[quote] -= amountQuote; 
            }
        }

        // Print Summary
        std::cout << "\n--- [NOP] Exposure Summary ---" << std::endl;
        for (const auto& [sym, lots] : netLots) {
            if (std::abs(lots) > 0.001) {
                 std::cout << "Symbol: " << sym << " | Net Lots: " << lots 
                           << " | Notional USD: " << netUSD[sym] << std::endl;
            }
        }
        
        std::cout << "[Synthetic NOP] Top Currencies:" << std::endl;
        for (const auto& [ccy, amount] : currencyBucket) {
             if (std::abs(amount) > 1000.0) { // Filter noise
                 std::cout << "  " << ccy << ": " << amount << std::endl;
             }
        }
        std::cout << "------------------------------\n" << std::endl;
    }
};

// 3. Volatility Metric
class VolatilityMetric : public IMetric {
public:
    std::string GetName() const override { return "Volatility"; }
    void Calculate(const json& data) override {
        // Logic placeholder
    }
};

// 4. Margin Usage Metric
class MarginUsageMetric : public IMetric {
public:
    std::string GetName() const override { return "MarginUsage"; }
    void Calculate(const json& data) override {
        // Logic placeholder
    }
};

// 5. Drawdown Metric
class DrawdownMetric : public IMetric {
public:
    std::string GetName() const override { return "Drawdown"; }
    void Calculate(const json& data) override {
        // Logic placeholder
    }
};

// 6. Leverage Metric
class LeverageMetric : public IMetric {
public:
    std::string GetName() const override { return "Leverage"; }
    void Calculate(const json& data) override {
        // Logic placeholder
    }
};

// 7. Value At Risk Metric
class VaRMetric : public IMetric {
public:
    std::string GetName() const override { return "VaR"; }
    void Calculate(const json& data) override {
        // Logic placeholder
    }
};

// 8. Sharpe Ratio Metric
class SharpeRatioMetric : public IMetric {
public:
    std::string GetName() const override { return "SharpeRatio"; }
    void Calculate(const json& data) override {
        // Logic placeholder
    }
};

// 9. Greeks Metric (Delta, Gamma, etc.)
class GreeksMetric : public IMetric {
public:
    std::string GetName() const override { return "Greeks"; }
    void Calculate(const json& data) override {
        // Logic placeholder
    }
};

// 10. Liquidity Metric
class LiquidityMetric : public IMetric {
public:
    std::string GetName() const override { return "Liquidity"; }
    void Calculate(const json& data) override {
        // Logic placeholder
    }
};
