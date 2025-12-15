#pragma once
#include <iostream>
#include <string>
#include <pqxx/pqxx>
#include "json.hpp"

using json = nlohmann::json;

class PersistenceManager {
    std::unique_ptr<pqxx::connection> m_conn;
    bool m_connected = false;
    std::string m_connStr;

public:
    PersistenceManager(const std::string& connStr) : m_connStr(connStr) {
        Connect();
        InitializeSchema();
    }

    void Connect() {
        try {
            m_conn = std::make_unique<pqxx::connection>(m_connStr);
            if (m_conn->is_open()) {
                std::cout << "[DB] Connected to database: " << m_conn->dbname() << std::endl;
                m_connected = true;
            } else {
                std::cerr << "[DB] Failed to open database" << std::endl;
                m_connected = false;
            }
        } catch (const std::exception& e) {
            std::cerr << "[DB] Connection Error: " << e.what() << std::endl;
            m_connected = false;
        }
    }

    void InitializeSchema() {
        if (!m_connected) return;
        try {
            pqxx::work W(*m_conn);
            
            // Ticks Table
            W.exec("CREATE TABLE IF NOT EXISTS ticks ("
                   "id SERIAL PRIMARY KEY, "
                   "symbol TEXT NOT NULL, "
                   "bid DOUBLE PRECISION, "
                   "ask DOUBLE PRECISION, "
                   "volume DOUBLE PRECISION, "
                   "received_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP)");

            // Users Table - Keep snapshot or history? History for now.
            W.exec("CREATE TABLE IF NOT EXISTS user_updates ("
                   "id SERIAL PRIMARY KEY, "
                   "login BIGINT, "
                   "equity DOUBLE PRECISION, "
                   "balance DOUBLE PRECISION, "
                   "margin_free DOUBLE PRECISION, "
                   "received_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP)");
            
            // Deals Table (History)
            W.exec("CREATE TABLE IF NOT EXISTS deals ("
                   "ticket BIGINT PRIMARY KEY, "
                   "login BIGINT, "
                   "symbol TEXT, "
                   "action INT, "
                   "volume DOUBLE PRECISION, "
                   "price DOUBLE PRECISION, "
                   "entry_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP)");

            // Orders Table (Active/History)
            W.exec("CREATE TABLE IF NOT EXISTS orders ("
                   "ticket BIGINT PRIMARY KEY, "
                   "login BIGINT, "
                   "symbol TEXT, "
                   "type INT, "
                   "volume DOUBLE PRECISION, "
                   "price DOUBLE PRECISION, "
                   "state INT, "
                   "updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP)");

            // Groups Table
            W.exec("CREATE TABLE IF NOT EXISTS mt5_groups ("
                   "path TEXT PRIMARY KEY, "
                   "tag TEXT)"); // Tag is nullable

            // Symbols Table
            W.exec("CREATE TABLE IF NOT EXISTS mt5_symbols ("
                   "symbol TEXT PRIMARY KEY, "
                   "path TEXT, "
                   "digits INT)");

            W.commit();
            std::cout << "[DB] Schema initialized." << std::endl;
        } catch (const std::exception& e) {
            std::cerr << "[DB] Schema Error: " << e.what() << std::endl;
        }
    }

    void Persist(const std::string& topic, const json& data) {
        if (!m_connected) return;

        try {
            pqxx::work W(*m_conn);
            std::string type = data.value("type", "");

            if (type == "Tick") {
                std::string sym = data.value("symbol", "");
                double bid = data.value("bid", 0.0);
                double ask = data.value("ask", 0.0);
                double vol = data.value("volume", 0.0);
                
                // Using prepared statement logic via direct query for simplicity
                W.exec_params("INSERT INTO ticks (symbol, bid, ask, volume) VALUES ($1, $2, $3, $4)",
                              sym, bid, ask, vol);
            
            } else if (type == "UserUpdate") {
                uint64_t login = data.value("login", 0ULL);
                double eq = data.value("equity", 0.0);
                double bal = data.value("balance", 0.0);
                double mf = data.value("marginFree", 0.0);
                 W.exec_params("INSERT INTO user_updates (login, equity, balance, margin_free) VALUES ($1, $2, $3, $4)",
                              login, eq, bal, mf);

            } else if (type == "DealAdd") {
                uint64_t ticket = data.value("ticket", 0ULL);
                // OnConflict Do Nothing to handle duplicate history fetch
                W.exec_params("INSERT INTO deals (ticket, login, symbol, action, volume, price) VALUES ($1, $2, $3, $4, $5, $6) ON CONFLICT (ticket) DO NOTHING",
                              ticket, 
                              (long long)data.value("login", 0ULL),
                              data.value("symbol", ""),
                              data.value("action", 0),
                              data.value("volume", 0.0),
                              data.value("price", 0.0));
            
            } else if (type == "OrderAdd" || type == "OrderUpdate") {
                uint64_t ticket = data.value("ticket", 0ULL);
                // OnConflict Update for Orders to track state
                W.exec_params("INSERT INTO orders (ticket, login, symbol, type, volume, price, state) VALUES ($1, $2, $3, $4, $5, $6, $7) "
                              "ON CONFLICT (ticket) DO UPDATE SET price = EXCLUDED.price, state = EXCLUDED.state, updated_at = CURRENT_TIMESTAMP",
                              ticket,
                              (long long)data.value("login", 0ULL),
                              data.value("symbol", ""),
                              data.value("type_op", 0),
                              data.value("volume", 0.0),
                              data.value("price", 0.0),
                              data.value("state", 0));
            
            } else if (type == "GroupAdd") {
                std::string path = data.value("path", "");
                if (!path.empty()) {
                    W.exec_params("INSERT INTO mt5_groups (path) VALUES ($1) ON CONFLICT (path) DO NOTHING", path);
                }

            } else if (type == "SymbolAdd") {
                std::string symbol = data.value("symbol", "");
                if (!symbol.empty()) {
                    W.exec_params("INSERT INTO mt5_symbols (symbol, path, digits) VALUES ($1, $2, $3) ON CONFLICT (symbol) DO NOTHING",
                                  symbol,
                                  data.value("path", ""),
                                  data.value("digits", 0));
                }
            }


            W.commit();
        } catch (const std::exception& e) {
            // std::cerr << "[DB] Insert Error: " << e.what() << std::endl;
        }
    }
};
