#include "catalog-results.hpp"
#include "../theme.hpp"
#include "../widgets/spinner.hpp"
#include "../widgets/text.hpp"
#include "../widgets/catalog-card.hpp"
#include "../widgets/channel-card.hpp"
#include "../widgets/media-cover.hpp"
#include "../../playback/controller.hpp"
#include "../widgets/track-list.hpp"
#include "../../youtube/catalog-browser.hpp"
#include "../../utils/media.hpp"

#include <arbor/surface.hpp>
#include <algorithm>
#include <utility>

using namespace ui;
using namespace utils::media;

static constexpr float HomeTrackWidth = 260.0f;

class channelTabButton final : public MusiqButtonWidget {
public:
    explicit channelTabButton(std::string title) : MusiqButtonWidget(std::move(title)) {}

    void update_selection(bool selected) {
        configure_all_styles([selected](Style& style) {
            style.variables().set("selected_line", FloatValue{selected ? 1.0f : 0.0f, Transition});
        });
    }

    void apply_theme_defaults(const Theme& theme) override {
        MusiqButtonWidget::apply_theme_defaults(theme);

        configure_all_styles([&theme](Style& style) {
            style.background_color(theme.transparent)
                .border_thickness(0.0f)
                .font_size(17.0f)
                .color(theme.text_secondary_color, Transition)
                .padding({8.0f, 6.0f});

            style.variables().set("line_width", FloatValue{0.0f, Transition});
            style.variables().set("line_alpha", FloatValue{0.0f, Transition});
            style.variables().set("selected_line", FloatValue{0.0f, Transition});
        });

        const auto show_line = [this](StyleType state, float alpha) {
            auto& variables = style(state).variables();
            variables.set("line_width", FloatValue{1.0f, Transition});
            variables.set("line_alpha", FloatValue{alpha, Transition});
        };

        show_line(StyleType::HOVER, 0.4f);
        show_line(StyleType::ACTIVE, 1.0f);
    }

    void draw_after() override {
        MusiqButtonWidget::draw_after();

        const auto& variables = computed_style().variables();
        const auto* width = variables.get<FloatValue>("line_width");
        const auto* alpha = variables.get<FloatValue>("line_alpha");
        const auto* selected_line = variables.get<FloatValue>("selected_line");

        const float progress = std::max(width->value, selected_line->value);
        const float line_alpha = std::max(alpha->value, selected_line->value);
        if (line_alpha <= 0.0f) {
            return;
        }

        const auto rect = layout().visual_rect();
        const float eased_width = progress * progress * (3.0f - 2.0f * progress);
        const float half_width = rect.size().x * eased_width * 0.5f;
        const float center = (rect.min.x + rect.max.x) * 0.5f;

        auto color = surface().theme().accent_color.rgba();
        color.w *= line_alpha;

        ImGui::GetWindowDrawList()->AddRectFilled(
            {center - half_width, rect.max.y - 2.0f * dpi_scale()}, {center + half_width, rect.max.y},
            ImGui::ColorConvertFloat4ToU32(color)
        );
    }

private:
    static constexpr float Transition = 0.3f;
};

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

static std::string catalog_page_id(const CatalogPageSource& source) {
    if (const auto* query = std::get_if<std::string>(&source)) {
        return "search-" + *query;
    }

    if (const auto* request = std::get_if<MusicBrowseRequest>(&source)) {
        return "channel-" + request->browse_id;
    }

    return "home";
}

CatalogResultsWidget::CatalogResultsWidget(ThumbnailCache& thumbnails, CatalogActions actions, CatalogPageSource source)
    : NavigationPage(catalog_page_id(source), StackDirection::Vertical), m_thumbnails(thumbnails), m_actions(std::move(actions)),
      m_source(std::move(source)) {
    set_type_name("CatalogResultsWidget");
    set_size({grow(), grow()});
    set_scrollable(true);

    auto& header = add<Container>("header", StackDirection::Vertical);
    header.set_size({grow(), fit()});
    header.set_spacing(is_channel_page() ? 8.0f : 16.0f);
    if (is_search_page()) {
        header.configure_all_styles([](Style& style) { style.padding_top(8.0f); });
    }

    if (is_channel_page()) {
        m_channel_header = &header.add<Container>("channel-details", StackDirection::Horizontal);
        m_channel_header->set_size({grow(), fit()});
        m_channel_header->set_spacing(20.0f);
        m_channel_header->configure_all_styles([](Style& style) { style.padding_top(20.0f); });
        m_channel_cover = &m_channel_header->add<MediaCoverWidget>(m_thumbnails, 208.0f);

        auto& details = m_channel_header->add<Container>("metadata", StackDirection::Vertical);
        details.set_size({grow(), fit()});
        details.set_spacing(8.0f);
        m_channel_title = &details.add<MusiqText>("", FontWeight::Bold, 30.0f);
        m_channel_audience = &details.add<MusiqText>("", FontWeight::Regular, 14.0f);
        for (auto* text : {m_channel_title, m_channel_audience}) {
            text->set_size({grow(), fit()});
            text->set_overflow(TextOverflow::Ellipsis);
        }
        m_channel_header->set_visible(false);
        m_channel_tabs = &header.add<Container>("channel-tabs", StackDirection::Horizontal);
        m_channel_tabs->set_size({grow(), fit()});
        m_channel_tabs->set_spacing(4.0f);
        m_channel_tabs->set_wrap(StackWrap::Wrap);
        m_channel_tabs->set_visible(false);
        set_spacing(12.0f);
    }

    m_status = &header.add<MusiqText>("");
    m_loading = &header.add<SpinnerWidget>();

    m_loading->set_size({grow(), px(24)});
    m_loading->set_visible(false);

    m_rows = &add<Container>("results", StackDirection::Vertical);
    m_rows->set_size({grow(), fit()});
    m_rows->set_spacing(24.0f);
}

const CatalogPageSource& CatalogResultsWidget::source() const {
    return m_source;
}

void CatalogResultsWidget::load(CatalogBrowser& browser, bool reload) {
    if (const auto* query = std::get_if<std::string>(&m_source)) {
        if (query->empty()) {
            // the search page starts empty
            // a submitted query gets its own page
            show({});
            return;
        }

        browser.search(*query, reload);
        show(browser.search_state());
    } else if (const auto* request = std::get_if<MusicBrowseRequest>(&m_source)) {
        browser.channel(*request, reload);
        show_channel(browser);
    } else {
        browser.home(reload);
        show(browser.home_state());
    }
}

bool CatalogResultsWidget::update_results(CatalogBrowser& browser, const CatalogChanges& changes) {
    if (is_search_page()) {
        if (!changes.search || !is_current_search(browser)) {
            return false;
        }

        show(browser.search_state());
        return true;
    }

    if (is_channel_page()) {
        if (changes.channel || (near_bottom() && browser.more_channel_section())) {
            show_channel(browser);
        }
        return changes.channel;
    }

    if (changes.home || (near_bottom() && browser.more_home())) {
        show(browser.home_state());
    }
    return changes.home;
}

bool CatalogResultsWidget::is_search_page() const {
    return std::holds_alternative<std::string>(m_source);
}

bool CatalogResultsWidget::is_current_search(const CatalogBrowser& browser) const {
    const auto* query = std::get_if<std::string>(&m_source);
    return query && !query->empty() && *query == browser.search_query();
}

bool CatalogResultsWidget::is_channel_page() const {
    return std::holds_alternative<MusicBrowseRequest>(m_source);
}

bool CatalogResultsWidget::near_bottom() const {
    return layout().size().y > 0.0f && scroll().max().y - scroll().position().y < 400.0f;
}

NavigationScrollStyle CatalogResultsWidget::navigation_scroll_style() const {
    if (!is_channel_page()) {
        return {};
    }

    const auto gradient_color =
        m_channel_overview && m_channel_overview->channel_header ? m_channel_cover->accent() : std::nullopt;
    return {.background_distance = NavigationGradientHeight, .gradient_color = gradient_color};
}

void CatalogResultsWidget::show_channel(CatalogBrowser& browser) {
    const auto& overview = browser.channel_state().page;

    // section responses may omit the channel header and section links, so only an overview change replaces them
    if (m_channel_overview != overview) {
        m_channel_overview = overview;
        const auto* channel = overview && overview->channel_header ? &*overview->channel_header : nullptr;
        m_channel_header->set_visible(channel != nullptr);

        if (channel) {
            m_channel_cover->set_thumbnails(channel->thumbnails);
            m_channel_title->set_text(channel->title);
            m_channel_audience->set_text(channel->subscribers.empty() ? channel->monthly_listeners : channel->subscribers);
            m_channel_audience->set_visible(!m_channel_audience->empty());
        } else {
            m_channel_cover->set_thumbnails({});
        }

        m_channel_tabs->clear();
        m_channel_tabs->set_visible(overview != nullptr);

        auto add_tab = [&](auto&& title, auto request) {
            auto& tab = m_channel_tabs->add<channelTabButton>(std::forward<decltype(title)>(title));

            tab.on_click([this, &browser, tab_ptr = &tab, request = std::move(request)] {
                browser.select_channel_section(request);
                for (const auto& child : m_channel_tabs->children()) {
                    static_cast<channelTabButton&>(*child).update_selection(child.get() == tab_ptr);
                }

                show(browser.channel_content());
            });
        };

        if (overview) {
            add_tab("Overview", std::nullopt);
            for (const auto& shelf : overview->shelves) {
                if (shelf.browse && !shelf.title.empty()) {
                    add_tab(shelf.title, shelf.browse);
                }
            }
        }
    }

    show(browser.channel_content());
}

void CatalogResultsWidget::show(const CatalogPageState& state) {
    // pagination appends shelves to the existing page, so m_shelf_count still marks the first unrendered shelf
    if (m_page != state.page) {
        m_rows->clear();
        m_singleton_playlists = nullptr;
        m_page = state.page;
        m_shelf_count = 0;
        scroll().seek_to({0.0f, 0.0f}, ScrollBehavior::Instant);
    }

    rebuild();

    if (state.loading && !m_page) {
        if (m_rows->find("loading") == nullptr) {
            auto& tracks = m_rows->add<TrackList>(m_actions.links, "loading");
            tracks.set_size({grow(), fit()});
            tracks.set_spacing(2.0f);
            tracks.set_items(12, [&tracks, this](std::size_t index) -> Node& {
                if (auto* card = tracks.find_track(index, true)) {
                    return *card;
                }
                return tracks.add_track(index, MusicItem{}, m_thumbnails, true);
            });
        }
    } else if (auto* loading = m_rows->find("loading")) {
        m_rows->remove(*loading);
    }

    auto status = state.error;
    if (status.empty() && !state.loading) {
        if (!m_page && !is_channel_page()) {
            status = "Type a query and press Enter.";
        } else if (m_page && std::ranges::none_of(m_page->shelves, [](const MusicShelf& shelf) {
                       return !shelf.items.empty();
                   })) {
            status = "No results found.";
        }
    }

    m_loading->set_visible(state.loading && m_page && state.error.empty());
    m_status->set_text(std::move(status));
    m_status->set_visible(!m_status->empty());
}

void CatalogResultsWidget::rebuild() {
    if (m_page == nullptr) {
        return;
    }

    const auto add_track = [this](Container& parent, const MusicItem& item) -> MediaCardWidget& {
        auto& card = parent.add<MediaCardWidget>(item, m_thumbnails, m_actions.links);
        card.set_id(item.endpoint.video_id);
        bind_track(card, item, m_actions);
        return card;
    };

    for (; m_shelf_count < m_page->shelves.size(); ++m_shelf_count) {
        const auto shelf_index = m_shelf_count;
        const auto& shelf = m_page->shelves[shelf_index];
        if (shelf.items.empty()) {
            m_singleton_playlists = nullptr;
            continue;
        }

        if (!shelf.carousel && shelf.title.empty() && shelf.items.size() == 1 && !shelf.continuation) {
            const auto* item = &shelf.items.front();
            if (is_playlist_destination(item->endpoint)) {
                if (m_singleton_playlists) {
                    m_singleton_playlists->append(*item);
                } else {
                    m_singleton_playlists = &m_rows->add<CatalogTilesWidget>(m_page, shelf_index, 0, 1, m_thumbnails, m_actions);
                }
            } else {
                m_singleton_playlists = nullptr;
                if (is_channel(item->endpoint)) {
                    m_rows->add<ChannelCardWidget>(*item, m_thumbnails, m_actions.links);
                } else {
                    add_track(*m_rows, *item);
                }
            }

            continue;
        }

        m_singleton_playlists = nullptr;
        auto& section = m_rows->add<Container>("", StackDirection::Vertical);
        section.set_size({grow(), fit()});
        section.set_spacing(10.0f);

        if (!shelf.title.empty()) {
            section.configure_all_styles([](Style& style) { style.padding_bottom(8.0f); });
            section.add<MusiqText>(shelf.title, FontWeight::Bold, 22.0f);
        }

        if (shelf.carousel && is_search_page()) {
            section.add<CatalogTilesWidget>(m_page, shelf_index, 0, shelf.items.size(), m_thumbnails, m_actions);
            continue;
        }

        const auto card_layout = [&shelf](const MusicItem& item) {
            if (is_playlist_destination(item.endpoint) || (shelf.carousel && item.endpoint.video_id.empty())) {
                return CatalogCardLayout::Tile;
            }
            return is_channel(item.endpoint) ? CatalogCardLayout::Channel : CatalogCardLayout::Track;
        };

        for (std::size_t first = 0; first < shelf.items.size();) {
            const auto layout = card_layout(shelf.items[first]);

            std::size_t end = first + 1;
            while (end < shelf.items.size() && card_layout(shelf.items[end]) == layout) {
                ++end;
            }

            if (layout == CatalogCardLayout::Tile) {
                section.configure_all_styles([](Style& style) { style.padding_bottom(8.0f); });
                section.add<CatalogTilesWidget>(m_page, shelf_index, first, end - first, m_thumbnails, m_actions);
            } else if (layout == CatalogCardLayout::Channel) {
                for (auto index = first; index < end; ++index) {
                    section.add<ChannelCardWidget>(shelf.items[index], m_thumbnails, m_actions.links);
                }
            } else if (!is_search_page() && end - first > 1) {
                for (auto index = first; index < end; index += 2) {
                    auto& row = section.add<Container>("tracks", StackDirection::Horizontal);
                    row.set_size({grow(), fit()});
                    row.set_spacing(10.0f);
                    row.set_wrap(StackWrap::Wrap);

                    for (auto track = index; track < std::min(index + 2, end); ++track) {
                        add_track(row, shelf.items[track]).set_size({{grow(), px(HomeTrackWidth), percent(100.0f)}, fit()});
                    }
                }
            } else if (end - first == 1) {
                add_track(section, shelf.items[first]);
            } else {
                section.add<CatalogTracksWidget>(m_page, shelf_index, first, end - first, m_thumbnails, m_actions);
            }

            first = end;
        }
    }
}

void CatalogResultsWidget::apply_theme_defaults(const Theme& theme) {
    Container::apply_theme_defaults(theme);

    const float inset = is_channel_page() ? 32.0f : 24.0f;
    configure_all_styles([inset](Style& style) { style.padding({inset, 0.0f}); });
    if (m_channel_cover) {
        m_channel_cover->configure_all_styles([](Style& style) {
            style.box_shadow({.offset = {0.0f, 6.0f}, .blur = 24.0f, .color = rgba(0.0f, 0.0f, 0.0f, 0.45f)});
        });
    }
}
