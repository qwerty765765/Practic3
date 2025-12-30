#include "http_server.h"
#include "exchange.h"
#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include <algorithm>
#include <thread>
#include <mutex>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static bool httpServerRunning = false;
static int httpServerSocket = -1;

void parseHTTPRequest(const std::string& request, std::string& method, std::string& path, 
                      std::string& headers, std::string& body) {
    method.clear();
    path.clear();
    headers.clear();
    body.clear();
    
    std::istringstream request_stream(request);
    std::string line;
    
    // Читаем первую строку (метод и путь)
    if (std::getline(request_stream, line)) {
        std::istringstream first_line(line);
        first_line >> method >> path;
        
        // Убираем параметры из пути
        size_t query_pos = path.find('?');
        if (query_pos != std::string::npos) {
            path = path.substr(0, query_pos);
        }
    }
    
    // Читаем заголовки
    while (std::getline(request_stream, line) && line != "\r" && line != "") {
        headers += line + "\n";
    }
    
    // Читаем тело
    std::ostringstream body_stream;
    while (std::getline(request_stream, line)) {
        body_stream << line << "\n";
    }
    body = body_stream.str();
    
    // Убираем последний символ новой строки, если есть
    if (!body.empty() && body.back() == '\n') {
        body.pop_back();
    }
}

std::string createHTTPResponse(int status, const std::string& contentType, const std::string& body) {
    std::ostringstream response;
    std::string statusText;
    
    switch(status) {
        case 200: statusText = "OK"; break;
        case 201: statusText = "Created"; break;
        case 400: statusText = "Bad Request"; break;
        case 401: statusText = "Unauthorized"; break;
        case 404: statusText = "Not Found"; break;
        case 500: statusText = "Internal Server Error"; break;
        default: statusText = "OK"; break;
    }
    
    response << "HTTP/1.1 " << status << " " << statusText << "\r\n"
             << "Content-Type: " << contentType << "\r\n"
             << "Content-Length: " << body.length() << "\r\n"
             << "Access-Control-Allow-Origin: *\r\n"
             << "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n"
             << "Access-Control-Allow-Headers: Content-Type, X-USER-KEY\r\n"
             << "\r\n"
             << body;
    
    return response.str();
}

bool sendHTTPResponse(int socket, const std::string& response) {
    return send(socket, response.c_str(), response.length(), 0) > 0;
}

std::string getHeaderValue(const std::string& headers, const std::string& headerName) {
    std::string search = headerName + ":";
    size_t pos = headers.find(search);
    
    if (pos == std::string::npos) {
        return "";
    }
    
    pos += search.length();
    
    // Пропускаем пробелы
    while (pos < headers.length() && (headers[pos] == ' ' || headers[pos] == '\t')) {
        pos++;
    }
    
    size_t end_pos = headers.find("\r\n", pos);
    if (end_pos == std::string::npos) {
        end_pos = headers.length();
    }
    
    return headers.substr(pos, end_pos - pos);
}

// Функция для парсинга JSON полей
std::string parseJSONField(const std::string& body, const std::string& fieldName) {
    std::string search_str = "\"" + fieldName + "\":";
    size_t field_start = body.find(search_str);
    
    if (field_start == std::string::npos) {
        return "";
    }
    
    field_start += search_str.length();
    
    // Пропускаем пробелы
    while (field_start < body.length() && 
           (body[field_start] == ' ' || body[field_start] == '\t' || 
            body[field_start] == '\n' || body[field_start] == '\r')) {
        field_start++;
    }
    
    if (field_start >= body.length()) {
        return "";
    }
    
    size_t value_start = field_start;
    size_t value_end;
    
    if (body[value_start] == '"') {
        // Строковое значение
        value_start++; // Пропускаем открывающую кавычку
        value_end = body.find('"', value_start);
    } else {
        // Числовое значение
        value_end = value_start;
        while (value_end < body.length() && 
               body[value_end] != ',' && body[value_end] != '}' && 
               body[value_end] != ' ' && body[value_end] != '\t' && 
               body[value_end] != '\n' && body[value_end] != '\r') {
            value_end++;
        }
    }
    
    if (value_end == std::string::npos || value_end <= value_start) {
        return "";
    }
    
    return body.substr(value_start, value_end - value_start);
}

void handleHTTPClient(ClientData* data) {
    int client_socket = data->client_socket;
    delete data;
    
    char buffer[BUFFER_SIZE];
    ssize_t bytes_read = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
    
    if (bytes_read > 0) {
        buffer[bytes_read] = '\0';
        
        std::string request(buffer);
        std::string method, path, headers, body;
        
        parseHTTPRequest(request, method, path, headers, body);
        
        std::cout << "[HTTP] " << method << " " << path << std::endl;
        std::cout << "[HTTP] Body: " << body << std::endl;
        std::cout << "[HTTP] Body length: " << body.length() << std::endl;
        
        if (method == "OPTIONS") {
            std::string response = createHTTPResponse(200, "text/plain", "");
            sendHTTPResponse(client_socket, response);
            close(client_socket);
            return;
        }
        
        std::string response_body;
        std::string content_type = "application/json";
        int status = 200;
        
        if (path == "/user" && method == "POST") {
            std::string username = parseJSONField(body, "username");
            std::cout << "DEBUG: parseJSONField('username') = '" << username << "'" << std::endl;
            
            if (!username.empty()) {
                std::string key;
                if (createUser(username, key)) {
                    response_body = "{\"key\": \"" + key + "\"}";
                    status = 201;
                } else {
                    response_body = "{\"error\": \"Failed to create user\"}";
                    status = 500;
                }
            } else {
                response_body = "{\"error\": \"Invalid username\"}";
                status = 400;
            }
        }
        else if (path == "/order" && method == "POST") {
            std::string user_key = getHeaderValue(headers, "X-USER-KEY");
            std::cout << "DEBUG: user_key = '" << user_key << "'" << std::endl;
            
            if (user_key.empty()) {
                response_body = "{\"error\": \"Missing X-USER-KEY header\"}";
                status = 401;
            } else {
                std::string pair_id = parseJSONField(body, "pair_id");
                std::string quantity = parseJSONField(body, "quantity");
                std::string price = parseJSONField(body, "price");
                std::string type = parseJSONField(body, "type");
                
                std::cout << "DEBUG: Parsed values - pair_id='" << pair_id 
                          << "', quantity='" << quantity 
                          << "', price='" << price 
                          << "', type='" << type << "'" << std::endl;
                
                if (!pair_id.empty() && !quantity.empty() && !price.empty() && !type.empty()) {
                    std::string order_id;
                    if (createOrder(user_key, pair_id, quantity, price, type, order_id)) {
                        response_body = "{\"order_id\": " + order_id + "}";
                        status = 201;
                    } else {
                        response_body = "{\"error\": \"Failed to create order (exchange error)\"}";
                        status = 400;
                    }
                } else {
                    std::cout << "DEBUG: Parsing failed! Body: " << body << std::endl;
                    response_body = "{\"error\": \"Invalid JSON format or missing fields\"}";
                    status = 400;
                }
            }
        }
        else if (path == "/order" && method == "GET") {
            response_body = getOrdersList();
            status = 200;
        }
        else if (path == "/order" && method == "DELETE") {
            std::string user_key = getHeaderValue(headers, "X-USER-KEY");
            if (user_key.empty()) {
                response_body = "{\"error\": \"Missing X-USER-KEY header\"}";
                status = 401;
            } else {
                std::string order_id = parseJSONField(body, "order_id");
                if (!order_id.empty()) {
                    if (deleteOrder(user_key, order_id)) {
                        response_body = "{\"status\": \"success\"}";
                        status = 200;
                    } else {
                        response_body = "{\"error\": \"Failed to delete order\"}";
                        status = 400;
                    }
                } else {
                    response_body = "{\"error\": \"Invalid order_id\"}";
                    status = 400;
                }
            }
        }
        else if (path == "/lot" && method == "GET") {
            response_body = getLotsList();
            status = 200;
        }
        else if (path == "/pair" && method == "GET") {
            response_body = getPairsList();
            status = 200;
        }
        else if (path == "/balance" && method == "GET") {
            std::string user_key = getHeaderValue(headers, "X-USER-KEY");
            if (user_key.empty()) {
                response_body = "{\"error\": \"Missing X-USER-KEY header\"}";
                status = 401;
            } else {
                response_body = getUserBalance(user_key);
                status = 200;
            }
        }
        else {
            response_body = "{\"error\": \"Not found\"}";
            status = 404;
        }
        
        std::string response = createHTTPResponse(status, content_type, response_body);
        sendHTTPResponse(client_socket, response);
    }
    
    close(client_socket);
}

void startHTTPServer() {
    httpServerSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (httpServerSocket < 0) {
        std::cerr << "Ошибка создания HTTP сокета" << std::endl;
        return;
    }
    
    int opt = 1;
    setsockopt(httpServerSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    struct sockaddr_in server_addr;
    std::memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(HTTP_PORT);
    
    if (bind(httpServerSocket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Ошибка привязки HTTP сокета" << std::endl;
        close(httpServerSocket);
        return;
    }
    
    if (listen(httpServerSocket, 10) < 0) {
        std::cerr << "Ошибка прослушивания HTTP сокета" << std::endl;
        close(httpServerSocket);
        return;
    }
    
    httpServerRunning = true;
    std::cout << "✓ HTTP сервер запущен на порту " << HTTP_PORT << std::endl;
    std::cout << "  API доступен по адресу: http://localhost:" << HTTP_PORT << std::endl;
    
    while (httpServerRunning) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        
        int client_socket = accept(httpServerSocket, (struct sockaddr*)&client_addr, &client_len);
        if (client_socket < 0) {
            if (httpServerRunning) {
                std::cerr << "Ошибка принятия HTTP соединения" << std::endl;
            }
            continue;
        }
        
        ClientData* data = new ClientData;
        data->client_socket = client_socket;
        
        std::thread client_thread(handleHTTPClient, data);
        client_thread.detach();
    }
    
    close(httpServerSocket);
}

void stopHTTPServer() {
    httpServerRunning = false;
    if (httpServerSocket >= 0) {
        close(httpServerSocket);
    }
    std::cout << "HTTP сервер остановлен" << std::endl;
}
