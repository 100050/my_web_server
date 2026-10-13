#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
#include "socket.h"
#include "session.h"

int main() {
    
    auto [server_fd, address] = create_socket(); 
    
    if (server_fd == -1) return 1;
    
    std::cout << "server start" << std::endl; 
    std::cout << "server address: " << config::IP << ":" << config::PORT << std::endl;
    
    SessionManager session_manger{ server_fd, address };
    
    session_manger.run();
    
    close(server_fd);

    return 0;
}