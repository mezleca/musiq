#pragma once

#include "widgets/context-menu.hpp"
#include "media-link-handler.hpp"

class MusiqApp;

class MediaActions final : public MediaLinkHandler, public MediaMenuHandler {
public:
    explicit MediaActions(MusiqApp& app) : m_app(app) {}

    bool supports(const MusicEndpoint& endpoint) const override;
    void open(const MusicItem& item) override;
    bool open_media_menu(const MusicItem& item, MediaMenuContext context, ImVec2 position) override;

private:
    MusiqApp& m_app;
};
