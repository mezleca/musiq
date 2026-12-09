#include "sidebar.hpp"
#include "../widgets/button.hpp"
#include "../media-link-handler.hpp"
#include "../widgets/options.hpp"
#include "../widgets/spinner.hpp"
#include "../widgets/text.hpp"
#include "../../youtube/schema/common.hpp"

#include <unordered_map>
#include <vector>
#include <utility>

using namespace ui;

SideBarOverlay::SideBarOverlay(
    ThumbnailCache& thumbnails, MediaLinkHandler& links, MediaMenuHandler& menu, std::function<void(std::string_view)> navigate,
    std::function<void()> create_playlist, OpenMenu open_playlist_menu
)
    : ResizableContainer("sidebar"), m_thumbnails(thumbnails), m_navigate(std::move(navigate)), m_links(links), m_menu(menu) {
    set_type_name("SideBarOverlay");
    set_resize(ResizeAxes::X);
    set_size({{px(280), percent(10), percent(50)}, grow()});
    set_spacing(16.0f);

    m_options = &add<Container>("musiq-options", StackDirection::Vertical);
    m_options->set_size({grow(), fit()});
    m_options->set_spacing(4.0f);

    add_option("home", "Home", "icons/home.svg", true);
    add_option("search", "Search", "icons/search.svg");
    add_option("settings", "Settings", "icons/settings.svg");

    auto& header = add<Widget>("playlists-header", StackDirection::Horizontal);
    header.set_size({grow(), fit()});
    header.set_content_alignment(Anchor::CenterLeft);

    attach_context_menu(header, open_playlist_menu);

    auto& label = header.add<MusiqText>("Playlists", FontWeight::Bold);
    label.set_size({grow(), fit()});
    label.configure_all_styles([](Style& style) { style.margin_left(8.0f); });

    auto& create = header.add<MusiqAccentIconButtonWidget>("icons/plus.svg", 28.0f);
    create.set_tooltip("Create playlist");
    create.on_click(std::move(create_playlist));

    m_playlists = &add<Widget>("user-playlists", StackDirection::Vertical);
    m_playlists->set_size({grow(), grow()});
    m_playlists->set_scrollable(true);
    m_playlists->set_spacing(4.0f);
    // hide the bar while keeping wheel scrolling
    m_playlists->configure_all_styles([](Style& style) { style.scrollbar_size(0.0f); });

    attach_context_menu(*m_playlists, std::move(open_playlist_menu));
}

void SideBarOverlay::apply_theme_defaults(const Theme& theme) {
    Container::apply_theme_defaults(theme);

    configure_all_styles([&theme](Style& style) {
        style.padding({8.0f, 12.0f, 8.0f, 12.0f});
        style.border_right(1.0f);
        style.border_radius(0.0f);
        style.border_color(theme.border_color);
        style.background_color(theme.background_color);
    });

    m_options->configure_all_styles([&theme](Style& style) {
        style.padding_bottom(16.0f).border_bottom(1.0f).border_radius(0.0f).border_color(theme.border_color);
    });
}

void SideBarOverlay::on_draw_end() {
    if (layout().visual_rect().contains(ImGui::GetMousePos())) {
        ResizableContainer::on_draw_end();
        return;
    }

    // hide the grip after the sidebar and its children have already been painted
    auto& style = ImGui::GetStyle();
    const float previous_alpha = style.Alpha;
    style.Alpha = 0.0f;
    ResizableContainer::on_draw_end();
    style.Alpha = previous_alpha;
}

void SideBarOverlay::add_option(std::string id, std::string text, std::string icon_path, bool selected) {
    auto& option = m_options->add<OptionsWidget>(id, std::move(text), std::move(icon_path), selected);
    if (selected) {
        m_selected_option = &option;
    }

    option.on_event(EventType::Click, [this, id = std::move(id)](UiEvent&) {
        select(id);
        if (m_navigate) {
            m_navigate(id);
        }
    });
}

void SideBarOverlay::select(std::string_view id) {
    m_selected_id = id;

    auto* option = static_cast<OptionsWidget*>(m_options->find(id));
    if (!option) {
        option = static_cast<OptionsWidget*>(m_playlists->find(id));
    }

    if (option == m_selected_option) {
        return;
    }

    if (m_selected_option) {
        m_selected_option->set_selected(false);
    }

    if (option) {
        option->set_selected(true);
    }

    m_selected_option = option;
}

void SideBarOverlay::set_playlist_pending(std::string_view id, bool pending) {
    if (auto* option = static_cast<OptionsWidget*>(m_playlists->find(id))) {
        ItemActionFeedback::set_pending(*option, pending);
    }
}

void SideBarOverlay::set_playlists(
    const std::vector<MusicItem>& playlists, const std::function<bool(const MusicItem&)>& pending
) {
    std::unordered_map<std::string_view, OptionsWidget*> remaining;
    std::vector<OptionsWidget*> ordered;

    remaining.reserve(m_playlists->children().size());
    for (const auto& node : m_playlists->children()) {
        if (!node->removal_pending()) {
            remaining.emplace(node->id(), static_cast<OptionsWidget*>(node.get()));
        }
    }

    ordered.reserve(playlists.size());
    for (const auto& item : playlists) {
        const auto existing = remaining.find(item.endpoint.browse_id);
        if (existing != remaining.end()) {
            existing->second->set_playlist(item);
            ItemActionFeedback::set_pending(*existing->second, pending && pending(item));
            ordered.push_back(existing->second);
            remaining.erase(existing);
            continue;
        }

        auto& option = m_playlists->add<OptionsWidget>(item, m_thumbnails);
        ordered.push_back(&option);
        option.on_event(EventType::Click, [this, &option](UiEvent&) { m_links.open(option.playlist()); });

        attach_context_menu(
            option,
            [this, &option](ImVec2 position) {
                return m_menu.open_media_menu(option.playlist(), {.library_entry = true}, position);
            },
            &option, Anchor::CenterRight
        );
        ItemActionFeedback::set_pending(option, pending && pending(item));
    }

    for (const auto& [id, option] : remaining) {
        if (m_selected_option == option) {
            m_selected_option = nullptr;
        }

        m_playlists->remove(*option);
    }

    // keep existing nodes attached unless the server changed their relative order
    auto expected = ordered.begin();
    for (const auto& node : m_playlists->children()) {
        if (node->removal_pending()) continue;
        if (expected == ordered.end() || node.get() != *expected) break;
        ++expected;
    }

    for (; expected != ordered.end(); ++expected) {
        m_playlists->add(m_playlists->detach(**expected));
    }

    select(m_selected_id);
}
