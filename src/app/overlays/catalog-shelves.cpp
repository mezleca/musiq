#include "catalog-shelves.hpp"
#include "../widgets/text.hpp"
#include "../widgets/catalog-card.hpp"
#include "../widgets/channel-card.hpp"
#include "../../playback/controller.hpp"
#include "../widgets/track-list.hpp"
#include "../../utils/media.hpp"

#include <algorithm>
#include <utility>

using namespace ui;
using namespace utils::media;

static constexpr float HomeTrackWidth = 260.0f;

enum class CatalogCardLayout {
    Track,
    Channel,
    Tile,
};

static void bind_track(MediaCardWidget& card, const MusicItem& item, const CatalogActions& actions) {
    card.set_enabled(is_playable(item));
    card.on_click([&item, &actions] { actions.playback.play(item); });
    attach_context_menu(card, [&item, &actions](ImVec2 position) { return actions.menu.open_media_menu(item, {}, position); });
}

static MediaCardWidget&
add_track(Container& parent, const MusicItem& item, ThumbnailCache& thumbnails, const CatalogActions& actions) {
    auto& card = parent.add<MediaCardWidget>(item, thumbnails, actions.links);
    card.set_id(item.endpoint.video_id);
    bind_track(card, item, actions);
    return card;
}

static bool is_loose_result(const MusicShelf& shelf) {
    return !shelf.carousel && shelf.title.empty() && shelf.items.size() == 1 && !shelf.continuation;
}

class CatalogTracksWidget final : public TrackList {
public:
    CatalogTracksWidget(
        std::shared_ptr<const MusicPage> page, std::size_t shelf, std::size_t first, std::size_t count,
        ThumbnailCache& thumbnails, const CatalogActions& actions
    )
        : TrackList(actions.links) {
        set_size({grow(), fit()});
        set_spacing(2.0f);

        set_items(count, [this, page, shelf, first, &thumbnails, &actions](std::size_t index) -> Node& {
            if (auto* existing = find_track(index)) {
                return *existing;
            }

            const auto& item = page->shelves[shelf].items[first + index];
            auto& card = add_track(index, item, thumbnails);
            bind_track(card, item, actions);
            return card;
        });
    }
};

class CatalogTilesWidget final : public Container {
public:
    CatalogTilesWidget(
        std::shared_ptr<const MusicPage> page, std::size_t shelf, std::size_t first, std::size_t count,
        ThumbnailCache& thumbnails, const CatalogActions& actions
    )
        : Container("tiles", StackDirection::Horizontal), m_page(std::move(page)), m_thumbnails(thumbnails), m_actions(actions) {
        set_size({grow(), fit()});
        set_spacing(24.0f);
        set_wrap(StackWrap::Wrap);

        for (std::size_t index = first; index < first + count; ++index) {
            append(m_page->shelves[shelf].items[index]);
        }
    }

    void append(const MusicItem& item) {
        if (is_channel(item.endpoint)) {
            add<ChannelCardWidget>(item, m_thumbnails, m_actions.links, true);
            return;
        }

        add<CatalogTileWidget>(item, m_thumbnails, m_actions.links, m_actions.menu, m_actions.playback);
    }

private:
    std::shared_ptr<const MusicPage> m_page;
    ThumbnailCache& m_thumbnails;
    const CatalogActions& m_actions;
};

CatalogShelves::CatalogShelves(Container& rows, ThumbnailCache& thumbnails, const CatalogActions& actions)
    : m_rows(rows), m_thumbnails(thumbnails), m_actions(actions) {}

static Container& add_section(Container& rows, const MusicShelf& shelf) {
    auto& section = rows.add<Container>("", StackDirection::Vertical);
    section.set_size({grow(), fit()});
    section.set_spacing(10.0f);

    if (!shelf.title.empty()) {
        section.configure_all_styles([](Style& style) { style.padding_bottom(8.0f); });
        section.add<MusiqText>(shelf.title, FontWeight::Bold, 22.0f);
    }

    return section;
}

void CatalogShelves::append(const std::shared_ptr<const MusicPage>& page, std::size_t shelf_index, Layout track_layout) {
    const auto& shelf = page->shelves[shelf_index];
    if (shelf.items.empty()) {
        return;
    }

    // render lone untitled results directly in the catalog instead of wrapping them in a section
    if (is_loose_result(shelf)) {
        const auto& item = shelf.items.front();
        if (is_playlist_destination(item.endpoint)) {
            const auto* previous = shelf_index == 0 ? nullptr : &page->shelves[shelf_index - 1];
            // the last row holds the preceding loose playlist even across pagination
            if (previous && is_loose_result(*previous) && is_playlist_destination(previous->items.front().endpoint)) {
                static_cast<CatalogTilesWidget&>(*m_rows.children().back()).append(item);
                return;
            }

            m_rows.add<CatalogTilesWidget>(page, shelf_index, 0, 1, m_thumbnails, m_actions);
        } else if (is_channel(item.endpoint)) {
            m_rows.add<ChannelCardWidget>(item, m_thumbnails, m_actions.links);
        } else {
            add_track(m_rows, item, m_thumbnails, m_actions);
        }
        return;
    }

    auto& section = add_section(m_rows, shelf);

    // list pages display carousels as tiles regardless of the item types
    if (shelf.carousel && track_layout == Layout::List) {
        section.add<CatalogTilesWidget>(page, shelf_index, 0, shelf.items.size(), m_thumbnails, m_actions);
        return;
    }

    const auto card_layout = [&shelf](const MusicItem& item) {
        if (is_playlist_destination(item.endpoint) || (shelf.carousel && item.endpoint.video_id.empty())) {
            return CatalogCardLayout::Tile;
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

        if (layout == CatalogCardLayout::Tile) {
            section.configure_all_styles([](Style& style) { style.padding_bottom(8.0f); });
            section.add<CatalogTilesWidget>(page, shelf_index, first, end - first, m_thumbnails, m_actions);
        } else if (layout == CatalogCardLayout::Channel) {
            for (auto index = first; index < end; ++index) {
                section.add<ChannelCardWidget>(shelf.items[index], m_thumbnails, m_actions.links);
            }
        } else if (end - first == 1) {
            add_track(section, shelf.items[first], m_thumbnails, m_actions);
        } else if (track_layout == Layout::Grid) {
            grid_tracks(section, page, shelf_index, first, end);
        } else {
            section.add<CatalogTracksWidget>(page, shelf_index, first, end - first, m_thumbnails, m_actions);
        }
        first = end;
    }
}

void CatalogShelves::grid_tracks(
    Container& section, const std::shared_ptr<const MusicPage>& page, std::size_t shelf, std::size_t first, std::size_t end
) {
    for (auto index = first; index < end; index += 2) {
        auto& row = section.add<Container>("tracks", StackDirection::Horizontal);
        row.set_size({grow(), fit()});
        row.set_spacing(10.0f);
        row.set_wrap(StackWrap::Wrap);

        for (auto track = index; track < std::min(index + 2, end); ++track) {
            add_track(row, page->shelves[shelf].items[track], m_thumbnails, m_actions)
                .set_size({{grow(), px(HomeTrackWidth), percent(100.0f)}, fit()});
        }
    }
}
