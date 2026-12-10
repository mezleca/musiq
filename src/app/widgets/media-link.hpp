#pragma once

#include <arbor/layout/container.hpp>
#include <string>

class MediaLinkHandler;
struct MusicItem;
struct MusicTextRun;

class mediaBylineWidget final : public ui::Container {
public:
    explicit mediaBylineWidget(MediaLinkHandler& links);
    void set_item(const MusicItem& item, std::string label = {});
    void set_author(const MusicTextRun& author);

private:
    MediaLinkHandler& m_links;
};
