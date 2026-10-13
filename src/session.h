#pragma once
#include <vector>
#include <queue>
#include <unordered_map>
#include <mutex>
#include <poll.h>
#include <unistd.h>
#include <netinet/in.h> 
#include "thread_pool.h"
#include "config.h"

struct Session {
    std::chrono::steady_clock::time_point deadline;
    int fd;
    std::uint64_t id;
    
    bool operator<(const Session& other) const {
        return deadline > other.deadline;
    }
};

class SessionManager {
    std::uint64_t cid = 1;
    int server_fd, wake_fd;
    std::mutex mtx;
    std::vector<std::pair<int, bool>> completions; // (fd, fail)
    sockaddr_in address;
    std::unordered_map<int, Session> sessions;
    std::priority_queue<Session> timeout_queue;
    std::vector<pollfd> poll_fds;
    ThreadPool thread_pool{ config::THREAD_NUM };

    void accept_new_client();
    void handle_client_event(int fd);
    void wake_up();
    static void worker(SessionManager& obj, int new_socket, std::uint64_t id);
    void remove_expired_sessions();
    int calculate_poll_timeout_ms(); // return: ms
    std::vector<pollfd>::iterator remove_session(std::vector<pollfd>::iterator iter);
    void remove_session(int fd);
    void add_session(int fd);
public:
    SessionManager(int server_fd, sockaddr_in& address);


    void run();
};

