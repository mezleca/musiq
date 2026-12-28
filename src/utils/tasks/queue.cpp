#include "queue.hpp"

#include <utility>

TaskScope::~TaskScope() {
    m_stop.request_stop();
}

void TaskScope::clear() {
    m_stop.request_stop();
    m_stop = {};
}

std::stop_token TaskScope::token() const {
    return m_stop.get_token();
}

TaskQueue& TaskQueue::instance() {
    static TaskQueue queue;
    return queue;
}

TaskQueue::~TaskQueue() {
    std::scoped_lock lock(m_mutex);
    m_open = false;
    m_callbacks.clear();
}

std::uint64_t TaskQueue::generation() const {
    std::scoped_lock lock(m_mutex);
    return m_generation;
}

bool TaskQueue::current(std::uint64_t generation) const {
    std::scoped_lock lock(m_mutex);
    return m_open && m_generation == generation;
}

void TaskQueue::post(std::move_only_function<void()> callback) {
    post(generation(), std::move(callback));
}

void TaskQueue::post(std::uint64_t generation, std::move_only_function<void()> callback) {
    std::scoped_lock lock(m_mutex);
    if (m_open && m_generation == generation) {
        m_callbacks.emplace_back(generation, std::move(callback));
    }
}

void TaskQueue::drain() {
    decltype(m_callbacks) callbacks;
    // callbacks can enqueue more work or clear the queue without holding this mutex
    {
        std::scoped_lock lock(m_mutex);
        callbacks.swap(m_callbacks);
    }

    // skip the rest of an invalidated batch if a callback clears the queue
    for (auto& entry : callbacks) {
        auto [generation, callback] = std::move(entry);
        if (current(generation)) {
            callback();
        }
    }
}

void TaskQueue::clear() {
    std::scoped_lock lock(m_mutex);
    // running work may finish, but its generation can no longer publish callbacks
    ++m_generation;
    m_callbacks.clear();
}
