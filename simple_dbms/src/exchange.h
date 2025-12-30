#ifndef EXCHANGE_H
#define EXCHANGE_H

#include <string>
#include <vector>
#include <mutex>

constexpr int MAX_USERS = 1000;
constexpr int MAX_LOTS = 100;
constexpr int MAX_PAIRS = 1000;
constexpr int MAX_ORDERS = 10000;

struct User {
    std::string user_id;
    std::string username;
    std::string key;
    float balances[MAX_LOTS];
};

struct Lot {
    std::string lot_id;
    std::string name;
};

struct Pair {
    std::string pair_id;
    std::string first_lot_id;
    std::string second_lot_id;
};

struct Order {
    std::string order_id;
    std::string user_id;
    std::string pair_id;
    float quantity;
    float price;
    std::string type;
    std::string closed;
};

// Функции биржи
int initializeExchange(const std::string& configFile);
int createUser(const std::string& username, std::string& key);
int createOrder(const std::string& user_key, const std::string& pair_id, const std::string& quantity, 
                const std::string& price, const std::string& type, std::string& order_id);
int deleteOrder(const std::string& user_key, const std::string& order_id);
std::string getOrdersList();
std::string getLotsList();
std::string getPairsList();
std::string getUserBalance(const std::string& user_key);
void cleanupExchange();
void loadDataFromCSV();
void createRemainingOrder(Order* original_order, float remaining_quantity, float original_price);

#endif 
