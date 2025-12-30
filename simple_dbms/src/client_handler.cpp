#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <sstream>
#include "client_handler.h"
#include "database.h"

#define BUFFER_SIZE 4096
#define MAX_QUERY_SIZE 4096

ClientHandler::ClientHandler(int socket) : clientSocket(socket) {
    printf("[Обработчик] Создан для сокета %d\n", socket);
}

ClientHandler::~ClientHandler() {
    printf("[Обработчик] Уничтожен для сокета %d\n", clientSocket);
}

bool ClientHandler::receiveQuery(std::string& query) {
    char buffer[BUFFER_SIZE];
    ssize_t bytesRead;
    
    query.clear();
    
    printf("[Сокет %d] Ожидание запроса от клиента...\n", clientSocket);
    
    // Читаем данные от клиента
    while ((bytesRead = recv(clientSocket, buffer, sizeof(buffer) - 1, 0)) > 0) {
        buffer[bytesRead] = '\0';
        query.append(buffer);
        
        printf("[Сокет %d] Получено %ld байт: %s\n", 
               clientSocket, bytesRead, buffer);
        
        // Проверяем завершение запроса
        // Клиент может завершить запрос символом ';' или просто новой строкой
        if (query.find(';') != std::string::npos || 
            query.find('\n') != std::string::npos) {
            printf("[Сокет %d] Обнаружен маркер конца запроса\n", clientSocket);
            break;
        }
        
        // Защита от слишком больших запросов
        if (query.size() > MAX_QUERY_SIZE) {
            printf("[Сокет %d] Превышен максимальный размер запроса (%d байт)\n", 
                   clientSocket, MAX_QUERY_SIZE);
            break;
        }
    }
    
    // Обработка ошибок чтения
    if (bytesRead <= 0) {
        if (bytesRead == 0) {
            printf("[Сокет %d] Клиент корректно отключился\n", clientSocket);
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                printf("[Сокет %d] Таймаут при чтении данных\n", clientSocket);
            } else {
                perror("[Сокет] Ошибка чтения данных");
            }
        }
        return false;
    }
    
    // Удаляем символы конца запроса
    size_t endPos = query.find_first_of(";\n");
    if (endPos != std::string::npos) {
        query = query.substr(0, endPos);
    }
    
    // Удаляем начальные и конечные пробельные символы
    size_t start = query.find_first_not_of(" \t\n\r");
    size_t end = query.find_last_not_of(" \t\n\r");
    
    if (start == std::string::npos) {
        printf("[Сокет %d] Получен пустой запрос\n", clientSocket);
        query.clear();
        return false;
    }
    
    query = query.substr(start, end - start + 1);
    
    printf("[Сокет %d] Получен запрос (%lu байт): %s\n", 
           clientSocket, query.length(), query.c_str());
    
    return !query.empty();
}

bool ClientHandler::sendResponse(const std::string& response) {
    // Убедимся, что в конце есть перевод строки
    std::string formattedResponse = response;
    if (!formattedResponse.empty() && 
        formattedResponse.back() != '\n') {
        formattedResponse += '\n';
    }
    
    printf("[Сокет %d] Отправка ответа (%lu байт)...\n", 
           clientSocket, formattedResponse.length());
    
    ssize_t totalSent = 0;
    ssize_t bytesSent;
    const char* data = formattedResponse.c_str();
    size_t dataLength = formattedResponse.length();
    
    // Отправляем данные частями (на случай больших ответов)
    while (totalSent < (ssize_t)dataLength) {
        bytesSent = send(clientSocket, data + totalSent, 
                        dataLength - totalSent, 0);
        
        if (bytesSent < 0) {
            perror("[Сокет] Ошибка отправки данных");
            return false;
        }
        
        totalSent += bytesSent;
        printf("[Сокет %d] Отправлено %ld/%lu байт\n", 
               clientSocket, totalSent, dataLength);
    }
    
    printf("[Сокет %d] Ответ успешно отправлен\n", clientSocket);
    return true;
}

bool ClientHandler::sendPrompt() {
    std::string prompt = "\nSQL> ";
    ssize_t bytesSent = send(clientSocket, prompt.c_str(), prompt.length(), 0);
    if (bytesSent <= 0) {
        perror("[Сокет] Ошибка отправки приглашения");
        return false;
    }
    return true;
}

std::string ClientHandler::executeAndFormatQuery(const std::string& query) {
    printf("[Сокет %d] Выполнение запроса: %s\n", clientSocket, query.c_str());
    
    // Создаем строковый поток для сбора вывода
    std::stringstream outputStream;
    
    // Создаем временный файл для перенаправления вывода
    char tempFilename[] = "/tmp/dbms_output_XXXXXX";
    int tempFd = mkstemp(tempFilename);
    
    if (tempFd == -1) {
        outputStream << "Ошибка: не удалось создать временный файл для вывода\n";
        return outputStream.str();
    }
    
    // Перенаправляем stdout во временный файл
    fflush(stdout);
    int savedStdout = dup(STDOUT_FILENO);
    dup2(tempFd, STDOUT_FILENO);
    
    // Выполняем запрос
    printf("\n=== ЗАПРОС ОТ КЛИЕНТА (сокет %d) ===\n", clientSocket);
    printf("Запрос: %s\n", query.c_str());
    printf("----------------------------------------\n");
    
    int success = executeQuery(query.c_str());
    
    // Восстанавливаем оригинальный stdout
    fflush(stdout);
    dup2(savedStdout, STDOUT_FILENO);
    close(savedStdout);
    close(tempFd);
    
    // Читаем результат из временного файла
    FILE* tempFile = fopen(tempFilename, "r");
    if (tempFile) {
        char buffer[BUFFER_SIZE];
        while (fgets(buffer, sizeof(buffer), tempFile)) {
            outputStream << buffer;
        }
        fclose(tempFile);
    }
    
    // Удаляем временный файл
    unlink(tempFilename);
    
    // Добавляем информацию о результате выполнения
    outputStream << "\n----------------------------------------\n";
    if (success) {
        outputStream << "✓ Запрос выполнен успешно\n";
    } else {
        outputStream << "✗ Ошибка выполнения запроса\n";
    }
    
    std::string result = outputStream.str();
    printf("[Сокет %d] Результат запроса (%lu байт):\n%s\n", 
           clientSocket, result.length(), result.c_str());
    
    return result;
}

void ClientHandler::logActivity(const std::string& activity) {
    printf("[Клиент %d] %s\n", clientSocket, activity.c_str());
}

void ClientHandler::process() {
    logActivity("Начало обработки соединения");
    
    // Отправляем приветственное сообщение
    std::string welcome;
    welcome += "========================================\n";
    welcome += "  ДОБРО ПОЖАЛОВАТЬ В ПРОСТУЮ СУБД   \n";
    welcome += "========================================\n\n";
    welcome += "Доступные команды:\n";
    welcome += "  SELECT колонки FROM таблица [WHERE условие]\n";
    welcome += "  INSERT INTO таблица VALUES (значения...)\n";
    welcome += "  DELETE FROM таблица [WHERE условие]\n\n";
    welcome += "Примеры:\n";
    welcome += "  SELECT таблица1.колонка1 FROM таблица1\n";
    welcome += "  INSERT INTO таблица1 VALUES ('val1', 'val2', 'val3', 'val4')\n";
    welcome += "  DELETE FROM таблица1 WHERE таблица1.колонка1 = 'значение'\n\n";
    welcome += "Завершите запрос символом ';' или нажмите Enter\n";
    welcome += "Для отключения введите 'exit' или 'quit'\n";
    welcome += "========================================\n";
    
    if (!sendResponse(welcome)) {
        logActivity("Не удалось отправить приветственное сообщение");
        return;
    }
    
    // Отправляем первое приглашение
    sendPrompt();
    
    // Главный цикл обработки запросов от клиента
    while (true) {
        std::string query;
        
        // Получаем запрос от клиента
        if (!receiveQuery(query)) {
            logActivity("Ошибка получения запроса или клиент отключился");
            break;
        }
        
        // Проверяем команды выхода
        if (query == "exit" || query == "quit" || query == "выход") {
            std::string goodbye = "\nДо свидания! Соединение будет закрыто.\n";
            sendResponse(goodbye);
            logActivity("Клиент запросил отключение");
            break;
        }
        
        // Проверяем пустой запрос
        if (query.empty()) {
            sendPrompt();
            continue;
        }
        
        logActivity("Выполнение запроса: " + query);
        
        // Выполняем запрос
        std::string result = executeAndFormatQuery(query);
        
        // Отправляем результат клиенту
        if (!sendResponse(result)) {
            logActivity("Ошибка отправки результата");
            break;
        }
        
        logActivity("Результат отправлен клиенту");
        
        // Отправляем новое приглашение для следующего запроса
        sendPrompt();
    }
    
    logActivity("Обработка соединения завершена");
}
