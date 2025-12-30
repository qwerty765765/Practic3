#ifndef CLIENT_HANDLER_H
#define CLIENT_HANDLER_H

#include <string>

class ClientHandler {
public:
    ClientHandler(int clientSocket);
    ~ClientHandler();
    
    void process();
    
private:
    int clientSocket;
    
    bool receiveQuery(std::string& query);
    bool sendResponse(const std::string& response);
    bool sendPrompt();  // ДОБАВЛЕНО: метод для отправки приглашения
    std::string executeAndFormatQuery(const std::string& query);
    void logActivity(const std::string& activity);
};

#endif
