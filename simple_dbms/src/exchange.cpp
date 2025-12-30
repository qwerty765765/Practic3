#include "exchange.h"
#include "database.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <ctime>
#include <cstdlib>
#include <algorithm>
#include <mutex>
#include <iomanip>

static User users[MAX_USERS];
static Lot lots[MAX_LOTS];
static Pair pairs[MAX_PAIRS];
static Order orders[MAX_ORDERS];

static int users_count = 0;
static int lots_count = 0;
static int pairs_count = 0;
static int orders_count = 0;
static int order_id_counter = 1;
static int user_id_counter = 1;
static int lot_id_counter = 1;
static int pair_id_counter = 1;

static std::mutex exchangeMutex;

// Генерация случайного ключа
void generateRandomKey(std::string& key) {
    const std::string charset = "abcdef0123456789";
    std::srand(static_cast<unsigned int>(std::time(nullptr)));
    key.clear();
    
    for (int i = 0; i < 32; i++) {
        int index = std::rand() % charset.length();
        key += charset[index];
    }
}

// Вспомогательные функции для конвертации
float stringToFloat(const std::string& str) {
    try {
        return std::stof(str);
    } catch (...) {
        return 0.0f;
    }
}

std::string floatToString(float value) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(4) << value;
    return oss.str();
}

std::string quantityToString(float value) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << value;
    return oss.str();
}

// Сохранение в вашу СУБД (таблица1)
int saveToDB(const std::string& type, const std::string& col1, const std::string& col2, const std::string& col3) {
    if (type.empty() || col1.empty()) {
        std::cout << "ERROR: saveToDB got empty parameters" << std::endl;
        return 0;
    }
    
    // Формируем SQL запрос - используем кириллические названия как в конфигурации
    std::ostringstream query;
    query << "INSERT INTO таблица1 (колонка1, колонка2, колонка3, колонка4) VALUES ('"
          << type << "', '"
          << col1 << "', '"
          << (col2.empty() ? "" : col2) << "', '"
          << (col3.empty() ? "" : col3) << "')";
    
    std::string query_str = query.str();
    std::cout << "SQL запрос: " << query_str << std::endl;
    
    int result = executeQuery(query_str.c_str());
    if (result) {
        std::cout << "✓ Успешно сохранено в БД: " << type << std::endl;
    } else {
        std::cout << "✗ Ошибка сохранения в БД: " << type << std::endl;
    }
    return result;
}

void createRemainingOrder(Order* original_order, float remaining_quantity, float original_price) {
    if (remaining_quantity <= 0.001f) return;
    
    if (orders_count >= MAX_ORDERS) {
        std::cout << "Достигнут максимальный лимит ордеров" << std::endl;
        return;
    }
    
    // Создаем новый ID для остатка
    std::string new_order_id = std::to_string(order_id_counter);
    
    // Создаем новый ордер с остатком
    Order* remaining_order = &orders[orders_count];
    remaining_order->order_id = new_order_id;
    remaining_order->user_id = original_order->user_id;
    remaining_order->pair_id = original_order->pair_id;
    remaining_order->quantity = remaining_quantity;
    remaining_order->price = original_price;
    remaining_order->type = original_order->type;
    remaining_order->closed = "";
    
    // Сохраняем новый ордер в БД
    std::string qty_str = quantityToString(remaining_quantity);
    std::string price_str = floatToString(original_price);
    
    std::ostringstream order_data;
    order_data << original_order->pair_id << "|" 
               << qty_str << "|" 
               << price_str << "|" 
               << original_order->type;
    
    saveToDB("order", new_order_id, original_order->user_id, order_data.str());
    
    std::cout << "✓ Создан новый ордер для остатка: ID " << new_order_id 
              << ", кол-во " << remaining_quantity 
              << ", цена " << original_price << std::endl;
    
    // Увеличиваем счетчики
    orders_count++;
    order_id_counter++;
}

// Загрузка конфигурации
int parseJSONConfig(const std::string& configFile) {
    std::cout << "Загрузка конфигурации биржи..." << std::endl;
    
    // Создаем стандартные лоты
    lots_count = 5;
    
    // RUB
    lots[0].lot_id = std::to_string(lot_id_counter++);
    lots[0].name = "RUB";
    
    // USD
    lots[1].lot_id = std::to_string(lot_id_counter++);
    lots[1].name = "USD";
    
    // BTC
    lots[2].lot_id = std::to_string(lot_id_counter++);
    lots[2].name = "BTC";
    
    // ETH
    lots[3].lot_id = std::to_string(lot_id_counter++);
    lots[3].name = "ETH";
    
    // USDT
    lots[4].lot_id = std::to_string(lot_id_counter++);
    lots[4].name = "USDT";
    
    // Сохраняем лоты в БД
    for (int i = 0; i < lots_count; i++) {
        std::cout << "Сохранение лота " << lots[i].name << " в БД..." << std::endl;
        saveToDB("lot", lots[i].lot_id, lots[i].name, "");
    }
    
    // Создаем пары (каждый с каждым)
    for (int i = 0; i < lots_count; i++) {
        for (int j = 0; j < lots_count; j++) {
            if (i != j) {
                pairs[pairs_count].pair_id = std::to_string(pair_id_counter++);
                pairs[pairs_count].first_lot_id = lots[i].lot_id;
                pairs[pairs_count].second_lot_id = lots[j].lot_id;
                
                // Сохраняем в БД
                std::cout << "Сохранение пары " << pairs[pairs_count].pair_id 
                          << " (" << lots[i].name << "/" << lots[j].name << ") в БД..." << std::endl;
                saveToDB("pair", pairs[pairs_count].pair_id, lots[i].lot_id, lots[j].lot_id);
                
                std::cout << "Создана пара: " << pairs[pairs_count].pair_id
                          << " (" << lots[i].name << "/" << lots[j].name << ")" << std::endl;
                
                pairs_count++;
            }
        }
    }
    
    return 1;
}

int initializeExchange(const std::string& configFile) {
    std::lock_guard<std::mutex> lock(exchangeMutex);
    
    std::cout << "========================================" << std::endl;
    std::cout << "   ЗАПУСК БИРЖИ КРИПТОВАЛЮТ" << std::endl;
    std::cout << "========================================" << std::endl;
    
    // Инициализация счетчиков
    users_count = 0;
    lots_count = 0;
    pairs_count = 0;
    orders_count = 0;
    order_id_counter = 1;
    user_id_counter = 1;
    lot_id_counter = 1;
    pair_id_counter = 1;
    
    // Загружаем данные из CSV
    std::cout << "0. Загрузка данных из CSV..." << std::endl;
    loadDataFromCSV();
    
    // Если данные из CSV не загрузились, создаем стандартные
    if (lots_count == 0) {
        // 1. Создаем стандартные лоты
        std::cout << "1. Инициализация валют..." << std::endl;
        
        std::vector<std::string> lot_names = {"RUB", "USD", "BTC", "ETH", "USDT"};
        
        for (size_t i = 0; i < lot_names.size(); i++) {
            std::string lot_id = std::to_string(i + 1);
            
            lots[lots_count].lot_id = lot_id;
            lots[lots_count].name = lot_names[i];
            
            // Сохраняем в БД
            std::cout << "Сохранение лота " << lot_names[i] << " в БД..." << std::endl;
            saveToDB("lot", lot_id, lot_names[i], "");
            
            lots_count++;
            
            std::cout << "   ✓ Валюта: " << lot_names[i] << " (ID: " << lot_id << ")" << std::endl;
        }
        
        // Обновляем счетчик ID лотов
        lot_id_counter = lots_count + 1;
    } else {
        std::cout << "1. Валюты загружены из CSV: " << lots_count << " лотов" << std::endl;
    }
    
    if (pairs_count == 0) {
        // 2. Создаем все возможные пары (каждый с каждым)
        std::cout << "2. Создание торговых пар..." << std::endl;
        
        // Создаем все пары (каждый лот с каждым, кроме себя)
        for (int i = 0; i < lots_count; i++) {
            for (int j = 0; j < lots_count; j++) {
                if (i != j) {
                    std::string pair_id = std::to_string(pair_id_counter++);
                    
                    pairs[pairs_count].pair_id = pair_id;
                    pairs[pairs_count].first_lot_id = lots[i].lot_id;
                    pairs[pairs_count].second_lot_id = lots[j].lot_id;
                    
                    // Сохраняем пару в БД
                    std::cout << "Сохранение пары " << pair_id 
                              << " (" << lots[i].name << "/" << lots[j].name << ") в БД..." << std::endl;
                    saveToDB("pair", pair_id, lots[i].lot_id, lots[j].lot_id);
                    
                    pairs_count++;
                    
                    std::cout << "   ✓ Пара " << pair_id << ": " 
                              << lots[i].name << "/" << lots[j].name << std::endl;
                }
            }
        }
    } else {
        std::cout << "2. Пары загружены из CSV: " << pairs_count << " пар" << std::endl;
    }
    
    std::cout << "========================================" << std::endl;
    std::cout << "✓ БИРЖА ГОТОВА К РАБОТЕ" << std::endl;
    std::cout << "  Всего лотов: " << lots_count << std::endl;
    std::cout << "  Всего пар: " << pairs_count << std::endl;
    std::cout << "  Примеры пар (первые 5):" << std::endl;
    
    for (int i = 0; i < pairs_count && i < 5; i++) {
        // Находим имена лотов
        std::string first_name = "?";
        std::string second_name = "?";
        for (int j = 0; j < lots_count; j++) {
            if (lots[j].lot_id == pairs[i].first_lot_id) {
                first_name = lots[j].name;
            }
            if (lots[j].lot_id == pairs[i].second_lot_id) {
                second_name = lots[j].name;
            }
        }
        std::cout << "  " << pairs[i].pair_id << " - " << first_name << "/" << second_name << std::endl;
    }
    if (pairs_count > 5) {
        std::cout << "  ... и еще " << (pairs_count - 5) << " пар" << std::endl;
    }
    std::cout << "========================================" << std::endl;
    
    return 1;
}

int findUserByKey(const std::string& key, User** user) {
    for (int i = 0; i < users_count; i++) {
        if (users[i].key == key) {
            *user = &users[i];
            return 1;
        }
    }
    return 0;
}

// Функция для исполнения ордеров (мэтчинг)
void executeTrade(Order* buy_order, Order* sell_order, float quantity, float price) {
    std::cout << "\n════════════════════════════════════════" << std::endl;
    std::cout << "  ИСПОЛНЕНИЕ СДЕЛКИ" << std::endl;
    std::cout << "════════════════════════════════════════" << std::endl;
    
    // Находим пользователей
    User* buyer = nullptr;
    User* seller = nullptr;
    
    for (int i = 0; i < users_count; i++) {
        if (users[i].user_id == buy_order->user_id) {
            buyer = &users[i];
        }
        if (users[i].user_id == sell_order->user_id) {
            seller = &users[i];
        }
        if (buyer && seller) break;
    }
    
    if (!buyer || !seller) {
        std::cout << "Ошибка: не найден покупатель или продавец" << std::endl;
        return;
    }
    
    // Находим пару
    Pair* pair = nullptr;
    for (int i = 0; i < pairs_count; i++) {
        if (pairs[i].pair_id == buy_order->pair_id) {
            pair = &pairs[i];
            break;
        }
    }
    
    if (!pair) {
        std::cout << "Ошибка: не найдена пара" << std::endl;
        return;
    }
    
    // Находим лоты
    int first_lot_index = -1;
    int second_lot_index = -1;
    std::string first_lot_name = "?";
    std::string second_lot_name = "?";
    
    for (int i = 0; i < lots_count; i++) {
        if (lots[i].lot_id == pair->first_lot_id) {
            first_lot_index = i;
            first_lot_name = lots[i].name;
        }
        if (lots[i].lot_id == pair->second_lot_id) {
            second_lot_index = i;
            second_lot_name = lots[i].name;
        }
    }
    
    if (first_lot_index == -1 || second_lot_index == -1) {
        std::cout << "Ошибка: не найдены лоты" << std::endl;
        return;
    }
    
    float amount = quantity * price;
    
    std::cout << "Покупатель: " << buyer->username << " (ID: " << buyer->user_id << ")" << std::endl;
    std::cout << "Продавец: " << seller->username << " (ID: " << seller->user_id << ")" << std::endl;
    std::cout << "Пара: " << first_lot_name << "/" << second_lot_name << " (ID пары: " << pair->pair_id << ")" << std::endl;
    std::cout << "Количество: " << quantity << " " << first_lot_name << std::endl;
    std::cout << "Цена: " << price << " " << second_lot_name << " за 1 " << first_lot_name << std::endl;
    std::cout << "Сумма: " << amount << " " << second_lot_name << std::endl;
    
    // Балансы ДО сделки
    std::cout << "\nБалансы ДО сделки:" << std::endl;
    std::cout << "Покупатель " << buyer->username << ": " 
              << buyer->balances[first_lot_index] << " " << first_lot_name << ", "
              << buyer->balances[second_lot_index] << " " << second_lot_name << std::endl;
    std::cout << "Продавец " << seller->username << ": "
              << seller->balances[first_lot_index] << " " << first_lot_name << ", "
              << seller->balances[second_lot_index] << " " << second_lot_name << std::endl;
    
    // ПРАВИЛЬНЫЙ РАСЧЕТ:
    // Покупатель покупает first_lot (валюта продажи) за second_lot (валюта оплаты)
    // Продавец продает first_lot за second_lot
    
    // 1. Покупатель отдает second_lot (деньги) и получает first_lot (валюту)
    // 2. Продавец отдает first_lot (валюту) и получает second_lot (деньги)
    
    // Передаем валюту (first_lot)
    buyer->balances[first_lot_index] += quantity;      // Покупатель получает валюту
    seller->balances[first_lot_index] -= quantity;     // Продавец отдает валюту
    
    // Передаем деньги (second_lot)
    buyer->balances[second_lot_index] -= amount;       // Покупатель платит деньги
    seller->balances[second_lot_index] += amount;      // Продавец получает деньги
    
    // Балансы ПОСЛЕ сделки
    std::cout << "\nБалансы ПОСЛЕ сделки:" << std::endl;
    std::cout << "Покупатель " << buyer->username << ": " 
              << buyer->balances[first_lot_index] << " " << first_lot_name << ", "
              << buyer->balances[second_lot_index] << " " << second_lot_name << std::endl;
    std::cout << "Продавец " << seller->username << ": "
              << seller->balances[first_lot_index] << " " << first_lot_name << ", "
              << seller->balances[second_lot_index] << " " << second_lot_name << std::endl;
    
    // Сохраняем изменения балансов в БД
    std::string buyer_first_balance = quantityToString(buyer->balances[first_lot_index]);
    std::string buyer_second_balance = quantityToString(buyer->balances[second_lot_index]);
    std::string seller_first_balance = quantityToString(seller->balances[first_lot_index]);
    std::string seller_second_balance = quantityToString(seller->balances[second_lot_index]);
    
    saveToDB("balance", buyer->user_id, pair->first_lot_id, buyer_first_balance);
    saveToDB("balance", buyer->user_id, pair->second_lot_id, buyer_second_balance);
    saveToDB("balance", seller->user_id, pair->first_lot_id, seller_first_balance);
    saveToDB("balance", seller->user_id, pair->second_lot_id, seller_second_balance);
    
    std::cout << "\nИтого:" << std::endl;
    std::cout << "Покупатель " << buyer->username << ": +" << quantity << " " << first_lot_name 
              << ", -" << amount << " " << second_lot_name << std::endl;
    std::cout << "Продавец " << seller->username << ": -" << quantity << " " << first_lot_name 
              << ", +" << amount << " " << second_lot_name << std::endl;
    std::cout << "════════════════════════════════════════\n" << std::endl;
}

// Функция для обновления ордера в БД (закрытие ордера)
void updateOrderInDB(Order* order) {
    std::cout << "Обновление ордера " << order->order_id << " в БД..." << std::endl;
    
    // Преобразуем данные
    std::string qty_str = quantityToString(order->quantity);
    std::string price_str = floatToString(order->price);
    
    std::ostringstream order_data;
    order_data << order->pair_id << "|" 
               << qty_str << "|" 
               << price_str << "|" 
               << order->type << "|" 
               << order->closed;
    
    std::cout << "Ордер обновлен в памяти: ID " << order->order_id 
              << ", данные: " << order_data.str() << std::endl;
}

void matchOrders(Order* new_order) {
    std::lock_guard<std::mutex> lock(exchangeMutex);
    
    std::cout << "\n════════════════════════════════════════" << std::endl;
    std::cout << "  ПОИСК ВСТРЕЧНЫХ ОРДЕРОВ" << std::endl;
    std::cout << "════════════════════════════════════════" << std::endl;
    
    // Сохраняем оригинальные значения нового ордера
    float original_new_qty = new_order->quantity;
    float original_new_price = new_order->price;
    std::string original_new_id = new_order->order_id;
    std::string original_new_type = new_order->type;
    std::string original_new_user_id = new_order->user_id;
    
    std::cout << "Новый ордер: ID " << original_new_id 
              << ", тип " << original_new_type 
              << ", кол-во " << original_new_qty 
              << ", цена " << original_new_price << std::endl;
    
    int i = 0;
    float total_executed = 0;
    
    while (i < orders_count && new_order->quantity > 0.001f) {
        Order* existing_order = &orders[i];
        
        // Пропускаем закрытые ордера и тот же самый ордер
        if (!existing_order->closed.empty() || 
            existing_order->order_id == new_order->order_id ||
            existing_order->pair_id != new_order->pair_id) {
            i++;
            continue;
        }
        
        // Проверяем совместимость типов
        bool can_match = false;
        Order* buy_order = nullptr;
        Order* sell_order = nullptr;
        
        if (new_order->type == "buy" && existing_order->type == "sell") {
            if (new_order->price >= existing_order->price) {
                can_match = true;
                buy_order = new_order;
                sell_order = existing_order;
            }
        } else if (new_order->type == "sell" && existing_order->type == "buy") {
            if (new_order->price <= existing_order->price) {
                can_match = true;
                buy_order = existing_order;
                sell_order = new_order;
            }
        }
        
        if (can_match && buy_order && sell_order) {
            std::cout << "\nНАЙДЕН ВСТРЕЧНЫЙ ОРДЕР!" << std::endl;
            
            // Определяем количество для сделки
            float trade_quantity = (buy_order->quantity < sell_order->quantity) ? 
                                   buy_order->quantity : sell_order->quantity;
            float trade_price = sell_order->price;  // Цена продавца
            
            std::cout << "Сделка: " << trade_quantity << " по цене " << trade_price << std::endl;
            
            // Исполняем сделку
            executeTrade(buy_order, sell_order, trade_quantity, trade_price);
            
            // Обновляем остатки
            buy_order->quantity -= trade_quantity;
            sell_order->quantity -= trade_quantity;
            
            // Время для закрытия
            time_t now = time(nullptr);
            
            // Закрываем ордера, если они полностью исполнены
            if (sell_order->quantity <= 0.001f) {
                sell_order->closed = std::to_string(now);
                std::cout << "Ордер продавца " << sell_order->order_id << " закрыт" << std::endl;
            }
            
            if (buy_order->quantity <= 0.001f) {
                buy_order->closed = std::to_string(now);
                std::cout << "Ордер покупателя " << buy_order->order_id << " полностью исполнен" << std::endl;
            } else {
                std::cout << "Ордер покупателя " << buy_order->order_id 
                          << " частично исполнен, осталось " << buy_order->quantity << std::endl;
            }
            
            // Запоминаем, сколько исполнено для нового ордера
            if (buy_order->order_id == original_new_id || sell_order->order_id == original_new_id) {
                total_executed += trade_quantity;
            }
            
            // Если новый ордер полностью исполнен, выходим
            if (new_order->quantity <= 0.001f) {
                break;
            }
        }
        
        i++;
    }
    
    // Если это buy-ордер и он частично исполнен, создаем новый ордер для остатка
    if (original_new_type == "buy" && total_executed > 0.001f && 
        total_executed < original_new_qty - 0.001f) {
        
        float remaining_qty = original_new_qty - total_executed;
        
        if (remaining_qty > 0.001f) {
            std::cout << "\n=== СОЗДАНИЕ ОРДЕРА ДЛЯ ОСТАТКА ===" << std::endl;
            std::cout << "Оригинальный ордер: " << original_new_qty << std::endl;
            std::cout << "Исполнено: " << total_executed << std::endl;
            std::cout << "Остаток: " << remaining_qty << " по цене " << original_new_price << std::endl;
            
            // Находим оригинальный ордер в массиве
            Order* original_order_in_array = nullptr;
            for (int j = 0; j < orders_count; j++) {
                if (orders[j].order_id == original_new_id) {
                    original_order_in_array = &orders[j];
                    break;
                }
            }
            
            if (original_order_in_array) {
                // Закрываем оригинальный ордер (он исполнен частично)
                time_t now = time(nullptr);
                original_order_in_array->closed = std::to_string(now);
                
                // Создаем новый ордер для остатка
                if (orders_count < MAX_ORDERS) {
                    std::string new_order_id = std::to_string(order_id_counter++);
                    
                    Order* remaining_order = &orders[orders_count];
                    remaining_order->order_id = new_order_id;
                    remaining_order->user_id = original_order_in_array->user_id;
                    remaining_order->pair_id = original_order_in_array->pair_id;
                    remaining_order->quantity = remaining_qty;
                    remaining_order->price = original_new_price;  // Оригинальная цена
                    remaining_order->type = "buy";
                    remaining_order->closed = "";
                    
                    // Сохраняем новый ордер в БД
                    std::string qty_str = quantityToString(remaining_qty);
                    std::string price_str = floatToString(original_new_price);
                    
                    std::ostringstream order_data;
                    order_data << original_order_in_array->pair_id << "|" 
                               << qty_str << "|" 
                               << price_str << "|buy";
                    
                    saveToDB("order", new_order_id, original_order_in_array->user_id, order_data.str());
                    
                    std::cout << "✓ Создан новый ордер для остатка: ID " << new_order_id 
                              << ", кол-во " << remaining_qty 
                              << ", цена " << original_new_price << std::endl;
                    
                    orders_count++;
                }
            }
        }
    }
    
    std::cout << "════════════════════════════════════════\n" << std::endl;
}

int createUser(const std::string& username, std::string& key) {
    std::lock_guard<std::mutex> lock(exchangeMutex);
    
    if (users_count >= MAX_USERS) {
        return 0;
    }
    
    // Генерируем ID
    std::string user_id = std::to_string(user_id_counter++);
    
    // Генерируем ключ
    generateRandomKey(key);
    
    // Сохраняем пользователя
    User* user = &users[users_count];
    user->user_id = user_id;
    user->username = username;
    user->key = key;
    
    // Инициализируем балансы (1000 каждого лота)
    for (int i = 0; i < lots_count; i++) {
        user->balances[i] = 1000.0f;
        
        // Сохраняем баланс в БД
        std::string balance_str = quantityToString(1000.0f);
        saveToDB("balance", user_id, lots[i].lot_id, balance_str);
    }
    
    // Сохраняем пользователя в БД
    saveToDB("user", user_id, username, key);
    
    std::cout << "✓ Создан пользователь: " << username 
              << " (ID: " << user_id << ", ключ: " << key << ")" << std::endl;
    
    users_count++;
    return 1;
}

int createOrder(const std::string& user_key, const std::string& pair_id, const std::string& quantity, 
                const std::string& price, const std::string& type, std::string& order_id) {
    
    // 1. Поиск пользователя
    User* user = nullptr;
    {
        std::lock_guard<std::mutex> lock(exchangeMutex);
        for (int i = 0; i < users_count; i++) {
            if (users[i].key == user_key) {
                user = &users[i];
                break;
            }
        }
    }
    
    if (!user) {
        std::cout << "Пользователь не найден" << std::endl;
        return 0;
    }
    
    if (type != "buy" && type != "sell") {
        std::cout << "Неверный тип ордера" << std::endl;
        return 0;
    }
    
    float qty = stringToFloat(quantity);
    float prc = stringToFloat(price);
    
    if (qty <= 0 || prc <= 0) {
        std::cout << "Неверные параметры ордера" << std::endl;
        return 0;
    }
    
    std::cout << "Создание ордера: type=" << type 
              << ", pair_id=" << pair_id 
              << ", quantity=" << quantity 
              << ", price=" << price << std::endl;
    
    // 2. Поиск пары
    Pair* pair = nullptr;
    {
        std::lock_guard<std::mutex> lock(exchangeMutex);
        for (int i = 0; i < pairs_count; i++) {
            if (pairs[i].pair_id == pair_id) {
                pair = &pairs[i];
                break;
            }
        }
    }
    
    if (!pair) {
        std::cout << "Пара с ID '" << pair_id << "' не найдена!" << std::endl;
        return 0;
    }
    
    // 3. Поиск лотов
    Lot* first_lot = nullptr;
    Lot* second_lot = nullptr;
    
    {
        std::lock_guard<std::mutex> lock(exchangeMutex);
        for (int i = 0; i < lots_count; i++) {
            if (lots[i].lot_id == pair->first_lot_id) {
                first_lot = &lots[i];
            }
            if (lots[i].lot_id == pair->second_lot_id) {
                second_lot = &lots[i];
            }
        }
    }
    
    if (!first_lot || !second_lot) {
        std::cout << "Лоты не найдены" << std::endl;
        return 0;
    }
    
    // 4. Проверка баланса (без списания!)
    float needed = 0;
    int lot_index = -1;
    
    {
        std::lock_guard<std::mutex> lock(exchangeMutex);
        
        if (type == "buy") {
            needed = qty * prc;
            
            // Находим индекс второй валюты (валюта оплаты)
            for (int i = 0; i < lots_count; i++) {
                if (lots[i].lot_id == second_lot->lot_id) {
                    lot_index = i;
                    break;
                }
            }
            
            // ТОЛЬКО проверяем баланс, НЕ списываем!
            if (user->balances[lot_index] < needed) {
                std::cout << "Недостаточно средств. Нужно: " << needed 
                          << ", есть: " << user->balances[lot_index] << std::endl;
                return 0;
            }
            
            std::cout << "Средства доступны: " << needed << " " << second_lot->name << std::endl;
            
        } else {
            needed = qty;
            
            // Находим индекс первой валюты (валюта продажи)
            for (int i = 0; i < lots_count; i++) {
                if (lots[i].lot_id == first_lot->lot_id) {
                    lot_index = i;
                    break;
                }
            }
            
            // ТОЛЬКО проверяем баланс, НЕ списываем!
            if (user->balances[lot_index] < needed) {
                std::cout << "Недостаточно средств. Нужно: " << needed 
                          << ", есть: " << user->balances[lot_index] << std::endl;
                return 0;
            }
            
            std::cout << "Средства доступны: " << needed << " " << first_lot->name << std::endl;
        }
        
        // Создаем ордер (без списания средств!)
        if (orders_count >= MAX_ORDERS) {
            std::cout << "Достигнут лимит ордеров" << std::endl;
            return 0;
        }
        
        // Генерируем ID
        std::string order_id_str = std::to_string(order_id_counter++);
        order_id = order_id_str;
        
        // Заполняем данные ордера
        Order* order = &orders[orders_count];
        order->order_id = order_id_str;
        order->user_id = user->user_id;
        order->pair_id = pair_id;
        order->quantity = qty;
        order->price = prc;
        order->type = type;
        order->closed = "";
        
        // Сохраняем в БД
        std::string qty_str = quantityToString(qty);
        std::string price_str = floatToString(prc);
        
        std::ostringstream order_data;
        order_data << pair_id << "|" 
                   << qty_str << "|" 
                   << price_str << "|" 
                   << type;
        
        saveToDB("order", order_id_str, user->user_id, order_data.str());
        
        std::cout << "✓ Создан ордер: " << order_id_str 
                  << " (тип: " << type 
                  << ", кол-во: " << qty_str 
                  << ", цена: " << price_str << ")" << std::endl;
        
        orders_count++;
    }
    
    // 5. Мэтчинг
    Order* created_order = nullptr;
    {
        std::lock_guard<std::mutex> lock(exchangeMutex);
        for (int i = 0; i < orders_count; i++) {
            if (orders[i].order_id == order_id) {
                created_order = &orders[i];
                break;
            }
        }
    }
    
    if (created_order) {
        matchOrders(created_order);
    }
    
    return 1;
}

void loadDataFromCSV() {
    std::cout << "Загрузка данных из базы данных..." << std::endl;
    
    std::ifstream csv_file("Схема 1/таблица1/1.csv");
    if (!csv_file.is_open()) {
        std::cout << "Не могу открыть CSV файл" << std::endl;
        return;
    }
    
    std::string line;
    int line_num = 0;
    
    while (std::getline(csv_file, line)) {
        line_num++;
        
        // Пропускаем пустые строки
        if (line.empty()) {
            continue;
        }
        
        // Пропускаем строку с заголовками
        if (line.find("pk,колонка1,колонка2,колонка3,колонка4") != std::string::npos) {
            continue;
        }
        
        // Парсинг CSV
        std::vector<std::string> tokens;
        std::stringstream ss(line);
        std::string token;
        
        while (std::getline(ss, token, ',')) {
            tokens.push_back(token);
        }
        
        if (tokens.size() < 5) {
            continue;
        }
        
        if (tokens[1] == "lot") {
            if (lots_count >= MAX_LOTS) {
                continue;
            }
            
            lots[lots_count].lot_id = tokens[2];
            lots[lots_count].name = tokens[3];
            lots_count++;
        }
        else if (tokens[1] == "pair") {
            if (pairs_count >= MAX_PAIRS) {
                continue;
            }
            
            pairs[pairs_count].pair_id = tokens[2];
            pairs[pairs_count].first_lot_id = tokens[3];
            pairs[pairs_count].second_lot_id = tokens[4];
            pairs_count++;
        }
        else if (tokens[1] == "user") {
            if (users_count >= MAX_USERS) {
                continue;
            }
            
            users[users_count].user_id = tokens[2];
            users[users_count].username = tokens[3];
            users[users_count].key = tokens[4];
            
            // Инициализируем балансы
            for (int i = 0; i < MAX_LOTS; i++) {
                users[users_count].balances[i] = 0.0f;
            }
            
            users_count++;
        }
        else if (tokens[1] == "balance") {
            std::string user_id = tokens[2];
            std::string lot_id = tokens[3];
            float quantity = stringToFloat(tokens[4]);
            
            // Находим пользователя и обновляем баланс
            for (int i = 0; i < users_count; i++) {
                if (users[i].user_id == user_id) {
                    // Находим индекс лота
                    for (int j = 0; j < lots_count; j++) {
                        if (lots[j].lot_id == lot_id) {
                            users[i].balances[j] = quantity;
                            break;
                        }
                    }
                    break;
                }
            }
        }
        else if (tokens[1] == "order") {
            if (orders_count >= MAX_ORDERS) {
                continue;
            }
            
            orders[orders_count].order_id = tokens[2];
            orders[orders_count].user_id = tokens[3];
            
            // Парсим данные ордера (pair_id|quantity|price|type|closed)
            std::string order_data = tokens[4];
            std::vector<std::string> order_tokens;
            std::stringstream order_ss(order_data);
            std::string order_token;
            
            while (std::getline(order_ss, order_token, '|')) {
                order_tokens.push_back(order_token);
            }
            
            if (order_tokens.size() >= 4) {
                orders[orders_count].pair_id = order_tokens[0];
                orders[orders_count].quantity = stringToFloat(order_tokens[1]);
                orders[orders_count].price = stringToFloat(order_tokens[2]);
                orders[orders_count].type = order_tokens[3];
                
                if (order_tokens.size() >= 5) {
                    orders[orders_count].closed = order_tokens[4];
                } else {
                    orders[orders_count].closed = "";
                }
            }
            
            orders_count++;
        }
    }
    
    csv_file.close();
    
    std::cout << "Загрузка завершена:" << std::endl;
    std::cout << "  Лотов: " << lots_count << std::endl;
    std::cout << "  Пар: " << pairs_count << std::endl;
    std::cout << "  Пользователей: " << users_count << std::endl;
    std::cout << "  Ордеров: " << orders_count << std::endl;
}

int deleteOrder(const std::string& user_key, const std::string& order_id) {
    std::lock_guard<std::mutex> lock(exchangeMutex);
    
    // Находим пользователя
    User* user = nullptr;
    for (int i = 0; i < users_count; i++) {
        if (users[i].key == user_key) {
            user = &users[i];
            break;
        }
    }
    
    if (!user) {
        return 0;
    }
    
    // Находим ордер
    for (int i = 0; i < orders_count; i++) {
        if (orders[i].order_id == order_id && 
            orders[i].user_id == user->user_id &&
            orders[i].closed.empty()) {
            
            // Возвращаем зарезервированные средства
            Pair* pair = nullptr;
            for (int j = 0; j < pairs_count; j++) {
                if (pairs[j].pair_id == orders[i].pair_id) {
                    pair = &pairs[j];
                    break;
                }
            }
            
            if (pair) {
                float amount_to_return = 0;
                int lot_index = -1;
                
                if (orders[i].type == "buy") {
                    amount_to_return = orders[i].quantity * orders[i].price;
                    
                    // Находим индекс второй валюты
                    for (int j = 0; j < lots_count; j++) {
                        if (lots[j].lot_id == pair->second_lot_id) {
                            lot_index = j;
                            break;
                        }
                    }
                } else {
                    amount_to_return = orders[i].quantity;
                    
                    // Находим индекс первой валюты
                    for (int j = 0; j < lots_count; j++) {
                        if (lots[j].lot_id == pair->first_lot_id) {
                            lot_index = j;
                            break;
                        }
                    }
                }
                
                if (lot_index != -1) {
                    user->balances[lot_index] += amount_to_return;
                    
                    // Обновляем баланс в БД
                    std::string balance_str = quantityToString(user->balances[lot_index]);
                    std::string lot_id_to_update = (orders[i].type == "buy") ? 
                                   pair->second_lot_id : pair->first_lot_id;
                    saveToDB("balance", user->user_id, lot_id_to_update, balance_str);
                    
                    std::cout << "Возвращено " << amount_to_return << " на баланс пользователя" << std::endl;
                }
            }
            
            // Помечаем как удаленный
            time_t now = time(nullptr);
            orders[i].closed = std::to_string(now);
            
            // Обновляем в БД
            std::ostringstream update_query;
            std::string qty_str = quantityToString(orders[i].quantity);
            std::string price_str = floatToString(orders[i].price);
            
            std::ostringstream order_data;
            order_data << orders[i].pair_id << "|" 
                       << qty_str << "|" << price_str << "|" 
                       << orders[i].type << "|" << orders[i].closed;
            
            update_query << "UPDATE таблица1 SET колонка4 = '" << order_data.str()
                         << "' WHERE колонка1 = 'order' AND колонка2 = '" << order_id << "'";
            
            executeQuery(update_query.str().c_str());
            
            std::cout << "Ордер удален: " << order_id << std::endl;
            
            return 1;
        }
    }
    
    return 0;
}

std::string getOrdersList() {
    std::lock_guard<std::mutex> lock(exchangeMutex);
    
    std::ostringstream buffer;
    buffer << "[\n";
    
    bool first = true;
    for (int i = 0; i < orders_count; i++) {
        if (!first) {
            buffer << ",\n";
        }
        first = false;
        
        std::string qty_str = quantityToString(orders[i].quantity);
        std::string price_str = floatToString(orders[i].price);
        std::string closed_str = orders[i].closed.empty() ? "" : orders[i].closed;
        
        buffer << "  {\n"
               << "    \"order_id\": \"" << orders[i].order_id << "\",\n"
               << "    \"user_id\": \"" << orders[i].user_id << "\",\n"
               << "    \"pair_id\": \"" << orders[i].pair_id << "\",\n"
               << "    \"quantity\": \"" << qty_str << "\",\n"
               << "    \"price\": \"" << price_str << "\",\n"
               << "    \"type\": \"" << orders[i].type << "\",\n"
               << "    \"closed\": \"" << closed_str << "\"\n"
               << "  }";
    }
    
    buffer << "\n]\n";
    return buffer.str();
}

std::string getLotsList() {
    std::lock_guard<std::mutex> lock(exchangeMutex);
    
    std::ostringstream buffer;
    buffer << "[\n";
    
    for (int i = 0; i < lots_count; i++) {
        if (i > 0) {
            buffer << ",\n";
        }
        
        buffer << "  {\n"
               << "    \"lot_id\": " << lots[i].lot_id << ",\n"
               << "    \"name\": \"" << lots[i].name << "\"\n"
               << "  }";
    }
    
    buffer << "\n]\n";
    return buffer.str();
}

std::string getPairsList() {
    std::lock_guard<std::mutex> lock(exchangeMutex);
    
    std::ostringstream buffer;
    buffer << "[\n";
    
    for (int i = 0; i < pairs_count; i++) {
        if (i > 0) {
            buffer << ",\n";
        }
        
        buffer << "  {\n"
               << "    \"pair_id\": " << pairs[i].pair_id << ",\n"
               << "    \"first_lot_id\": " << pairs[i].first_lot_id << ",\n"
               << "    \"second_lot_id\": " << pairs[i].second_lot_id << "\n"
               << "  }";
    }
    
    buffer << "\n]\n";
    return buffer.str();
}

std::string getUserBalance(const std::string& user_key) {
    std::lock_guard<std::mutex> lock(exchangeMutex);
    
    // Находим пользователя
    User* user = nullptr;
    for (int i = 0; i < users_count; i++) {
        if (users[i].key == user_key) {
            user = &users[i];
            break;
        }
    }
    
    if (!user) {
        return "[]";
    }
    
    std::ostringstream buffer;
    buffer << "[\n";
    
    bool first = true;
    for (int i = 0; i < lots_count; i++) {
        if (user->balances[i] > 0.001f) {
            if (!first) {
                buffer << ",\n";
            }
            first = false;
            
            std::string qty_str = quantityToString(user->balances[i]);
            
            buffer << "  {\n"
                   << "    \"lot_id\": " << lots[i].lot_id << ",\n"
                   << "    \"quantity\": \"" << qty_str << "\"\n"
                   << "  }";
        }
    }
    
    buffer << "\n]\n";
    return buffer.str();
}

void cleanupExchange() {
    std::cout << "Очистка ресурсов биржи..." << std::endl;
    std::cout << "Ресурсы биржи освобождены" << std::endl;
}
