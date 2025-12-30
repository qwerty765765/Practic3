#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include "network_server.h"
#include "database.h"
#include "client_handler.h"

NetworkServer::NetworkServer(int port) 
    : serverPort(port), serverSocket(-1), running(false) {}

NetworkServer::~NetworkServer() {
    stop();
}

bool NetworkServer::initializeSocket() {
    // Создание TCP сокета
    serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket < 0) {
        perror("Ошибка создания сокета");
        return false;
    }
    
    // Настройка опций сокета - разрешаем повторное использование адреса
    int opt = 1;
    if (setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("Ошибка настройки сокета (SO_REUSEADDR)");
        close(serverSocket);
        return false;
    }
    
    // Настройка адреса сервера
    struct sockaddr_in serverAddr;
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET; 
    serverAddr.sin_addr.s_addr = INADDR_ANY;  
    serverAddr.sin_port = htons(serverPort);
    
    // Привязка сокета к адресу
    if (bind(serverSocket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        perror("Ошибка привязки сокета к адресу");
        close(serverSocket);
        return false;
    }
    
    // Начало прослушивания порта
    if (listen(serverSocket, 10) < 0) {
        perror("Ошибка перевода сокета в режим прослушивания");
        close(serverSocket);
        return false;
    }
    
    printf("✓ Сокет успешно создан и привязан к порту %d\n", serverPort);
    return true;
}

bool NetworkServer::start() {
    if (running) {
        printf("Сервер уже запущен\n");
        return true;
    }
    
    printf("Инициализация сетевого сервера...\n");
    
    if (!initializeSocket()) {
        printf("✗ Не удалось инициализировать сокет\n");
        return false;
    }
    
    running = true;
    
    // Создаем поток для принятия входящих соединений
    pthread_t acceptThread;
    if (pthread_create(&acceptThread, NULL, [](void* arg) -> void* {
        NetworkServer* server = static_cast<NetworkServer*>(arg);
        
        printf("✓ Сервер запущен и ожидает подключений на порту %d\n", server->serverPort);
        printf("   Для остановки сервера нажмите Enter в основном окне\n");
        
        while (server->isRunning()) {
            struct sockaddr_in clientAddr;
            socklen_t clientLen = sizeof(clientAddr);
            
            // Ожидаем новое подключение
            printf("Ожидание нового подключения...\n");
            int clientSocket = accept(server->serverSocket, 
                                     (struct sockaddr*)&clientAddr, 
                                     &clientLen);
            
            if (clientSocket < 0) {
                if (server->isRunning()) {
                    // Если сервер еще работает, но accept вернул ошибку
                    if (errno != EINTR) {  // Игнорируем прерывание системным вызовом
                        perror("Ошибка при принятии соединения");
                    }
                }
                continue;
            }
            
            // Получаем IP-адрес клиента для логирования
            char clientIP[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &clientAddr.sin_addr, clientIP, INET_ADDRSTRLEN);
            int clientPort = ntohs(clientAddr.sin_port);
            
            printf("✓ Новое подключение от %s:%d\n", clientIP, clientPort);
            printf("   Сокет клиента: %d\n", clientSocket);
            
            // Создаем новый поток для обработки этого клиента
            pthread_t clientThread;
            int* socketPtr = new int(clientSocket);  // Выделяем память для дескриптора
            
            if (pthread_create(&clientThread, NULL, NetworkServer::handleClient, socketPtr) != 0) {
                perror("Ошибка создания потока для клиента");
                close(clientSocket);
                delete socketPtr;
                continue;
            }
            
            // Отсоединяем поток - система сама очистит ресурсы при завершении
            pthread_detach(clientThread);
            printf("   Создан поток для обработки клиента\n");
        }
        
        printf("Поток принятия соединений завершен\n");
        return nullptr;
    }, this) != 0) {
        perror("Ошибка создания потока для принятия соединений");
        running = false;
        close(serverSocket);
        return false;
    }
    
    // Отсоединяем поток принятия соединений
    pthread_detach(acceptThread);
    
    return true;
}

void* NetworkServer::handleClient(void* clientSocketPtr) {
    // Извлекаем дескриптор сокета клиента
    int clientSocket = *((int*)clientSocketPtr);
    delete (int*)clientSocketPtr;  // Освобождаем память
    
    printf("[Поток %ld] Начало обработки клиента (сокет: %d)\n", 
           pthread_self(), clientSocket);
    
    // Создаем обработчик клиента
    ClientHandler handler(clientSocket);
    handler.process();
    
    // Закрываем сокет клиента после завершения обработки
    close(clientSocket);
    printf("[Поток %ld] Обработка клиента завершена, сокет закрыт\n", 
           pthread_self());
    
    return nullptr;
}

void NetworkServer::stop() {
    if (!running) {
        return;
    }
    
    printf("Остановка сетевого сервера...\n");
    running = false;
    
    // Закрываем сокет сервера, чтобы прервать вызов accept()
    if (serverSocket >= 0) {
        // Создаем временное соединение, чтобы разблокировать accept()
        int tempSocket = socket(AF_INET, SOCK_STREAM, 0);
        if (tempSocket >= 0) {
            struct sockaddr_in tempAddr;
            memset(&tempAddr, 0, sizeof(tempAddr));
            tempAddr.sin_family = AF_INET;
            tempAddr.sin_addr.s_addr = inet_addr("127.0.0.1");
            tempAddr.sin_port = htons(serverPort);
            
            // Пытаемся подключиться к себе
            connect(tempSocket, (struct sockaddr*)&tempAddr, sizeof(tempAddr));
            close(tempSocket);
        }
        
        // Закрываем основной сокет
        close(serverSocket);
        serverSocket = -1;
    }
    
    printf("✓ Сервер остановлен\n");
}

bool NetworkServer::isRunning() const {
    return running;
}
