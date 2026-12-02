#include "scheduler/WorkerPool.h"

#include <algorithm>

WorkerPool::WorkerPool(std::size_t workerCount, std::size_t queueLimit)
    : queueLimit_(queueLimit == 0
          ? std::max<std::size_t>(workerCount * 2, 1)
          : queueLimit) {
    if (workerCount == 0) {
        throw std::invalid_argument("Worker count must be at least one");
    }

    workers_.reserve(workerCount);

    try {
        for (std::size_t i = 0; i < workerCount; ++i) {
            workers_.emplace_back(&WorkerPool::workerLoop, this);
        }
    } catch (...) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        workAvailable_.notify_all();

        for (std::thread& worker : workers_) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        throw;
    }
}

WorkerPool::~WorkerPool() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }

    workAvailable_.notify_all();
    queueSpace_.notify_all();

    for (std::thread& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void WorkerPool::workerLoop() {
    while (true) {
        std::function<void()> task;

        {
            std::unique_lock<std::mutex> lock(mutex_);
            workAvailable_.wait(lock, [this] {
                return stopping_ || !tasks_.empty();
            });

            if (stopping_ && tasks_.empty()) {
                return;
            }

            task = std::move(tasks_.front());
            tasks_.pop();
        }

        queueSpace_.notify_one();
        task();
    }
}
