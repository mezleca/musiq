#pragma once

#include "../../youtube/schema/catalog.hpp"
#include "../widgets/skeleton-node.hpp"

#include <arbor/layout/container.hpp>
#include <arbor/style/color.hpp>
#include <memory>
#include <optional>
#include <string>

class ThumbnailCache;
class MediaLinkHandler;
class MediaMenuHandler;
class PlaybackController;

class catalogResultsPanel final : public skeletonNode<ui::Container> {
public:
    explicit catalogResultsPanel(std::string id);
    ui::Container& content() {
        return *m_content;
    }
    void set_loading(bool loading);

protected:
    ui::Node& build_skeleton() override;

private:
    ui::Container* m_content;
};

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
    catalogResultsPanel* container = nullptr;
    std::shared_ptr<const MusicPage> page{};
    std::size_t next_shelf = 0;
    std::optional<ui::Color> cover_accent{};
    std::optional<std::size_t> only_shelf{};
};

void append_result_section(
    const CatalogRows& rows, std::size_t shelf_index, ThumbnailCache& thumbnails, const CatalogActions& actions,
    ResultSectionOptions options
);
