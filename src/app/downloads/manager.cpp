#include "manager.hpp"
#include "app/widgets/feedback/spinner.hpp"
#include "database/settings.hpp"
#include "utils/log.hpp"
#include "youtube/dlp/dlp.hpp"

#include <exception>
#include <utility>

downloadManager::downloadManager(std::shared_ptr<YtDlp> dlp) : m_dlp(std::move(dlp)) {}

std::shared_ptr<itemActionStatus> downloadManager::find_feedback(const std::string& video_id) const {
    const auto request = m_feedback.find(video_id);
    return request == m_feedback.end() ? nullptr : request->second;
}

void downloadManager::enqueue(const std::string& video_id, const std::shared_ptr<itemActionStatus>& feedback) {
    auto [entry, inserted] = m_feedback.try_emplace(video_id, feedback);

    if (!inserted && entry->second->state() == ItemActionState::Pending) return;
    if (entry->second != feedback) entry->second = feedback;

    try {
        m_queue.emplace_back(video_id, MusiqSettings::instance().downloads_path());
    } catch (const std::exception& error) {
        LOG_ERROR("[download] could not queue {}: {}", video_id, error.what());
        feedback->set_state(ItemActionState::Failed);
        return;
    }

    feedback->set_progress(0.0f);
    feedback->set_state(ItemActionState::Pending);

    // keep the running request at the front until its completion reaches the UI thread
    if (m_queue.size() == 1) start_next();
}

void downloadManager::start_next() {
    const auto& request = m_queue.front();
    const auto entry = m_feedback.find(request.video_id);
    const auto feedback = entry == m_feedback.end() ? std::shared_ptr<itemActionStatus>{} : entry->second;

    TaskQueue::instance().enqueue(
        m_scope,
        [dlp = m_dlp, request, stop = m_scope.token(), feedback] {
            dlp->download(request.video_id, request.directory, stop, [feedback, stop](float progress) {
                if (!feedback || stop.stop_requested()) return;
                TaskQueue::instance().post([feedback, progress] { feedback->set_progress(progress); });
            });
        },
        [this](TaskOutcome<void> result) { finish(std::move(result)); }, TaskPriority::Background
    );
}

void downloadManager::finish(TaskOutcome<void> result) {
    auto request = std::move(m_queue.front());

    if (!result) {
        try {
            std::rethrow_exception(result.error());
        } catch (const std::exception& error) {
            LOG_ERROR("[download] {} failed: {}", request.video_id, error.what());
        } catch (...) {
            LOG_ERROR("[download] {} failed with an unknown error", request.video_id);
        }
    }

    if (const auto entry = m_feedback.find(request.video_id); entry != m_feedback.end()) {
        entry->second->set_state(result ? ItemActionState::Succeeded : ItemActionState::Failed);
    }

    m_queue.pop_front();
    if (!m_queue.empty()) {
        start_next();
    }
}
