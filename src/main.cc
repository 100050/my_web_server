#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
#include "socket.h"
#include "http.h"
#include "request_handler.h"
#include "config.h"
#include "thread_pool.h"

void worker(int new_socket) {

    std::cout << "[스레드 " << std::this_thread::get_id() << "] 소켓: " << new_socket << " 처리 중...\n";
    
    // raw data 받기
    std::string raw_data = receive_raw_data(new_socket);
    // http 요청 파싱
    HttpRequest request = parse_http_request(raw_data);
    // 요청 사항 처리
    std::optional<std::string> result = handle_request(request);
    // http 응답 만들기
    HttpRespone respone = make_http_respone(result);
    // raw data로 변환
    raw_data = serialize_http_respone(respone);
    // raw data 전송
    std::cout << new_socket << " " << request.target << " " << respone.message << std::endl;
    send_raw_data(new_socket, raw_data);
    
    close(new_socket);
}

int main() {
    ThreadPool thread_pool{ config::THREAD_NUM };

    auto [server_fd, address] = create_socket(); 

    if (server_fd == -1) return 1;

    std::cout << "server start" << std::endl; 
    std::cout << "server address: " << config::IP << ":" << config::PORT << std::endl;

    while (true) {
        int addrlen = sizeof(address);
        int new_socket = accept(server_fd, (struct sockaddr*)&address, (socklen_t*)&addrlen);
        
        // 새로운 쓰레드 생성
        thread_pool.enqueue(worker, new_socket);
    }

    close(server_fd);

    return 0;
}