#include "channel-page.hpp"
#include "../theme.hpp"
#include "../widgets/button.hpp"
#include "../widgets/media-cover.hpp"
#include "../widgets/text.hpp"
#include "../../youtube/catalog-browser.hpp"

#include <arbor/surface.hpp>
#include <algorithm>
#include <utility>

using namespace ui;

static constexpr float ChannelAvatarSize = 208.0f;

class channelTabButton final : public MusiqButtonWidget {
public:
    explicit channelTabButton(std::string title) : MusiqButtonWidget(std::move(title)) {}

    void update_selection(bool selected) {
        if (m_selected == selected) {
            return;
        }

        m_selected = selected;
        animator().animate().to(m_selection_progress, selected ? 1.0f : 0.0f, {Transition});
    }

private:
    void apply_theme_defaults(const Theme& theme) override {
        MusiqButtonWidget::apply_theme_defaults(theme);
        set_widget_style(button_style(theme, std::nullopt));
        style()
            .background_color(theme.transparent)
            .border_thickness(0.0f)
            .font_size(17.0f)
            .color(theme.text_secondary_color)
            .padding({8.0f, 6.0f});
    }

    void input_state_changed() override {
        MusiqButtonWidget::input_state_changed();
        update_highlight();
    }

    void disabled_changed() override {
        MusiqButtonWidget::disabled_changed();
        update_highlight();
    }

    void update_highlight() {
        const auto input = subtree_input_state();
        const bool highlighted = enabled() && (input.hovered || input.active);
        if (m_highlighted == highlighted) {
            return;
        }

        m_highlighted = highlighted;
        animator().animate().to(m_highlight_progress, highlighted ? 1.0f : 0.0f, {Transition});
    }

    void draw_after() override {
        MusiqButtonWidget::draw_after();
        const float opacity = std::max(0.4f * m_highlight_progress, m_selection_progress);
        if (opacity <= 0.0f) {
            return;
        }

        const auto rect = layout().visual_rect();
        const float progress = std::max(m_highlight_progress, m_selection_progress);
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
    float m_highlight_progress = 0.0f;
    float m_selection_progress = 0.0f;
    bool m_highlighted = false;
    bool m_selected = false;
};

ChannelPage::ChannelPage(
    MusicBrowseRequest request, ThumbnailCache& thumbnails, CatalogActions actions, const YoutubeMusicSession& session
)
    : ResultsPage("channel-" + request.browse_id, thumbnails, actions, 32.0f), m_request(std::move(request)), m_session(session) {
    set_spacing(12.0f);
    m_header->set_spacing(8.0f);
    m_header_content->set_spacing(8.0f);

    m_channel_header = &m_header_content->add<Container>("channel-details", StackDirection::Horizontal);
    m_channel_header->set_size({grow(), fit()});
    m_channel_header->set_spacing(20.0f);
    m_channel_header->style().padding_top(20.0f);
    m_channel_cover = &m_channel_header->add<MediaCoverWidget>(m_thumbnails, ChannelAvatarSize);
    set_cover_gradient(
        [this] { return m_channel_cover->accent(); }, {.background_distance = NavigationGradientHeight, .cover_mix = 1.0f}
    );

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

void ChannelPage::set_avatars(const std::vector<MusicThumbnail>& avatars) {
    if (!avatars.empty()) m_avatars = avatars;
}

void ChannelPage::load(CatalogBrowser& browser, bool reload) {
    browser.channel(m_request, reload);
    if (browser.channel_state().loading && m_selected_section != 0) {
        m_section_request.reset();
        select_panel(0);
    }
    show_channel(browser);
}

bool ChannelPage::update_results(CatalogBrowser& browser, const CatalogChanges& changes) {
    if (changes.channel || (m_section_request && near_bottom() && browser.more_channel_section(*m_section_request))) {
        show_channel(browser);
    }

    return changes.channel;
}

void ChannelPage::select_panel(std::size_t index) {
    // keep the old panel's rows and pagination cursor for the next visit
    const auto& tabs = m_channel_tabs->children();
    m_sections[m_selected_section].container->set_visible(false);
    static_cast<channelTabButton&>(*tabs[m_selected_section]).update_selection(false);
    m_selected_section = index;
    m_sections[index].container->set_visible(true);
    static_cast<channelTabButton&>(*tabs[index]).update_selection(true);
    scroll().seek_to({0.0f, 0.0f}, ScrollBehavior::Instant);
}

void ChannelPage::show_channel(CatalogBrowser& browser) {
    const auto& overview = browser.channel_state().page;
    const auto* channel = overview && overview->channel_header ? &*overview->channel_header : nullptr;
    const auto& account = m_session.user();
    const auto* owner = account && account->channel_browse_id == m_request.browse_id ? &*account : nullptr;
    std::vector<MusicThumbnail> avatars;
    if (channel) avatars = channel->avatar_thumbnails;
    if (owner) avatars.insert(avatars.end(), owner->avatars.begin(), owner->avatars.end());
    avatars.insert(avatars.end(), m_avatars.begin(), m_avatars.end());
    m_channel_cover->set_thumbnails(avatars);
    m_channel_header->set_visible(channel || owner || !avatars.empty());
    m_header_content->set_visible(overview || m_channel_header->visible());

    if (channel) {
        m_channel_title->set_text(channel->title);
        m_channel_audience->set_text(channel->subscribers.empty() ? channel->monthly_listeners : channel->subscribers);
    } else if (owner) {
        m_channel_title->set_text(owner->name);
        m_channel_audience->set_text("");
    } else {
        m_channel_title->set_text("");
        m_channel_audience->set_text("");
    }
    m_channel_audience->set_visible(!m_channel_audience->empty());

    // rebuild the tabs only when the overview changes because sections can omit them
    if (m_channel_overview != overview) {
        m_channel_overview = overview;

        m_channel_tabs->clear();

        m_results.container->content().clear();
        m_sections.clear();
        m_selected_section = 0;
        m_section_request.reset();

        if (overview) {
            const auto add_tab = [&](std::string title, std::optional<MusicBrowseRequest> request,
                                     std::optional<std::size_t> only_shelf) {
                const auto index = m_sections.size();

                auto& panel = m_results.container->content().add<catalogResultsPanel>("section-" + std::to_string(index));
                panel.content().set_spacing(24.0f);

                const bool selected = index == 0;
                panel.set_visible(selected);
                m_sections.push_back({.container = &panel, .only_shelf = only_shelf});

                auto& tab = m_channel_tabs->add<channelTabButton>(std::move(title));
                tab.update_selection(selected);
                tab.on_click([this, &browser, index, request = std::move(request)] {
                    if (index == m_selected_section) return;
                    m_section_request = request;
                    if (request) {
                        browser.channel_section(*request);
                    }

                    select_panel(index);
                    show_channel(browser);
                });
            };

            add_tab("Overview", std::nullopt, std::nullopt);

            for (std::size_t index = 0; index < overview->shelves.size(); ++index) {
                const auto& shelf = overview->shelves[index];
                if (!shelf.title.empty() && (shelf.browse || !shelf.items.empty())) {
                    add_tab(shelf.title, shelf.browse, shelf.browse ? std::nullopt : std::optional{index});
                }
            }
        }
    }

    // reveal the tab panels once each panel can show its own loading state
    if (!m_sections.empty()) m_results.container->set_loading(false);

    auto& rows = m_sections.empty() ? m_results : m_sections[m_selected_section];
    show(
        rows, m_section_request ? browser.channel_section_state(*m_section_request) : browser.channel_state(), "",
        {.show_titles = m_selected_section == 0}
    );
}

void ChannelPage::apply_theme_defaults(const Theme& theme) {
    ResultsPage::apply_theme_defaults(theme);

    m_channel_cover->style().box_shadow({.offset = {0.0f, 6.0f}, .blur = 24.0f, .color = rgba(0.0f, 0.0f, 0.0f, 0.45f)});
}
