#pragma once

#include "widgets/context-menu.hpp"
#include "media-link-handler.hpp"

class MusiqApp;

class MediaActions final : public MediaLinkHandler, public MediaMenuHandler {
public:
    explicit MediaActions(MusiqApp& app) : m_app(app) {}

    bool supports(const MusicEndpoint& endpoint) const override;
    void open(const MusicItem& item) override;
    bool track_liked(std::string_view video_id, bool liked) const override;
    void toggle_track_like(std::string_view video_id, bool liked) override;
    bool open_media_menu(const MusicItem& item, MediaMenuContext context, ImVec2 position) override;

private:
    MusiqApp& m_app;
};
