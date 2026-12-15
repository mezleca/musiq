#include "catalog-results.hpp"
#include "../widgets/catalog-card.hpp"
#include "../widgets/channel-card.hpp"
#include "../widgets/spinner.hpp"
#include "../widgets/text.hpp"
#include "../widgets/track-list.hpp"
#include "../../playback/controller.hpp"
#include "../../utils/media.hpp"
#include "../../youtube/catalog-browser.hpp"

#include <algorithm>
#include <utility>

using namespace ui;
using namespace utils::media;

static constexpr float HomeTrackWidth = 260.0f;
static constexpr auto CatalogTrackSubtitle = SubtitleFlags::Type | SubtitleFlags::Artist | SubtitleFlags::Views;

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
    auto& card = parent.add<MediaCardWidget>(item, thumbnails, actions.links, false, 0, CatalogTrackSubtitle);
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
            auto& card = add_track(index, item, thumbnails, false, 0, CatalogTrackSubtitle);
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

static Container& add_section(Container& rows, const MusicShelf& shelf) {
    auto& section = rows.add<Container>("", StackDirection::Vertical);
    section.set_size({grow(), fit()});
    section.set_spacing(10.0f);

    if (!shelf.title.empty()) {
        section.style().padding_bottom(8.0f);
        section.add<MusiqText>(shelf.title, FontWeight::Bold, 22.0f);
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

CatalogResultsWidget::CatalogResultsWidget(std::string id, ThumbnailCache& thumbnails, CatalogActions actions, float inset)
    : NavigationPage(std::move(id), StackDirection::Vertical), m_thumbnails(thumbnails), m_actions(actions), m_inset(inset) {
    set_type_name("CatalogResultsWidget");
    set_size({grow(), grow()});
    set_scrollable(true);

    m_header = &add<Container>("header", StackDirection::Vertical);
    m_header->set_size({grow(), fit()});
    m_header->set_spacing(16.0f);
    m_header_content = &m_header->add<Container>("header-content", StackDirection::Vertical);
    m_header_content->set_size({grow(), fit()});
    m_header_content->set_visible(false);
    m_status = &m_header->add<MusiqText>("");
    m_loading = &m_header->add<SpinnerWidget>();
    m_loading->set_size({grow(), px(24)});
    m_loading->set_visible(false);

    m_results.container = &add<Container>("results", StackDirection::Vertical);
    m_results.container->set_size({grow(), fit()});
    m_results.container->set_spacing(24.0f);
}

void CatalogResultsWidget::load(CatalogBrowser& browser, bool reload) {
    browser.home(reload);
    show(m_results, browser.home_state());
}

bool CatalogResultsWidget::update_results(CatalogBrowser& browser, const CatalogChanges& changes) {
    if (changes.home || (near_bottom() && browser.more_home())) {
        show(m_results, browser.home_state());
    }
    return changes.home;
}

bool CatalogResultsWidget::near_bottom() const {
    return layout().size().y > 0.0f && scroll().max().y - scroll().position().y < 400.0f;
}

NavigationScrollStyle CatalogResultsWidget::navigation_scroll_style() const {
    return {};
}

void CatalogResultsWidget::show(CatalogRows& rows, const CatalogPageState& state, const char* idle_message) {
    auto& container = *rows.container;

    // clear rows before releasing the page their cards reference
    if (rows.page != state.page) {
        container.clear();
        rows.page = state.page;
        rows.next_shelf = 0;
        scroll().seek_to({0.0f, 0.0f}, ScrollBehavior::Instant);
    }

    // pagination appends to the same page, so resume at the first unrendered shelf
    if (rows.page) {
        for (; rows.next_shelf < rows.page->shelves.size(); ++rows.next_shelf) {
            append_shelf(rows, rows.next_shelf);
        }
    }

    auto* placeholder = container.find("loading");

    // show skeletons before the first page and keep existing rows visible during pagination
    if (state.loading && !rows.page) {
        if (!placeholder) {
            auto& tracks = container.add<TrackList>(m_actions.links, "loading");
            tracks.set_size({grow(), fit()});
            tracks.set_spacing(2.0f);
            tracks.set_items(12, [&tracks, this](std::size_t index) -> Node& {
                if (auto* card = tracks.find_track(index, true)) {
                    return *card;
                }
                return tracks.add_track(index, MusicItem{}, m_thumbnails, true);
            });
        }
    } else if (placeholder) {
        container.remove(*placeholder);
    }

    auto status = state.error;
    if (status.empty() && !state.loading) {
        if (!rows.page) {
            status = idle_message;
        } else if (std::ranges::none_of(rows.page->shelves, [](const MusicShelf& shelf) { return !shelf.items.empty(); })) {
            status = "No results found.";
        }
    }

    m_loading->set_visible(state.loading && rows.page && state.error.empty());
    m_status->set_text(std::move(status));
    m_status->set_visible(!m_status->empty());
}

void CatalogResultsWidget::append_shelf(const CatalogRows& rows, std::size_t shelf_index) {
    auto& container = *rows.container;
    const auto& page = rows.page;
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
                static_cast<CatalogTilesWidget&>(*container.children().back()).append(item);
                return;
            }

            container.add<CatalogTilesWidget>(page, shelf_index, 0, 1, m_thumbnails, m_actions);
        } else if (is_channel(item.endpoint)) {
            container.add<ChannelCardWidget>(item, m_thumbnails, m_actions.links);
        } else {
            add_track(container, item, m_thumbnails, m_actions);
        }
        return;
    }

    auto& section = add_section(container, shelf);

    // list pages display carousels as tiles regardless of the item types
    if (shelf.carousel && shelf_layout() == CatalogShelfLayout::List) {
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
            section.style().padding_bottom(8.0f);
            section.add<CatalogTilesWidget>(page, shelf_index, first, end - first, m_thumbnails, m_actions);
        } else if (layout == CatalogCardLayout::Channel) {
            for (auto index = first; index < end; ++index) {
                section.add<ChannelCardWidget>(shelf.items[index], m_thumbnails, m_actions.links);
            }
        } else if (end - first == 1) {
            add_track(section, shelf.items[first], m_thumbnails, m_actions);
        } else if (shelf_layout() == CatalogShelfLayout::Grid) {
            grid_tracks(section, page, shelf_index, first, end, m_thumbnails, m_actions);
        } else {
            section.add<CatalogTracksWidget>(page, shelf_index, first, end - first, m_thumbnails, m_actions);
        }
        first = end;
    }
}

void CatalogResultsWidget::apply_theme_defaults(const Theme& theme) {
    Container::apply_theme_defaults(theme);
    style().padding({m_inset, 0.0f});
}
