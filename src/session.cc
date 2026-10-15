#include <iostream>
#include <chrono>
#include <syncstream>
#include <sys/socket.h>
#include <poll.h>
#include <sys/eventfd.h>
#include "session.h"
#include "http.h"
#include "socket.h"
#include "request_handler.h"

SessionManager::SessionManager(int server_fd, sockaddr_in& address) 
    : server_fd(server_fd), address(address) {
    io_uring_queue_init(config::EVENTS_SIZE, &ring, 0);
    
    auto* sqe = io_uring_get_sqe(&ring);
    io_uring_prep_poll_multishot(sqe, server_fd, POLLIN);
    io_uring_sqe_set_data64(sqe, server_fd);
    
    sessions[server_fd] = {
        .deadline = std::chrono::steady_clock::time_point::max(),
        .fd = server_fd,
        .id = 0
    };

    wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    sqe = io_uring_get_sqe(&ring);
    io_uring_prep_poll_multishot(sqe, wake_fd, POLLIN);
    io_uring_sqe_set_data64(sqe, wake_fd);
    
    io_uring_submit(&ring);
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

    {
        std::lock_guard lock{obj.mtx};
        obj.completions.push_back({ new_socket, fail });
    }
    std::uint64_t v = 1;
    write(obj.wake_fd, &v, 8);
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
            auto* sqe = io_uring_get_sqe(&ring);
        
            io_uring_prep_poll_add(sqe, fd, POLLIN);
            io_uring_sqe_set_data64(sqe, fd);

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
    io_uring_submit(&ring);
}

void SessionManager::accept_new_client() {
    while (true) {
        int addrlen = sizeof(address);
        int new_socket = accept4(server_fd, (struct sockaddr*)&address, (socklen_t*)&addrlen, SOCK_NONBLOCK);
        std::osyncstream(std::cout) << "소켓: " << new_socket << " 추가" << std::endl;

        if (new_socket >= 0) {
            add_session(new_socket);
            continue;
        }

        if (errno == EINTR)
            continue;

        if (errno == EAGAIN || errno == EWOULDBLOCK)
            break;
    }
    
}

void SessionManager::handle_client_event(int fd) {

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
        io_uring_cqe* cqe = nullptr;
        
        int ms = calculate_poll_timeout_ms();
        __kernel_timespec timeout{};
        __kernel_timespec* timeout_ptr = nullptr;
        

        if (ms >= 0) {
            timeout.tv_sec = ms / 1000;
            timeout.tv_nsec = (ms % 1000) * 1'000'000;
            timeout_ptr = &timeout;
        }

        int ready = io_uring_wait_cqe_timeout(&ring, &cqe, timeout_ptr);
        if (ready != 0) continue;

        remove_expired_sessions();

        io_uring_cqe* cqes[config::EVENTS_SIZE];
        unsigned count = io_uring_peek_batch_cqe(&ring, cqes, config::EVENTS_SIZE);
        if (count == -EAGAIN) continue;
        for (int i = 0; i < count; i++) {
            auto* cqe = cqes[i];
            int fd = static_cast<int>(io_uring_cqe_get_data64(cqe));
            if (fd == wake_fd && (cqe->res & POLLIN)) {
                wake_up();
                
                break;
            }
            
        }

        for (int i = 0; i < count; i++) {
            auto* cqe = cqes[i];
            int fd = static_cast<int>(io_uring_cqe_get_data64(cqe));
            if (cqe->res == 0) continue;
            if (fd == CANCLE_ID) continue;

            if (cqe->res & POLLIN) {
                if (fd == server_fd)  
                    accept_new_client();
                else if (fd != wake_fd)
                    handle_client_event(fd);
            }
            else if (cqe->res & POLLHUP) {
                // remove 수정
                remove_session(fd);
            }
        }
        if (count != -EAGAIN) io_uring_cq_advance(&ring, count);
    }
}

void SessionManager::add_session(int fd) {
    auto* sqe = io_uring_get_sqe(&ring);
    io_uring_prep_poll_add(sqe, fd, POLLIN);
    io_uring_sqe_set_data64(sqe, fd);
    io_uring_submit(&ring);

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

void SessionManager::remove_session(int fd) {
    auto* sqe = io_uring_get_sqe(&ring);
    io_uring_prep_poll_remove(sqe, fd);
    io_uring_sqe_set_data64(sqe, CANCLE_ID);

    sessions.erase(fd);
    close(fd);
}
