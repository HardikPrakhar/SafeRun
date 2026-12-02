#ifndef SAFERUN_WORKER_POOL_H
#define SAFERUN_WORKER_POOL_H

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

class WorkerPool {
public:
    explicit WorkerPool(std::size_t workerCount, std::size_t queueLimit = 0);
    ~WorkerPool();

    WorkerPool(const WorkerPool&) = delete;
    WorkerPool& operator=(const WorkerPool&) = delete;

    template <typename Function>
    auto submit(Function&& function)
        -> std::future<typename std::invoke_result<Function>::type> {
        using ReturnType = typename std::invoke_result<Function>::type;

        auto task = std::make_shared<std::packaged_task<ReturnType()>>(
            std::forward<Function>(function)
        );

        std::future<ReturnType> result = task->get_future();

        {
            std::unique_lock<std::mutex> lock(mutex_);
            queueSpace_.wait(lock, [this] {
                return stopping_ || tasks_.size() < queueLimit_;
            });

            if (stopping_) {
                throw std::runtime_error("Cannot submit work to a stopped worker pool");
            }

            tasks_.emplace([task] { (*task)(); });
        }

        workAvailable_.notify_one();
        return result;
    }

private:
    void workerLoop();

    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tasks_;
    std::size_t queueLimit_;
    bool stopping_ = false;

    std::mutex mutex_;
    std::condition_variable workAvailable_;
    std::condition_variable queueSpace_;
};

#endif
