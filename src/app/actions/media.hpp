#pragma once

#include "app/widgets/menu/context.hpp"
#include "app/widgets/media/link-handler.hpp"
#include "utils/tasks/queue.hpp"

#include <map>
#include <optional>
#include <string>

class MusiqApp;

struct TrackLike {
    std::optional<bool> confirmed;
    std::optional<bool> pending;
};

class MediaActions final : public MediaLinkHandler, public MediaMenuHandler {
public:
    explicit MediaActions(MusiqApp& app) : m_app(app) {}

    bool supports(const MusicEndpoint& endpoint) const override;
    void open(const MusicItem& item) override;
    bool track_liked(std::string_view video_id, bool liked) const override;
    void toggle_track_like(std::string_view video_id, bool liked) override;
    bool open_media_menu(const MusicItem& item, MediaMenuContext context, ImVec2 position) override;

    void reload_track_likes();

private:
    ui::ContextMenuItems track_menu(const MusicItem& item, MediaMenuContext context);

    MusiqApp& m_app;

    std::map<std::string, TrackLike, std::less<>> m_track_likes;
    TaskScope m_track_like_tasks;
};
