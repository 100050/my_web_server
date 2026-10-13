#include <iostream>
#include <chrono>
#include <syncstream>
#include <sys/socket.h>
#include <sys/eventfd.h>
#include "session.h"
#include "http.h"
#include "socket.h"
#include "request_handler.h"

SessionManager::SessionManager(int server_fd, sockaddr_in& address) 
    : server_fd(server_fd), address(address) {
    // TODO: 수정
    poll_fds.push_back({
        .fd = server_fd,
        .events = POLLIN,
        .revents = 0
    });
    sessions[server_fd] = {
        .deadline = std::chrono::steady_clock::time_point::max(),
        .fd = server_fd,
        .id = 0
    };

    poll_fds.push_back({
        .fd = wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC),
        .events = POLLIN,
        .revents = 0
    });
}

void SessionManager::worker(SessionManager& obj, int new_socket, std::uint64_t id) {

    std::osyncstream(std::cout) << id << " " << "[스레드 " << std::this_thread::get_id() << "] 소켓: " << new_socket << " 처리 중..." << std::endl;
    
    // raw data 받기
    std::string raw_data = receive_raw_data(new_socket);
    bool fail = false;
    if (!raw_data.empty()) {
        // http 요청 파싱
        HttpRequest request = parse_http_request(raw_data);

        std::osyncstream(std::cout) << id << " " << request.method << " " << request.target << std::endl;
        
        // 요청 사항 처리
        std::optional<std::string> result = handle_request(request);
        // http 응답 만들기
        HttpRespone respone = make_http_respone(result);
        // raw data로 변환
        raw_data = serialize_http_respone(respone);
        
        std::osyncstream(std::cout) << id << " " << request.target << " " << respone.message << std::endl;
        
        // raw data 전송
        send_raw_data(new_socket, raw_data);
    }
    else fail = true;

    std::uint64_t v = 1;
    write(obj.wake_fd, &v, 8);
    {
        std::lock_guard lock{obj.mtx};
        obj.completions.push_back({ new_socket, fail });
    }
}

void SessionManager::wake_up() {
    std::vector<std::pair<int, bool>> tmp;

    {
        std::lock_guard lock{mtx};
        tmp.swap(completions);
    }

    for (auto& [fd, fail] : tmp) {
        if (fail) { // fail
            remove_session(fd);
        } 
        else {
            for (auto iter = poll_fds.begin(); iter != poll_fds.end(); iter++) {
                if (iter->fd == fd) {
                    iter->events = POLLIN;
                    break;
                }
            }

            sessions[fd] = {
                .deadline = std::chrono::steady_clock::now()
                    + std::chrono::milliseconds(config::TIMEOUT),
                .fd = fd,
                .id = cid++
            };
            timeout_queue.push({
                sessions[fd]
            });
        }
    }
}

void SessionManager::accept_new_client() {
    int addrlen = sizeof(address);
    int new_socket = accept4(server_fd, (struct sockaddr*)&address, (socklen_t*)&addrlen, SOCK_NONBLOCK);
    std::osyncstream(std::cout) << "소켓: " << new_socket << " 추가" << std::endl;
    
    add_session(new_socket);
}

void SessionManager::handle_client_event(int fd) {
    // fd가 속한 event를 잠시 제거, deadline 수정
    for (pollfd& poll_fd : poll_fds) {
        if (poll_fd.fd == fd) {
            poll_fd.events = 0;
            break;
        }
    }
    // thread_pool에 보내기 전에 연결이 끊겼는지 확인
    char byte;
    if (recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT) == 0) {
        remove_session(fd);
        return;
    }

    thread_pool.enqueue(worker, std::ref(*this), fd, sessions[fd].id);
}

int SessionManager::calculate_poll_timeout_ms() {
    using namespace std::chrono;

    while (!timeout_queue.empty()) {
        const auto& entry = timeout_queue.top();
        auto it = sessions.find(entry.fd);

        if (it == sessions.end() ||
            it->second.deadline != entry.deadline) {
            timeout_queue.pop();
            continue;
        }

        const auto remaining = entry.deadline - steady_clock::now();

        if (remaining <= steady_clock::duration::zero())
            return 0;

        // 밀리초로 내림하면 1ms 미만이 0이 되어 바쁜 루프가 될 수 있어 올림
        auto ms = duration_cast<milliseconds>(remaining);
        if (ms < remaining) ++ms;

        return static_cast<int>(ms.count());
    }

    return -1;
}

void SessionManager::remove_expired_sessions() {
    while (!timeout_queue.empty() && timeout_queue.top().deadline <= std::chrono::steady_clock::now()) {
        const Session entry = timeout_queue.top();
        timeout_queue.pop();

        auto it = sessions.find(entry.fd);
        if (it == sessions.end() || it->second.deadline != entry.deadline)
            continue;


        remove_session(entry.fd);
    }
}

void SessionManager::run() {
    while (true) {
        int ready = poll(poll_fds.data(), poll_fds.size(), calculate_poll_timeout_ms());
            
        remove_expired_sessions();

        for (int i = 0; i < poll_fds.size(); i++) {
            if (poll_fds[i].fd == wake_fd) {
                if (poll_fds[i].revents & POLLIN) {
                    wake_up();
                }
                break;
            }
        }

        for (int i = 0; i < poll_fds.size(); i++) {
            if (poll_fds[i].revents == 0) continue;
            
            if (poll_fds[i].revents & POLLIN) {
                if (poll_fds[i].fd == server_fd) 
                    accept_new_client();
                else if (poll_fds[i].fd != wake_fd)
                    handle_client_event(poll_fds[i].fd);
            }
            else if (poll_fds[i].revents & POLLHUP) {
                // remove 수정
                remove_session(poll_fds[i].fd);
            }
        }
    }
}

void SessionManager::add_session(int fd) {
    poll_fds.push_back({
        .fd = fd,
        .events = POLLIN,
        .revents = 0
    });
    sessions[fd] = {
        .deadline = std::chrono::steady_clock::now()
              + std::chrono::milliseconds(config::TIMEOUT),
        .fd = fd,
        .id = cid++
    };
    timeout_queue.push({
        sessions[fd]
    });
}

std::vector<pollfd>::iterator SessionManager::remove_session(std::vector<pollfd>::iterator iter) {
    sessions.erase(iter->fd);
    close(iter->fd);
    return poll_fds.erase(iter);
}

void SessionManager::remove_session(int fd) {
    for (auto iter = poll_fds.begin(); iter != poll_fds.end(); iter++) {
        if (iter->fd == fd) {
            remove_session(iter);
            break;
        }
    }
}
