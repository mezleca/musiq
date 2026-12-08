#pragma once

#include <arbor/layout/container.hpp>

class MediaLinkHandler;
struct MusicItem;

class mediaBylineWidget final : public ui::Container {
public:
    explicit mediaBylineWidget(MediaLinkHandler& links);
    void set_item(const MusicItem& item);

private:
    MediaLinkHandler& m_links;
};
