#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <string>

constexpr int HTTP_PORT = 8081;
constexpr int BUFFER_SIZE = 8192;

struct ClientData {
    int client_socket;
};

void startHTTPServer();
void stopHTTPServer();

#endif
