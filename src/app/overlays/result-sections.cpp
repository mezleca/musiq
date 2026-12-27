#include "result-sections.hpp"
#include "../media-link-handler.hpp"
#include "../widgets/catalog-card.hpp"
#include "../widgets/channel-card.hpp"
#include "../widgets/media-card.hpp"
#include "../widgets/text.hpp"
#include "../widgets/track-list.hpp"
#include "../../playback/controller.hpp"
#include "../../utils/media.hpp"

#include <algorithm>
#include <utility>

using namespace ui;
using namespace utils::media;

catalogResultsPanel::catalogResultsPanel(std::string id) : skeletonNode(std::move(id), StackDirection::Vertical) {
    set_size({grow(), fit()});
    m_content = &add<Container>("content", StackDirection::Vertical);
    m_content->set_size({grow(), fit()});
}

void catalogResultsPanel::set_loading(bool loading) {
    show_skeleton(*m_content, loading);
}

Node& catalogResultsPanel::build_skeleton() {
    auto& skeleton = add<Container>("skeleton", StackDirection::Vertical);
    skeleton.set_size({grow(), fit()});
    skeleton.set_spacing(2.0f);
    for (std::size_t index = 0; index < 12; ++index) {
        skeleton.add<MediaCardWidget>();
    }
    return skeleton;
}

static constexpr float HomeTrackWidth = 260.0f;
static constexpr auto CatalogTrackSubtitle = SubtitleFlags::Type | SubtitleFlags::Artist | SubtitleFlags::Views;

enum class CatalogCardLayout {
    Track,
    Channel,
    Catalog,
};

static void bind_track(MediaCardWidget& card, const MusicItem& item, const CatalogActions& actions) {
    card.set_enabled(is_playable(item));
    card.on_click([&item, &actions] { actions.playback.play(item); });
    attach_context_menu(card, [&item, &actions](ImVec2 position) { return actions.menu.open_media_menu(item, {}, position); });
}

static MediaCardWidget&
add_track(Container& parent, const MusicItem& item, ThumbnailCache& thumbnails, const CatalogActions& actions) {
    auto& card = parent.add<MediaCardWidget>(item, thumbnails, actions.links, 0, CatalogTrackSubtitle);
    card.set_id(item.endpoint.video_id);
    bind_track(card, item, actions);
    return card;
}

static void add_catalog_row(Container& parent, const MusicItem& item, ThumbnailCache& thumbnails, const CatalogActions& actions) {
    if (!actions.links.supports(item.endpoint)) {
        add_track(parent, item, thumbnails, actions);
        return;
    }

    auto& card = parent.add<MediaCardWidget>(item, thumbnails, actions.links, 0, CatalogTrackSubtitle);
    card.on_click([&item, &actions] { actions.links.open(item); });
    attach_context_menu(card, [&item, &actions](ImVec2 position) { return actions.menu.open_media_menu(item, {}, position); });
}

static bool is_loose_result(const MusicShelf& shelf) {
    return !shelf.carousel && shelf.title.empty() && shelf.items.size() == 1 && !shelf.continuation;
}

static bool uses_catalog_card(const MusicItem& item, ResultSectionOptions options) {
    return is_playlist_destination(item.endpoint) || (!options.force_rows && options.channel_cards && is_channel(item.endpoint));
}

class CatalogTracksWidget final : public TrackList {
public:
    CatalogTracksWidget(
        std::shared_ptr<const MusicPage> page, std::size_t shelf, std::size_t first, std::size_t count,
        ThumbnailCache& thumbnails, const CatalogActions& actions, float spacing
    )
        : TrackList(actions.links, thumbnails) {
        set_size({grow(), fit()});
        set_spacing(spacing);

        set_items(count, [this, page, shelf, first, &actions](std::size_t index) -> Node& {
            const auto& item = page->shelves[shelf].items[first + index];
            auto [card, needs_binding] = track_row(index, &item, 0, CatalogTrackSubtitle);
            if (needs_binding) bind_track(card, item, actions);
            return card;
        });
    }
};

class CatalogTilesWidget final : public Container {
public:
    CatalogTilesWidget(
        std::shared_ptr<const MusicPage> page, std::size_t shelf, std::size_t first, std::size_t count,
        ThumbnailCache& thumbnails, const CatalogActions& actions, std::optional<float> spacing
    )
        : Container("tiles", StackDirection::Horizontal), m_page(std::move(page)), m_thumbnails(thumbnails), m_actions(actions) {
        set_size({grow(), fit()});
        set_spacing(spacing.value_or(24.0f));
        set_wrap(StackWrap::Wrap);
        style().overflow(Overflow::Hidden);

        for (std::size_t index = first; index < first + count; ++index) {
            append(m_page->shelves[shelf].items[index]);
        }
    }

    void append(const MusicItem& item) {
        if (is_channel(item.endpoint)) {
            add<ChannelCard>(item, m_thumbnails, m_actions.links);
            return;
        }

        add<CatalogTileWidget>(item, m_thumbnails, m_actions.links, m_actions.menu, m_actions.playback);
    }

private:
    std::shared_ptr<const MusicPage> m_page;
    ThumbnailCache& m_thumbnails;
    const CatalogActions& m_actions;
};

static Container& add_section(Container& rows, const MusicShelf& shelf, ResultSectionOptions options) {
    auto& section = rows.add<Container>("", StackDirection::Vertical);
    section.set_size({grow(), fit()});
    section.set_spacing(options.spacing.value_or(10.0f));
    section.style().overflow(Overflow::Hidden);

    if (!shelf.title.empty()) {
        section.style().padding_bottom(options.section_bottom_padding);
        if (options.show_titles) {
            section.add<MusiqText>(shelf.title, FontWeight::Bold, 22.0f);
        }
    }

    return section;
}

static void grid_tracks(
    Container& section, const std::shared_ptr<const MusicPage>& page, std::size_t shelf, std::size_t first, std::size_t end,
    ThumbnailCache& thumbnails, const CatalogActions& actions
) {
    for (auto index = first; index < end; index += 2) {
        auto& row = section.add<Container>("tracks", StackDirection::Horizontal);
        row.set_size({grow(), fit()});
        row.set_spacing(10.0f);
        row.set_wrap(StackWrap::Wrap);

        for (auto track = index; track < std::min(index + 2, end); ++track) {
            add_track(row, page->shelves[shelf].items[track], thumbnails, actions)
                .set_size({{grow(), px(HomeTrackWidth), percent(100.0f)}, fit()});
        }
    }
}

void append_result_section(
    const CatalogRows& rows, std::size_t shelf_index, ThumbnailCache& thumbnails, const CatalogActions& actions,
    ResultSectionOptions options
) {
    auto& container = rows.container->content();
    const auto& page = rows.page;
    const auto& shelf = page->shelves[shelf_index];
    if (shelf.items.empty()) {
        return;
    }

    // place lone untitled results directly in the parent
    if (is_loose_result(shelf)) {
        const auto& item = shelf.items.front();
        if (uses_catalog_card(item, options)) {
            if (options.force_rows) {
                add_catalog_row(container, item, thumbnails, actions);
                return;
            }

            const auto* previous = shelf_index == rows.only_shelf.value_or(0) ? nullptr : &page->shelves[shelf_index - 1];
            // reuse the preceding tile row across pagination
            if (previous && is_loose_result(*previous) && uses_catalog_card(previous->items.front(), options)) {
                static_cast<CatalogTilesWidget&>(*container.children().back()).append(item);
                return;
            }

            container.add<CatalogTilesWidget>(page, shelf_index, 0, 1, thumbnails, actions, options.spacing);
        } else if (is_channel(item.endpoint)) {
            container.add<RowChannelCard>(item, thumbnails, actions.links);
        } else {
            add_track(container, item, thumbnails, actions);
        }
        return;
    }

    auto& section = add_section(container, shelf, options);

    // keep carousels as tiles unless the page requires rows
    if (shelf.carousel && options.tracks == CatalogShelfLayout::List && !options.force_rows) {
        section.add<CatalogTilesWidget>(page, shelf_index, 0, shelf.items.size(), thumbnails, actions, options.spacing);
        return;
    }

    const auto card_layout = [&shelf, options](const MusicItem& item) {
        if (uses_catalog_card(item, options)) {
            return CatalogCardLayout::Catalog;
        }
        if (shelf.carousel && item.endpoint.video_id.empty() && (!options.force_rows || !is_channel(item.endpoint))) {
            return CatalogCardLayout::Catalog;
        }
        return is_channel(item.endpoint) ? CatalogCardLayout::Channel : CatalogCardLayout::Track;
    };

    // group only adjacent cards of the same layout to preserve the order of mixed results
    for (std::size_t first = 0; first < shelf.items.size();) {
        const auto layout = card_layout(shelf.items[first]);
        std::size_t end = first + 1;
        while (end < shelf.items.size() && card_layout(shelf.items[end]) == layout) {
            ++end;
        }

        if (layout == CatalogCardLayout::Catalog) {
            section.style().padding_bottom(options.section_bottom_padding);
            if (options.force_rows) {
                for (auto index = first; index < end; ++index) {
                    add_catalog_row(section, shelf.items[index], thumbnails, actions);
                }
            } else {
                section.add<CatalogTilesWidget>(page, shelf_index, first, end - first, thumbnails, actions, options.spacing);
            }
        } else if (layout == CatalogCardLayout::Channel) {
            for (auto index = first; index < end; ++index) {
                section.add<RowChannelCard>(shelf.items[index], thumbnails, actions.links);
            }
        } else if (end - first == 1) {
            add_track(section, shelf.items[first], thumbnails, actions);
        } else if (options.tracks == CatalogShelfLayout::Grid) {
            grid_tracks(section, page, shelf_index, first, end, thumbnails, actions);
        } else {
            section.add<CatalogTracksWidget>(
                page, shelf_index, first, end - first, thumbnails, actions, options.spacing.value_or(2.0f)
            );
        }
        first = end;
    }
}
