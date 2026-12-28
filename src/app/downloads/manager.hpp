#pragma once

#include "utils/tasks/queue.hpp"

#include <deque>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

class itemActionStatus;
class YtDlp;

struct downloadRequest {
    std::string video_id;
    std::filesystem::path directory;
};

class downloadManager {
public:
    explicit downloadManager(std::shared_ptr<YtDlp> dlp);

    std::shared_ptr<itemActionStatus> find_feedback(const std::string& video_id) const;
    void enqueue(const std::string& video_id, const std::shared_ptr<itemActionStatus>& feedback);

private:
    void start_next();
    void finish(TaskOutcome<void> result);

    std::shared_ptr<YtDlp> m_dlp;
    std::deque<downloadRequest> m_queue;
    std::unordered_map<std::string, std::shared_ptr<itemActionStatus>> m_feedback;
    TaskScope m_scope;
};
