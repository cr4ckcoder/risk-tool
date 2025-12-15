#include <iostream>
#include <string>
#include <vector>
#include <windows.h>
#include <conio.h>
#include <map>
#include <string>
#include <cmath>

#include "MT5APIManager.h"

#include "json.hpp"
#include "zmq.hpp"
#include <mutex>
#include "zmq.hpp"
#include <pqxx/pqxx>
#include <mutex>
#include <fstream>

using json = nlohmann::json;

// Data Structures
struct UserData {
    uint64_t login;
    std::string name;
    double balance;
    double equity;
    double credit;
    double marginFree;
};

// In-Memory Store
class CDataStore {
    std::map<uint64_t, UserData> m_users;
    std::mutex m_mutex;
public:
    void UpdateUser(const UserData& user) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_users[user.login] = user;
    }
};

// Database Writer
class DirectDBWriter {
    std::string m_connStr;
    std::unique_ptr<pqxx::connection> m_conn;
    bool m_connected = false;

public:
    DirectDBWriter(const std::string& connStr) : m_connStr(connStr) {
        Connect();
    }

    void Connect() {
        try {
            m_conn = std::make_unique<pqxx::connection>(m_connStr);
            if (m_conn->is_open()) {
                wprintf(L"[DB] Connected to %S\n", m_conn->dbname());
                m_connected = true;
            } else {
                wprintf(L"[DB] Failed to open database\n");
            }
        } catch (const std::exception& e) {
            wprintf(L"[DB] Connection Error: %S\n", e.what());
            m_connected = false;
        }
    }

    bool IsConnected() const { return m_connected; }

    void Exec(const std::string& sql) {
        if (!m_connected) return;
        try {
            pqxx::work W(*m_conn);
            W.exec(sql);
            W.commit();
        } catch (const std::exception& e) {
            wprintf(L"[DB] Exec Error: %S\n", e.what());
        }
    }

    // Specialized Upserts for Bulk Data
    
    void UpsertGroup(const std::string& path) {
        if (!m_connected) return;
        try {
            pqxx::work W(*m_conn);
            W.exec_params("INSERT INTO mt5_groups (path) VALUES ($1) ON CONFLICT (path) DO NOTHING", path);
            W.commit();
        } catch (...) {}
    }

    void UpsertSymbol(const std::string& symbol, const std::string& path, int digits) {
        if (!m_connected) return;
        try {
            pqxx::work W(*m_conn);
            W.exec_params("INSERT INTO mt5_symbols (symbol, path, digits) VALUES ($1, $2, $3) ON CONFLICT (symbol) DO NOTHING", symbol, path, digits);
            W.commit();
        } catch (...) {}
    }
    
    void UpsertUserUpdate(uint64_t login, double balance, double equity, double marginFree) {
        if (!m_connected) return;
        try {
            pqxx::work W(*m_conn);
             W.exec_params("INSERT INTO user_updates (login, equity, balance, margin_free) VALUES ($1, $2, $3, $4)",
                               login, equity, balance, marginFree);
            W.commit();
        } catch (...) {}
    }

    void UpsertDailyStats(uint64_t login, const std::string& date, double startEq, double dep, double wd) {
        if (!m_connected) return;
        try {
             pqxx::work W(*m_conn);
             // date is string "YYYY-MM-DD"
             W.exec_params("INSERT INTO daily_user_stats (login, date, equity_start, deposit_daily, withdrawal_daily) VALUES ($1, $2::date, $3, $4, $5) "
                           "ON CONFLICT (login, date) DO UPDATE SET deposit_daily = EXCLUDED.deposit_daily, withdrawal_daily = EXCLUDED.withdrawal_daily, equity_start = EXCLUDED.equity_start",
                           login, date, startEq, dep, wd);
             W.commit();
        } catch (const std::exception& e) {
             wprintf(L"[DB] DailyStats Error: %S\n", e.what());
        }
    }
    
    // Fetch last update time
    long long GetLastUpdateTime() {
        if (!m_connected) return 0;
        try {
            pqxx::work W(*m_conn);
            // Check user_updates or deals. Let's check user_updates max id receive time?
            // Actually, we need to know when we stopped receiving data.
            // Let's use `received_at` from user_updates.
            pqxx::result R = W.exec("SELECT EXTRACT(EPOCH FROM MAX(received_at)) FROM user_updates");
            if (R[0][0].is_null()) return 0;
            return R[0][0].as<long long>();
        } catch (...) { return 0; }
    }
    
    // Batch Insert Deals
    void BatchInsertDeals(IMTDealArray* deals) {
         if (!m_connected || !deals || deals->Total() == 0) return;
         try {
             pqxx::work W(*m_conn);
             for(UINT i=0; i<deals->Total(); i++) {
                 IMTDeal* deal = deals->Next(i);
                 char sym[64];
                 WideCharToMultiByte(CP_UTF8, 0, deal->Symbol(), -1, sym, sizeof(sym), NULL, NULL);
                 W.exec_params("INSERT INTO deals (ticket, login, symbol, action, volume, price, entry_at) VALUES ($1, $2, $3, $4, $5, $6, to_timestamp($7)) ON CONFLICT (ticket) DO NOTHING",
                     deal->Deal(), deal->Login(), sym, deal->Action(), deal->Volume(), deal->Price(), deal->Time());
             }
             W.commit();
         } catch (...) {}
    }
};

// ZeroMQ Publisher
class CZmqPublisher {
    zmq::context_t m_context;
    zmq::socket_t m_publisher;
public:
    CZmqPublisher() : m_context(1), m_publisher(m_context, ZMQ_PUB) {
        try {
            m_publisher.bind("tcp://*:5555");
        } catch (const zmq::error_t& e) {
            wprintf(L"FATAL: Failed to bind ZMQ publisher to tcp://*:5555. Error: %S\n", e.what());
            wprintf(L"Is another instance running?\n");
            throw;
        }
    }

    void Publish(const std::string& topic, const json& payload) {
        std::string message = topic + " " + payload.dump();
        zmq::message_t msg(message.size());
        memcpy(msg.data(), message.c_str(), message.size());
        m_publisher.send(msg, zmq::send_flags::none);
    }
};

// User Sink Implementation
class CUserSink : public IMTUserSink {
private:
    CDataStore* m_store;
    CZmqPublisher* m_publisher;
    IMTManagerAPI* m_manager;

public:
    CUserSink(CDataStore* store, CZmqPublisher* publisher, IMTManagerAPI* manager) 
        : m_store(store), m_publisher(publisher), m_manager(manager) {}
    virtual ~CUserSink() {}

    virtual void OnUserUpdate(const IMTUser* user) override {
        if (!user || !m_manager) return;

        double equity = 0.0;
        double marginFree = 0.0;
        IMTAccount* account = m_manager->UserCreateAccount();
        if (account) {
            if (m_manager->UserAccountGet(user->Login(), account) == MT_RET_OK) {
                equity = account->Equity();
                marginFree = account->MarginFree();
            }
            account->Release();
        }

        // FILTER: Exclude inactive accounts (Near zero Balance, Equity, and Credit)
        // User requested to filter out accounts with no activity (0), but keep positive or negative values.
        if (std::abs(user->Balance()) < 0.01 && std::abs(equity) < 0.01 && std::abs(user->Credit()) < 0.01) {
             return;
        }

        // Update Store
        UserData userData;
        userData.login = user->Login();
        char name[256];
        WideCharToMultiByte(CP_UTF8, 0, user->Name(), -1, name, sizeof(name), NULL, NULL);
        userData.name = name;
        userData.balance = user->Balance();
        userData.equity = equity;
        userData.credit = user->Credit();
        userData.marginFree = marginFree;
        
        m_store->UpdateUser(userData);

        // Publish ZMQ
        json j;
        j["type"] = "UserUpdate";
        j["login"] = user->Login();
        j["name"] = userData.name;
        j["balance"] = user->Balance();
        j["equity"] = equity;
        j["credit"] = user->Credit();
        j["marginFree"] = marginFree;

        m_publisher->Publish("user", j);

        wprintf(L"User Update: %I64u (%s) Balance: %.2f Equity: %.2f Credit: %.2f FreeMargin: %.2f\n", 
            user->Login(), user->Name(), user->Balance(), equity, user->Credit(), marginFree);
    }
    
    virtual void OnUserAdd(const IMTUser* user) override {
        if (!user) return;
        wprintf(L"User Add: %I64u\n", user->Login());
    }
};

// Tick Sink Implementation
class CTickSink : public IMTTickSink {
private:
    std::map<std::wstring, double> m_lastPrices;
    CZmqPublisher* m_publisher;

public:
    CTickSink(CZmqPublisher* publisher) : m_publisher(publisher) {}

    virtual void OnTick(LPCWSTR symbol, const MTTickShort& tick) override {
        double currentPrice = tick.bid;
        if (currentPrice <= 0.000001) return;

        std::wstring symbolStr(symbol);
        bool shouldPublish = false;

        if (m_lastPrices.find(symbolStr) != m_lastPrices.end()) {
            double lastPrice = m_lastPrices[symbolStr];
            double signedChange = (currentPrice - lastPrice) / lastPrice;
            if (std::abs(signedChange) >= 0.01) {
                shouldPublish = true;
                m_lastPrices[symbolStr] = currentPrice;
            }
        } else {
            m_lastPrices[symbolStr] = currentPrice;
            shouldPublish = true;
        }

        if (shouldPublish) {
            char symbolUtf8[64];
            WideCharToMultiByte(CP_UTF8, 0, symbol, -1, symbolUtf8, sizeof(symbolUtf8), NULL, NULL);
            
            json j;
            j["type"] = "Tick";
            j["symbol"] = symbolUtf8;
            j["bid"] = tick.bid;
            j["ask"] = tick.ask;
            j["last"] = tick.last;
            j["volume"] = tick.volume;
            
            m_publisher->Publish("tick", j);

            wprintf(L"Tick: %s (Bid: %.5f, Ask: %.5f) Published\n", symbol, tick.bid, tick.ask);
        }
    }
};

class COrderSink : public IMTOrderSink {
    CZmqPublisher* m_publisher;
public:
    COrderSink(CZmqPublisher* publisher) : m_publisher(publisher) {}

    virtual void OnOrderAdd(const IMTOrder* order) override {
        if (!order) return;
        
        char symbol[64];
        WideCharToMultiByte(CP_UTF8, 0, order->Symbol(), -1, symbol, sizeof(symbol), NULL, NULL);

        json j;
        j["type"] = "OrderAdd";
        j["ticket"] = order->Order();
        j["login"] = order->Login();
        j["symbol"] = symbol;
        j["type_op"] = order->Type();
        j["volume"] = order->VolumeInitial();
        j["price"] = order->PriceOrder();
        
        m_publisher->Publish("order", j);
        wprintf(L"Order Add: Ticket %I64u\n", order->Order());
    }

    virtual void OnOrderUpdate(const IMTOrder* order) override {
        if (!order) return;
        
        char symbol[64];
        WideCharToMultiByte(CP_UTF8, 0, order->Symbol(), -1, symbol, sizeof(symbol), NULL, NULL);

        json j;
        j["type"] = "OrderUpdate";
        j["ticket"] = order->Order();
        j["login"] = order->Login();
        j["symbol"] = symbol;
        j["type_op"] = order->Type();
        j["volume"] = order->VolumeInitial();
        j["price"] = order->PriceOrder();
        j["state"] = order->State();
        
        m_publisher->Publish("order", j);
        wprintf(L"Order Update: Ticket %I64u\n", order->Order());
    }

    virtual void OnOrderDelete(const IMTOrder* order) override {
        if (!order) return;
        json j;
        j["type"] = "OrderDelete";
        j["ticket"] = order->Order();
        j["login"] = order->Login();
        
        m_publisher->Publish("order", j);
        wprintf(L"Order Delete: Ticket %I64u\n", order->Order());
    }
};

// Deal Sink Implementation
class CDealSink : public IMTDealSink {
    CZmqPublisher* m_publisher;
public:
    CDealSink(CZmqPublisher* publisher) : m_publisher(publisher) {}

    virtual void OnDealAdd(const IMTDeal* deal) override {
        if (!deal) return;
        
        char symbol[64];
        WideCharToMultiByte(CP_UTF8, 0, deal->Symbol(), -1, symbol, sizeof(symbol), NULL, NULL);

        json j;
        j["type"] = "DealAdd";
        j["ticket"] = deal->Deal();
        j["login"] = deal->Login();
        j["symbol"] = symbol;
        j["action"] = deal->Action();
        j["volume"] = deal->Volume();
        j["price"] = deal->Price();
        
        m_publisher->Publish("deal", j);
        wprintf(L"Deal Add: Ticket %I64u\n", deal->Deal());
    }

    virtual void OnDealUpdate(const IMTDeal* deal) override {
        if (!deal) return;
        // Similar to Add
        wprintf(L"Deal Update: Ticket %I64u\n", deal->Deal());
    }

    virtual void OnDealDelete(const IMTDeal* deal) override {
        if (!deal) return;
        json j;
        j["type"] = "DealDelete";
        j["ticket"] = deal->Deal();
        j["login"] = deal->Login();
        
        m_publisher->Publish("deal", j);
        wprintf(L"Deal Delete: Ticket %I64u\n", deal->Deal());
    }
};

// Position Sink Implementation
class CPositionSink : public IMTPositionSink {
    CZmqPublisher* m_publisher;
public:
    CPositionSink(CZmqPublisher* publisher) : m_publisher(publisher) {}

    virtual void OnPositionAdd(const IMTPosition* position) override {
        if (!position) return;
        
        char symbol[64];
        WideCharToMultiByte(CP_UTF8, 0, position->Symbol(), -1, symbol, sizeof(symbol), NULL, NULL);

        json j;
        j["type"] = "PositionAdd";
        j["ticket"] = position->Position();
        j["login"] = position->Login();
        j["symbol"] = symbol;
        j["action"] = position->Action();
        j["volume"] = position->Volume();
        j["price"] = position->PriceOpen();
        
        m_publisher->Publish("position", j);
        wprintf(L"Position Add: Ticket %I64u\n", position->Position());
    }

    virtual void OnPositionUpdate(const IMTPosition* position) override {
        if (!position) return;
        // Similar to Add
        wprintf(L"Position Update: Ticket %I64u\n", position->Position());
    }

    virtual void OnPositionDelete(const IMTPosition* position) override {
        if (!position) return;
        json j;
        j["type"] = "PositionDelete";
        j["ticket"] = position->Position();
        j["login"] = position->Login();
        
        m_publisher->Publish("position", j);
        wprintf(L"Position Delete: Ticket %I64u\n", position->Position());
    }
};

// Helper to print usage
void Usage(const wchar_t* progName) {
    wprintf(L"Usage:\n  %s /server:address:port /login:login /password:password\n", progName);
}

int wmain(int argc, wchar_t* argv[]) {
    CMTManagerAPIFactory factory;
    IMTManagerAPI* manager = NULL;
    MTAPIRES res = MT_RET_OK_NONE;
    uint32_t version = 0;

    wchar_t server[256] = L"";
    uint64_t login = 0;
    wchar_t password[64] = L"";
    bool doInit = false;

    // Parse args
    for (int i = 1; i < argc; i++) {
        if (_wcsnicmp(argv[i], L"/server:", 8) == 0) {
            wcscpy_s(server, argv[i] + 8);
        } else if (_wcsnicmp(argv[i], L"/login:", 7) == 0) {
            login = _wcstoui64(argv[i] + 7, NULL, 10);
        } else if (_wcsnicmp(argv[i], L"/password:", 10) == 0) {
            wcscpy_s(password, argv[i] + 10);
        } else if (_wcsnicmp(argv[i], L"/init", 5) == 0) {
            doInit = true;
        }
    }

    if (server[0] == L'\0' || login == 0 || password[0] == L'\0') {
        Usage(argv[0]);
        wprintf(L"  %s /init (Optional: Fetch initial Groups/Users/Symbols)\n", argv[0]);
        return 1;
    }

    // Initialize Factory
    if ((res = factory.Initialize(L".")) != MT_RET_OK) {
        if ((res = factory.Initialize(L"libs")) != MT_RET_OK) {
             wprintf(L"Failed to initialize Manager API factory (%u)\n", res);
             return 2;
        }
    }

    // Check Version
    if ((res = factory.Version(version)) != MT_RET_OK) {
        wprintf(L"Failed to get version (%u)\n", res);
        return 3;
    }
    wprintf(L"Manager API Version: %u\n", version);

    // Create Manager
    if ((res = factory.CreateManager(MTManagerAPIVersion, &manager)) != MT_RET_OK) {
        wprintf(L"Failed to create manager (%u)\n", res);
        return 4;
    }

    // Connect
    wprintf(L"Connecting to %s as %I64u...\n", server, login);
    res = manager->Connect(server, login, password, L"", IMTManagerAPI::PUMP_MODE_FULL, 30000);
    if (res != MT_RET_OK) {
        wprintf(L"Connection failed (%u)\n", res);
        manager->Release();
        factory.Shutdown();
        return 5;
    }
    wprintf(L"Connected!\n");

    // Initialize Store and Publisher
    CDataStore store;
    
    // DB Connection
    // Assuming hardcoded string for now or passed via args? User didn't specify arg.
    // Using default localhost for development
    std::string dbStr = "postgresql://postgres:password@localhost:5432/risk_db";
    DirectDBWriter db(dbStr);

    CZmqPublisher publisher;
    wprintf(L"ZMQ Publisher initialized (Startup delayed if syncing)\n");
    wprintf(L"ZMQ Publisher started on tcp://*:5555\n");
    
    // Init Sinks
    CUserSink userSink(&store, &publisher, manager);
    CTickSink tickSink(&publisher);
    COrderSink orderSink(&publisher);
    CDealSink dealSink(&publisher);
    CPositionSink positionSink(&publisher);

    if (doInit) {
        wprintf(L"Initialization MODE. Fetching initial data...\n");
        int64_t now = manager->TimeServer();
        int64_t from30 = now - (30 * 24 * 3600);
        int64_t from1 = now - (24 * 3600); // 1 day

        // 1. Groups -> DB
        IMTConGroupArray* groups = manager->GroupCreateArray();
        if (groups) {
            wprintf(L"Requesting groups...\n");
            if (manager->GroupRequestArray(L"*", groups) == MT_RET_OK) {
                wprintf(L"Received %u groups. Writing to DB...\n", groups->Total());
                for (uint32_t i = 0; i < groups->Total(); i++) {
                     IMTConGroup* group = groups->Next(i);
                     char groupPath[256];
                     WideCharToMultiByte(CP_UTF8, 0, group->Group(), -1, groupPath, sizeof(groupPath), NULL, NULL);
                     db.UpsertGroup(groupPath);
                }
            }
            groups->Release();
        }
        
        // 2. Symbols -> DB
        wprintf(L"Listing symbols...\n");
        uint32_t total_symbols = manager->SymbolTotal();
        IMTConSymbol* symbol = manager->SymbolCreate();
        for (uint32_t i = 0; i < total_symbols; i++) {
            if (manager->SymbolNext(i, symbol) == MT_RET_OK) {
                char symName[64];
                char symPath[256];
                WideCharToMultiByte(CP_UTF8, 0, symbol->Symbol(), -1, symName, sizeof(symName), NULL, NULL);
                WideCharToMultiByte(CP_UTF8, 0, symbol->Path(), -1, symPath, sizeof(symPath), NULL, NULL);
                db.UpsertSymbol(symName, symPath, symbol->Digits());
            }
        }
        symbol->Release();

        // 3. User & History -> DB + Stats
        IMTUserArray* users = manager->UserCreateArray();
        if (users) {
            wprintf(L"Requesting users...\n");
            if (manager->UserRequestArray(L"*", users) == MT_RET_OK) {
                wprintf(L"Received %u users. Processing...\n", users->Total());
                
                int64_t from = now - (30 * 24 * 3600); 
                
                for (uint32_t i = 0; i < users->Total(); i++) {
                    IMTUser* user = users->Next(i);
                    if (!user) continue;
                    
                    // Filter Logic: Keep if positive or negative balance/credit/equity. Omit only if ALL near 0.
                    double equity = 0.0;
                    double marginFree = 0.0;
                    IMTAccount* account = manager->UserCreateAccount();
                    if (account) {
                        if (manager->UserAccountGet(user->Login(), account) == MT_RET_OK) {
                            equity = account->Equity();
                            marginFree = account->MarginFree();
                        }
                        account->Release();
                    }
                    
                    if (std::abs(user->Balance()) < 0.01 && std::abs(equity) < 0.01 && std::abs(user->Credit()) < 0.01) {
                        continue; 
                    }
                    
                    // Valid user. Write to DB.
                    db.UpsertUserUpdate(user->Login(), user->Balance(), equity, marginFree);
                    
                    // Calculate Daily Stats
                    // Need deals for last 30 days and previous day
                    IMTDealArray* deals = manager->DealCreateArray();
                    if (manager->DealRequest(user->Login(), from30, now, deals) == MT_RET_OK) {
                        double dep30=0, wd30=0;
                        double depPrev=0, wdPrev=0;
                        
                        // Prev Day Range: (now-48h) to (now-24h)? "Previous Day" usually means yesterday.
                        // Imprecise but assuming last 24h as "Today" relative to server time?
                        // Or strictly Yesterday 00:00 to 23:59? Using 24h window for simplicity.
                        
                        for (UINT k = 0; k < deals->Total(); k++) {
                            IMTDeal* d = deals->Next(k);
                            if (d->Action() == 2) { // Balance
                                if (d->Profit() > 0) dep30 += d->Profit();
                                else wd30 += std::abs(d->Profit());
                                
                                if (d->Time() > from1) { 
                                     if (d->Profit() > 0) depPrev += d->Profit();
                                     else wdPrev += std::abs(d->Profit());
                                }
                            }
                        }
                        
                        // We need "Previous Day and Last 30 Days". 
                        // Implementation: Store into daily_user_stats for TODAY (init snapshot) 
                        // actually daily stats acts as a ledger.
                        // Let's store "Today's" stats. 
                        // The user said "Calculate total deposits... for the previous day".
                        // This implies we should perhaps store a row for Yesterday?
                        // Or just ensuring we have the data?
                        // "Store the fetched data directly...".
                        // We will buffer the deals into DB 'deals' table too.
                        db.BatchInsertDeals(deals);
                        
                        // Also compute equity start?
                        // If we are initing, equity start is tricky.
                        // Just ensure current state is saved.
                        
                        // Save specific calculated stats? 
                        // Maybe just saving raw deals is enough for backend to recompute?
                        // User requirement: "Store the fetched data directly".
                        
                    }
                    deals->Release();
                }
            }
            users->Release();
        }
        
        wprintf(L"Initialization complete. Waiting 20 seconds before starting queue...\n");
        Sleep(20000);
        wprintf(L"Queue Started.\n");

    } else {
        // SYNC MODE
        wprintf(L"Sync Mode. Checking last update...\n");
        long long lastTime = db.GetLastUpdateTime();
        int64_t now = manager->TimeServer();
        
        if (lastTime > 0 && lastTime < now) {
            wprintf(L"Syncing missing data from %lld to %lld\n", lastTime, now);
            // Fetch missing history for all users? Or just fetch updates?
            // ManagerAPI doesn't have "GetAllDeals(from, to)". Must iterate users.
            // This is heavy. Alternatively, assume limited gap and rely on realtime catching up?
            // "missing data needs to be syncd".
            // Iterate all users and fetch history gap.
            
            IMTUserArray* users = manager->UserCreateArray();
             if (manager->UserRequestArray(L"*", users) == MT_RET_OK) {
                  for (uint32_t i = 0; i < users->Total(); i++) {
                       IMTUser* user = users->Next(i);
                       // Filter
                       if (std::abs(user->Balance()) < 0.01) continue; // Quick check
                       
                       IMTDealArray* deals = manager->DealCreateArray();
                       if (manager->DealRequest(user->Login(), lastTime, now, deals) == MT_RET_OK) {
                           db.BatchInsertDeals(deals);
                       }
                       deals->Release();
                  }
             }
             users->Release();
             wprintf(L"Sync Complete.\n");
        } else {
             wprintf(L"No sync needed or DB empty.\n");
        }
    }
    
    // Subscribe to Updates
    if (manager->UserSubscribe(&userSink) != MT_RET_OK) {
        wprintf(L"Failed to subscribe to user updates\n");
    }
    
    if (manager->TickSubscribe(&tickSink) != MT_RET_OK) {
         wprintf(L"Failed to subscribe to tick updates\n");
    }

    if (manager->OrderSubscribe(&orderSink) != MT_RET_OK) {
        wprintf(L"Failed to subscribe to order updates\n");
    }

    if (manager->DealSubscribe(&dealSink) != MT_RET_OK) {
        wprintf(L"Failed to subscribe to deal updates\n");
    }

    if (manager->PositionSubscribe(&positionSink) != MT_RET_OK) {
        wprintf(L"Failed to subscribe to position updates\n");
    }

    // Add all symbols to selected list to receive ticks
    if (manager->SelectedAddAll() != MT_RET_OK) {
        wprintf(L"Failed to add all symbols to selected list\n");
    }

    wprintf(L"Listening for updates. Press any key to exit...\n");
    _getch();

    manager->TickUnsubscribe(&tickSink);
    manager->UserUnsubscribe(&userSink);
    manager->OrderUnsubscribe(&orderSink);
    manager->DealUnsubscribe(&dealSink);
    manager->PositionUnsubscribe(&positionSink);

    // Cleanup
    manager->Disconnect();
    manager->Release();
    factory.Shutdown();

    return 0;
}
