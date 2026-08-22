#pragma once
#include <string>
#include <utility>
#include <arpa/inet.h>

std::pair<int, sockaddr_in> create_socket();

std::string receive_raw_data(const int new_socket);

void send_raw_data(const int new_socket, const std::string& raw_data);
