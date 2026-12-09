#pragma once

#include "../widgets/context-menu.hpp"
#include <arbor/layout/resizable-container.hpp>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

class OptionsWidget;
class ThumbnailCache;
class MediaLinkHandler;
struct MusicItem;

class SideBarOverlay final : public ui::ResizableContainer {
public:
    explicit SideBarOverlay(
        ThumbnailCache& thumbnails, MediaLinkHandler& links, MediaMenuHandler& menu,
        std::function<void(std::string_view)> navigate, std::function<void()> create_playlist, OpenMenu open_playlist_menu
    );
    void select(std::string_view id);
    void set_playlists(const std::vector<MusicItem>& playlists, const std::function<bool(const MusicItem&)>& pending = {});
    void set_playlist_pending(std::string_view id, bool pending);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    void on_draw_end() override;

private:
    void add_option(std::string id, std::string text, std::string icon_path, bool selected = false);

    ui::Container* m_options;
    ui::Widget* m_playlists;
    ThumbnailCache& m_thumbnails;
    OptionsWidget* m_selected_option = nullptr;
    std::function<void(std::string_view)> m_navigate;
    MediaLinkHandler& m_links;
    MediaMenuHandler& m_menu;
    std::string m_selected_id = "home";
};
