#include <iostream>
#include <syncstream>
#include <sys/socket.h>
#include <unistd.h>
#include "socket.h"
#include "config.h"

std::pair<int, sockaddr_in> create_socket() {
    int server_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    
    if (server_fd == -1) {
        std::cerr << "socket 실패" << std::endl;
        return {-1, {}};
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(config::PORT);

    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) == -1) {
        std::cerr << "bind 실패" << std::endl;
        
        return {-1, {}};
    }

    if (listen(server_fd, config::BACKLOG) == -1) {
        std::cerr << "listen 실패" << std::endl;
        return {-1, {}};
    }

    return std::pair<int, sockaddr_in>{server_fd, address};
}

std::string receive_raw_data(const int new_socket) {
    std::string request;
    char buffer[4096] = {0};
    ssize_t n = 0;
    ssize_t offset = 0;

    while (request.find("\r\n\r\n", offset) == std::string::npos) {
        
        n = read(new_socket, buffer, 4096);
        if (n < 0) {
            std::cerr << "read 실패" << std::endl;
            return "";
        }
        else if (n == 0) {
            return "";
        }
        offset = std::max(0l, static_cast<ssize_t>(request.size()) - 3);
        request.append(buffer, n);
    }

    offset = request.find("Content-Length: ");
    if (offset != std::string::npos) {
        offset += 17;
        int size = std::stoi(request.substr(offset, request.find("\r\n", offset) - offset));
        n = read(new_socket, buffer, size);
        if (n < 0) {
            std::cerr << "read 실패" << std::endl;
            return "";
        }
        else if (n == 0) {
            return "";
        }
        request.append(buffer, n);
    } 

    return request;
}

void send_raw_data(const int new_socket, const std::string& raw_data) {
    send(new_socket, raw_data.c_str(), raw_data.length(), 0);
}