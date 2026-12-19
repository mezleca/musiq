#pragma once

#include "../../youtube/schema/catalog.hpp"

#include <arbor/style/color.hpp>
#include <memory>
#include <optional>

namespace ui {
    class Container;
}

class ThumbnailCache;
class MediaLinkHandler;
class MediaMenuHandler;
class PlaybackController;

enum class CatalogShelfLayout {
    Grid,
    List,
};

struct ResultSectionOptions {
    CatalogShelfLayout tracks = CatalogShelfLayout::Grid;
    bool channel_cards = false;
    float section_bottom_padding = 8.0f;
    std::optional<float> spacing{};
    bool force_rows = false;
    bool show_titles = true;
};

struct CatalogActions {
    MediaLinkHandler& links;
    MediaMenuHandler& menu;
    PlaybackController& playback;
};

struct CatalogRows {
    ui::Container* container = nullptr;
    std::shared_ptr<const MusicPage> page{};
    std::size_t next_shelf = 0;
    std::optional<ui::Color> cover_accent{};
    std::optional<std::size_t> only_shelf{};
};

void append_result_section(
    const CatalogRows& rows, std::size_t shelf_index, ThumbnailCache& thumbnails, const CatalogActions& actions,
    ResultSectionOptions options
);
