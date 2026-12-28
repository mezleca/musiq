#pragma once

#include "app/downloads/manager.hpp"
#include "app/widgets/menu/context.hpp"
#include "utils/tasks/queue.hpp"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

class MusiqApp;
struct MusicEndpoint;
struct MusicItem;

struct TrackLike {
    std::optional<bool> confirmed;
    std::optional<bool> pending;
};

class MediaActions {
public:
    MediaActions(MusiqApp& app, const std::shared_ptr<YtDlp>& dlp) : m_app(app), m_downloads(dlp) {}

    bool supports(const MusicEndpoint& endpoint) const;
    void open(const MusicItem& item);
    bool track_liked(std::string_view video_id, bool liked) const;
    void toggle_track_like(std::string_view video_id, bool liked);
    bool open_media_menu(const MusicItem& item, MediaMenuContext context, ImVec2 position);

    void reload_track_likes();

private:
    ui::ContextMenuItems track_menu(const MusicItem& item, MediaMenuContext context);

    MusiqApp& m_app;

    downloadManager m_downloads;
    std::map<std::string, TrackLike, std::less<>> m_track_likes;
    TaskScope m_track_like_tasks;
};
