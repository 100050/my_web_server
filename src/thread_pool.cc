#include "thread_pool.h"

ThreadPool::ThreadPool(size_t threads) {
    for (size_t i = 0; i < threads; ++i) {
        workers_.emplace_back([this](std::stop_token st) {
            while (!st.stop_requested()) {
                std::function<void()> task;
                {
                    std::unique_lock lock(queue_mutex_);
                    cv_.wait(lock, [this, &st] {
                        return stop_ || !tasks_.empty() || st.stop_requested();
                    });
                    if ((stop_ && tasks_.empty()) || st.stop_requested()) return;
                    task = std::move(tasks_.front());
                    tasks_.pop();
                }
                task();
            }
        });
    }
}

ThreadPool::~ThreadPool() {
    {
        std::unique_lock lock(queue_mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    // std::jthread 파괴자가 알아서 join 처리
}
