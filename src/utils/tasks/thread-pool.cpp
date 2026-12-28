#include "thread-pool.hpp"
#include "utils/log.hpp"

#include <exception>

ThreadPool& ThreadPool::instance() {
    static ThreadPool pool;
    return pool;
}

void ThreadPool::post(std::move_only_function<void()> task, TaskPriority priority) {
    {
        std::lock_guard lock(m_mutex);
        auto& tasks = priority == TaskPriority::Foreground ? m_tasks : m_background;
        tasks.emplace(std::move(task));
    }
    m_ready.notify_all();
}

ThreadPool::ThreadPool() {
    // separate workers keep background downloads from blocking foreground requests
    for (const auto priority : {TaskPriority::Foreground, TaskPriority::Background}) {
        auto* tasks = priority == TaskPriority::Foreground ? &m_tasks : &m_background;
        const unsigned count = priority == TaskPriority::Foreground ? 4 : 8;
        for (unsigned index = 0; index < count; ++index) {
            m_workers.emplace_back([this, tasks](std::stop_token stop) {
                while (true) {
                    std::move_only_function<void()> task;
                    {
                        std::unique_lock lock(m_mutex);
                        if (!m_ready.wait(lock, stop, [tasks] { return !tasks->empty(); })) {
                            return;
                        }
                        task = std::move(tasks->front());
                        tasks->pop();
                    }

                    try {
                        task();
                    } catch (const std::exception& error) {
                        LOG_ERROR("[tasks] worker failed: {}", error.what());
                    } catch (...) {
                        LOG_ERROR("[tasks] worker failed with an unknown exception");
                    }
                }
            });
        }
    }
}
