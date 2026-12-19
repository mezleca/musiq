#include "results-page.hpp"
#include "../widgets/catalog-card.hpp"
#include "../widgets/media-cover.hpp"
#include "../widgets/text.hpp"
#include "../widgets/track-list.hpp"
#include "../../youtube/catalog-browser.hpp"

#include <algorithm>
#include <utility>

using namespace ui;

static const MediaCoverWidget* first_result_cover(const Node& node) {
    if (!node.visible() || node.removal_pending()) return nullptr;

    if (const auto* cover = dynamic_cast<const MediaCoverWidget*>(&node)) {
        return cover->awaiting_artwork() || cover->accent() ? cover : nullptr;
    }

    for (const auto& child : node.children()) {
        if (const auto* cover = first_result_cover(*child)) return cover;
    }

    return nullptr;
}

ResultsPage::ResultsPage(std::string id, ThumbnailCache& thumbnails, CatalogActions actions, float inset)
    : OverlayBase(std::move(id), StackDirection::Vertical), m_thumbnails(thumbnails), m_actions(actions), m_inset(inset) {
    set_type_name("ResultsPage");
    set_size({grow(), grow()});
    set_scrollable(true);

    m_header = &add<Container>("header", StackDirection::Vertical);
    m_header->set_size({grow(), fit()});
    m_header->set_spacing(16.0f);
    m_header_content = &m_header->add<Container>("header-content", StackDirection::Vertical);
    m_header_content->set_size({grow(), fit()});
    m_header_content->set_visible(false);
    m_status = &m_header->add<MusiqText>("");

    m_results.container = &add<Container>("results", StackDirection::Vertical);
    m_results.container->set_size({grow(), fit()});
    m_results.container->set_spacing(24.0f);
}

bool ResultsPage::near_bottom() const {
    return layout().size().y > 0.0f && scroll().max().y - scroll().position().y < 400.0f;
}

void ResultsPage::set_gradient_source(CatalogRows& rows) {
    if (!m_gradient_source) {
        set_cover_gradient([this] { return m_gradient_source->cover_accent; });
    }
    m_gradient_source = &rows;
}

void ResultsPage::on_update(float) {
    if (!m_gradient_source || !m_gradient_source->page || m_gradient_source->cover_accent) return;

    if (const auto* cover = first_result_cover(*m_gradient_source->container)) {
        m_gradient_source->cover_accent = cover->accent();
    }
}

void ResultsPage::show(CatalogRows& rows, const CatalogPageState& state, const char* idle_message, ResultSectionOptions options) {
    auto& container = *rows.container;

    // clear rows before releasing the page their cards reference
    if (rows.page != state.page) {
        container.clear();
        rows.page = state.page;
        rows.next_shelf = rows.only_shelf.value_or(0);
        rows.cover_accent.reset();
        scroll().seek_to({0.0f, 0.0f}, ScrollBehavior::Instant);
    }

    // pagination appends to the same page, so resume at the first unrendered shelf
    if (rows.page) {
        const auto end = rows.only_shelf ? *rows.only_shelf + 1 : rows.page->shelves.size();
        for (; rows.next_shelf < end; ++rows.next_shelf) {
            append_result_section(rows, rows.next_shelf, m_thumbnails, m_actions, options);
        }
    }

    auto* placeholder = container.find("loading");

    // show skeletons before the first page and keep existing rows visible during pagination
    if (state.loading && !rows.page) {
        if (!placeholder) {
            auto& tracks = container.add<TrackList>(m_actions.links, "loading");
            tracks.set_size({grow(), fit()});
            tracks.set_spacing(options.spacing.value_or(2.0f));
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

    m_status->set_text(std::move(status));
    m_status->set_visible(!m_status->empty());
}

void ResultsPage::apply_theme_defaults(const Theme& theme) {
    Container::apply_theme_defaults(theme);
    style().padding({m_inset, 0.0f});
}
