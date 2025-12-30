#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include "database.h"
#include "network_server.h"
#include "exchange.h"
#include "http_server.h"

// Глобальный указатель на сервер для обработки сигналов
static NetworkServer* globalServer = nullptr;

// Обработчик сигналов (Ctrl+C)
void signalHandler(int signum) {
    printf("\nПолучен сигнал %d\n", signum);
    if (globalServer != nullptr && globalServer->isRunning()) {
        printf("Остановка сервера...\n");
        globalServer->stop();
    }
    printf("Завершение работы...\n");
    cleanupDatabase();
    exit(signum);
}

void showMainMenu() {
    printf("\n========================================\n");
    printf("        ПРОСТАЯ СУБД\n");
    printf("========================================\n");
    printf("1. Консольный режим (локальная работа)\n");
    printf("2. Сетевой режим (запуск TCP сервера)\n");
    printf("3. Режим биржи криптовалют (HTTP API)\n");
    printf("4. Выход из программы\n");
    printf("========================================\n");
    printf("Выберите режим работы: ");
}

void showConsoleMenu() {
    printf("\n--- КОНСОЛЬНЫЙ РЕЖИМ ---\n");
    printf("1. Выполнить стандартные тестовые запросы\n");
    printf("2. Ввести свой SQL запрос\n");
    printf("3. Вернуться в главное меню\n");
    printf("Выберите опцию: ");
}

void consoleMode() {
    printf("\n========================================\n");
    printf("        КОНСОЛЬНЫЙ РЕЖИМ\n");
    printf("========================================\n");
    
    int choice;
    char customQuery[1000];
    
    do {
        showConsoleMenu();
        
        if (scanf("%d", &choice) != 1) {
            printf("Ошибка ввода. Пожалуйста, введите число.\n");
            while (getchar() != '\n'); // Очистка буфера
            continue;
        }
        
        getchar(); // Убираем символ новой строки
        
        switch(choice) {
            case 1: {
                printf("\n--- ВЫПОЛНЕНИЕ ТЕСТОВЫХ ЗАПРОСОВ ---\n");
                
                const char* queries[] = {
                    "INSERT INTO таблица1 VALUES ('тест_данные1', 'пароль123', 'test1@mail.com', '+79161234567')",
                    "INSERT INTO таблица2 VALUES ('категория_тест', 'активна')",
                    "SELECT таблица1.колонка1, таблица1.колонка3 FROM таблица1",
                    "SELECT таблица1.колонка1, таблица2.колонка1 FROM таблица1, таблица2 WHERE таблица1.колонка1 = 'тест_данные1'",
                    "DELETE FROM таблица1 WHERE таблица1.колонка1 = 'несуществующее_значение'"
                };
                
                const char* descriptions[] = {
                    "Добавление тестовой записи в таблицу1",
                    "Добавление тестовой записи в таблицу2", 
                    "Выборка данных из таблицы1",
                    "Соединение двух таблиц с условием WHERE",
                    "Попытка удаления несуществующей записи"
                };
                
                for (int i = 0; i < 5; i++) {
                    printf("\n[Запрос %d/%d]: %s\n", i+1, 5, descriptions[i]);
                    printf("SQL: %s\n", queries[i]);
                    
                    if (executeQuery(queries[i])) {
                        printf("✓ Запрос выполнен успешно!\n");
                    } else {
                        printf("✗ Ошибка выполнения запроса!\n");
                    }
                    
                    printf("---\n");
                }
                break;
            }
            
            case 2: {
                printf("\n--- ВВОД ПРОИЗВОЛЬНОГО ЗАПРОСА ---\n");
                printf("Введите SQL запрос (или 'back' для возврата):\n> ");
                
                if (!fgets(customQuery, sizeof(customQuery), stdin)) {
                    printf("Ошибка чтения ввода\n");
                    break;
                }
                
                // Удаляем символ новой строки
                customQuery[strcspn(customQuery, "\n")] = '\0';
                
                // Проверяем команду возврата
                if (strcmp(customQuery, "back") == 0 || 
                    strcmp(customQuery, "назад") == 0) {
                    printf("Возврат в меню...\n");
                    break;
                }
                
                // Проверяем пустой запрос
                if (strlen(customQuery) == 0) {
                    printf("Пустой запрос. Попробуйте снова.\n");
                    break;
                }
                
                printf("\nВыполняется запрос: %s\n", customQuery);
                
                if (executeQuery(customQuery)) {
                    printf("✓ Запрос выполнен успешно!\n");
                } else {
                    printf("✗ Ошибка выполнения запроса!\n");
                }
                break;
            }
            
            case 3:
                printf("\nВозврат в главное меню...\n");
                break;
                
            default:
                printf("\nНеверная опция! Пожалуйста, выберите 1, 2 или 3.\n");
        }
    } while (choice != 3);
}

void serverMode() {
    printf("\n========================================\n");
    printf("        СЕТЕВОЙ РЕЖИМ\n");
    printf("========================================\n");
    printf("Запуск TCP сервера на порту 7432...\n\n");
    
    // Создаем и запускаем сервер
    NetworkServer server(7432);
    globalServer = &server;
    
    if (!server.start()) {
        printf("✗ Не удалось запустить сервер!\n");
        printf("Возможные причины:\n");
        printf("  1. Порт 7432 уже занят другим приложением\n");
        printf("  2. Недостаточно прав для открытия сокета\n");
        printf("  3. Ошибка сетевой подсистемы\n");
        globalServer = nullptr;
        return;
    }
    
    printf("✓ Сервер успешно запущен!\n\n");
    printf("ИНСТРУКЦИЯ ДЛЯ ПОДКЛЮЧЕНИЯ:\n");
    printf("----------------------------------------\n");
    printf("Для подключения к серверу используйте:\n");
    printf("  Linux/Mac:   telnet localhost 7432\n");
    printf("  Windows:     telnet 127.0.0.1 7432\n\n");
    printf("ИЛИ используйте netcat (nc):\n");
    printf("  nc localhost 7432\n\n");
    printf("Для тестирования откройте несколько терминалов\n");
    printf("и подключитесь к серверу из каждого.\n");
    printf("----------------------------------------\n\n");
    
    printf("Сервер работает. Для остановки нажмите Enter...\n");
    
    // Ожидаем нажатия Enter для остановки - ИСПРАВЛЕННЫЙ ВАРИАНТ
    char input[256];
    if (fgets(input, sizeof(input), stdin) == NULL) {
        // Если fgets вернул NULL (например, EOF при перенаправлении ввода)
        printf("\nВвод завершен или ошибка чтения\n");
    }
    
    // Останавливаем сервер
    server.stop();
    globalServer = nullptr;
    
    printf("\nВозврат в главное меню...\n");
}

void exchangeMode() {
    printf("\n========================================\n");
    printf("        БИРЖА КРИПТОВАЛЮТ\n");
    printf("========================================\n");
    printf("Инициализация биржи...\n");
    
    if (!initializeExchange("data/exchange_config.json")) {
        printf("✗ Не удалось инициализировать биржу!\n");
        return;
    }
    
    printf("✓ Биржа инициализирована\n\n");
    printf("ИНСТРУКЦИЯ ДЛЯ ИСПОЛЬЗОВАНИЯ:\n");
    printf("----------------------------------------\n");
    printf("HTTP API доступен на порту 8080\n");
    printf("Примеры запросов (используйте curl):\n");
    printf("\n1. Создание пользователя:\n");
    printf("   curl -X POST http://localhost:8080/user \\\n");
    printf("        -H 'Content-Type: application/json' \\\n");
    printf("        -d '{\"username\": \"test_user\"}'\n");
    printf("\n2. Создание ордера на покупку:\n");
    printf("   curl -X POST http://localhost:8080/order \\\n");
    printf("        -H 'Content-Type: application/json' \\\n");
    printf("        -H 'X-USER-KEY: ваш_ключ' \\\n");
    printf("        -d '{\"pair_id\":\"1\",\"quantity\":\"300\",\"price\":\"0.015\",\"type\":\"buy\"}'\n");
    printf("\n3. Получение баланса:\n");
    printf("   curl -X GET http://localhost:8080/balance \\\n");
    printf("        -H 'X-USER-KEY: ваш_ключ'\n");
    printf("\n4. Получение списка ордеров:\n");
    printf("   curl -X GET http://localhost:8080/order\n");
    printf("\n5. Получение списка лотов:\n");
    printf("   curl -X GET http://localhost:8080/lot\n");
    printf("\n6. Получение списка пар:\n");
    printf("   curl -X GET http://localhost:8080/pair\n");
    printf("----------------------------------------\n\n");
    
    printf("Запуск HTTP сервера...\n");
    
    pthread_t http_thread;
    if (pthread_create(&http_thread, NULL, (void*(*)(void*))startHTTPServer, NULL) != 0) {
        printf("✗ Не удалось запустить HTTP сервер!\n");
        cleanupExchange();
        return;
    }
    
    printf("✓ HTTP сервер запущен\n");
    printf("\nБиржа работает. Для остановки нажмите Enter...\n");
    
    char input[256];
    if (fgets(input, sizeof(input), stdin) == NULL) {
        printf("\nВвод завершен\n");
    }
    
    stopHTTPServer();
    cleanupExchange();
    
    printf("\nВозврат в главное меню...\n");
}

int main() {
    printf("========================================\n");
    printf("    ЗАПУСК ПРОСТОЙ СУБД\n");
    printf("========================================\n");
    
    // Настраиваем обработку сигнала Ctrl+C
    signal(SIGINT, signalHandler);
    
    printf("Инициализация базы данных...\n");
    
    if (!initializeDatabase("data/schema.json")) {
        printf("✗ Критическая ошибка: не удалось инициализировать базу данных!\n");
        printf("  Убедитесь, что файл data/schema.json существует и корректный.\n");
        return 1;
    }
    
    printf("✓ База данных успешно инициализирована\n");
    
    int choice;
    
    // Главный цикл программы
    do {
        showMainMenu();
        
        if (scanf("%d", &choice) != 1) {
            printf("Ошибка ввода. Пожалуйста, введите число от 1 до 4.\n");
            while (getchar() != '\n');
            continue;
        }
        
        getchar();
        
        switch(choice) {
            case 1:
                consoleMode();
                break;
                
            case 2:
                serverMode();
                break;
                
            case 3:
                exchangeMode();
                break;
                
            case 4:
                printf("\nЗавершение работы программы...\n");
                break;
                
            default:
                printf("\nНеверный выбор! Пожалуйста, введите 1, 2, 3 или 4.\n");
        }
    } while (choice != 4);
    
    // Очистка ресурсов перед выходом
    cleanupDatabase();
    
    printf("\n========================================\n");
    printf("    РАБОТА ПРОГРАММЫ ЗАВЕРШЕНА\n");
    printf("========================================\n");
    
    return 0;
}
