#ifndef NETWORK_SERVER_H
#define NETWORK_SERVER_H

#include <string>

class NetworkServer {
public:
    NetworkServer(int port = 7432);
    ~NetworkServer();
    
    bool start();
    void stop();
    bool isRunning() const;
    
private:
    int serverPort;
    int serverSocket;
    bool running;
    
    bool initializeSocket();
    void acceptConnections();
    static void* handleClient(void* clientSocketPtr);
};

#endif
