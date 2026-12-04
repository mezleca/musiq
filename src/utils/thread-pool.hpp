#pragma once

#include <condition_variable>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

enum class TaskPriority {
    Foreground,
    Background
};

class ThreadPool {
public:
    static ThreadPool& instance();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    void post(std::move_only_function<void()> task, TaskPriority priority);

    template <typename F>
    auto enqueue(F&& callback, TaskPriority priority = TaskPriority::Foreground) -> std::future<std::invoke_result_t<F>> {
        using Result = std::invoke_result_t<F>;
        std::packaged_task<Result()> task(std::forward<F>(callback));
        auto result = task.get_future();

        post([task = std::move(task)]() mutable { task(); }, priority);
        return result;
    }

private:
    ThreadPool();

    std::mutex m_mutex;
    std::condition_variable_any m_ready;
    std::queue<std::move_only_function<void()>> m_tasks;
    std::queue<std::move_only_function<void()>> m_background;
    std::vector<std::jthread> m_workers;
};
