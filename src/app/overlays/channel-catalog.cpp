#include "channel-catalog.hpp"
#include "catalog-shelves.hpp"
#include "../theme.hpp"
#include "../widgets/button.hpp"
#include "../widgets/media-cover.hpp"
#include "../widgets/text.hpp"
#include "../../youtube/catalog-browser.hpp"

#include <arbor/surface.hpp>
#include <algorithm>
#include <utility>

using namespace ui;

class channelTabButton final : public MusiqButtonWidget {
public:
    explicit channelTabButton(std::string title) : MusiqButtonWidget(std::move(title)) {}

    void update_selection(bool selected) {
        configure_all_styles([selected](Style& style) {
            style.variables().set("selected_line", FloatValue{selected ? 1.0f : 0.0f, Transition});
        });
    }

private:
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

        for (const auto state : {StyleType::HOVER, StyleType::ACTIVE}) {
            auto& variables = style(state).variables();
            variables.set("line_width", FloatValue{1.0f, Transition});
            variables.set("line_alpha", FloatValue{0.4f, Transition});
        }
    }

    void draw_after() override {
        MusiqButtonWidget::draw_after();
        const auto& variables = computed_style().variables();
        const auto* width = variables.get<FloatValue>("line_width");
        const auto* alpha = variables.get<FloatValue>("line_alpha");
        const auto* selected = variables.get<FloatValue>("selected_line");
        if (!width || !alpha || !selected) {
            return;
        }

        const float opacity = std::max(alpha->value, selected->value);
        if (opacity <= 0.0f) {
            return;
        }

        const auto rect = layout().visual_rect();
        const float progress = std::max(width->value, selected->value);
        const float eased_width = progress * progress * (3.0f - 2.0f * progress);
        const float half_width = rect.size().x * eased_width * 0.5f;
        const float center = (rect.min.x + rect.max.x) * 0.5f;
        auto color = surface().theme().accent_color.rgba();
        color.w *= opacity;
        ImGui::GetWindowDrawList()->AddRectFilled(
            {center - half_width, rect.max.y - 2.0f * dpi_scale()}, {center + half_width, rect.max.y},
            ImGui::ColorConvertFloat4ToU32(color)
        );
    }

    static constexpr float Transition = 0.3f;
};

ChannelCatalogOverlay::ChannelCatalogOverlay(MusicBrowseRequest request, ThumbnailCache& thumbnails, CatalogActions actions)
    : CatalogResultsWidget("channel-" + request.browse_id, thumbnails, actions, 32.0f), m_request(std::move(request)) {
    set_spacing(12.0f);
    m_header->set_spacing(8.0f);
    m_header_content->set_spacing(8.0f);

    m_channel_header = &m_header_content->add<Container>("channel-details", StackDirection::Horizontal);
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

    m_channel_tabs = &m_header_content->add<Container>("channel-tabs", StackDirection::Horizontal);
    m_channel_tabs->set_size({grow(), fit()});
    m_channel_tabs->set_spacing(4.0f);
    m_channel_tabs->set_wrap(StackWrap::Wrap);
}

void ChannelCatalogOverlay::load(CatalogBrowser& browser, bool reload) {
    browser.channel(m_request, reload);
    show_channel(browser);
}

bool ChannelCatalogOverlay::update_results(CatalogBrowser& browser, const CatalogChanges& changes) {
    if (changes.channel || (near_bottom() && browser.more_channel_section())) {
        show_channel(browser);
    }

    return changes.channel;
}

void ChannelCatalogOverlay::append_shelf(const CatalogRows& rows, std::size_t index) {
    CatalogShelves(*rows.container, m_thumbnails, m_actions).append(rows.page, index, CatalogShelves::Layout::Grid);
}

NavigationScrollStyle ChannelCatalogOverlay::navigation_scroll_style() const {
    const auto gradient_color =
        m_channel_overview && m_channel_overview->channel_header ? m_channel_cover->accent() : std::nullopt;
    return {.background_distance = NavigationGradientHeight, .gradient_color = gradient_color};
}

void ChannelCatalogOverlay::select_panel(std::size_t index) {
    // keep the old panel's rows and pagination cursor for the next visit
    const auto& tabs = m_channel_tabs->children();
    m_sections[m_selected_section].container->set_visible(false);
    static_cast<channelTabButton&>(*tabs[m_selected_section]).update_selection(false);
    m_selected_section = index;
    m_sections[index].container->set_visible(true);
    static_cast<channelTabButton&>(*tabs[index]).update_selection(true);
    scroll().seek_to({0.0f, 0.0f}, ScrollBehavior::Instant);
}

void ChannelCatalogOverlay::show_channel(CatalogBrowser& browser) {
    const auto& overview = browser.channel_state().page;

    // rebuild the header and tabs only when the overview changes because sections can omit both
    if (m_channel_overview != overview) {
        m_channel_overview = overview;
        m_header_content->set_visible(overview != nullptr);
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

        // replace the panels only when the overview supplies a new set of tabs
        m_results.container->clear();
        m_sections.clear();
        m_selected_section = 0;

        if (overview) {
            const auto add_tab = [&](std::string title, std::optional<MusicBrowseRequest> request) {
                const auto index = m_sections.size();

                auto& panel = m_results.container->add<Container>("section-" + std::to_string(index), StackDirection::Vertical);
                panel.set_size({grow(), fit()});
                panel.set_spacing(24.0f);

                const bool selected = request == browser.channel_section();
                panel.set_visible(selected);
                m_sections.push_back({.container = &panel, .page = {}});

                if (selected) {
                    m_selected_section = index;
                }

                auto& tab = m_channel_tabs->add<channelTabButton>(std::move(title));
                tab.update_selection(selected);
                tab.on_click([this, &browser, index, request = std::move(request)] {
                    if (!browser.select_channel_section(request)) {
                        return;
                    }

                    select_panel(index);
                    show(m_sections[index], browser.channel_content());
                });
            };

            add_tab("Overview", std::nullopt);

            for (const auto& shelf : overview->shelves) {
                if (shelf.browse && !shelf.title.empty()) {
                    add_tab(shelf.title, shelf.browse);
                }
            }
        }
    }

    // reloading the channel resets the browser selection before the new overview arrives
    if (m_selected_section != 0 && !browser.channel_section()) {
        select_panel(0);
    }

    auto& rows = m_sections.empty() ? m_results : m_sections[m_selected_section];
    show(rows, browser.channel_content());
}

void ChannelCatalogOverlay::apply_theme_defaults(const Theme& theme) {
    CatalogResultsWidget::apply_theme_defaults(theme);

    m_channel_cover->configure_all_styles([](Style& style) {
        style.box_shadow({.offset = {0.0f, 6.0f}, .blur = 24.0f, .color = rgba(0.0f, 0.0f, 0.0f, 0.45f)});
    });
}
