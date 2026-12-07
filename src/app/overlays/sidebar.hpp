#pragma once

#include "../widgets/context-menu.hpp"
#include <arbor/layout/resizable-container.hpp>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

class OptionsWidget;
class ThumbnailCache;
struct MusicItem;

class SideBarOverlay final : public ui::ResizableContainer {
public:
    explicit SideBarOverlay(
        ThumbnailCache& thumbnails, std::function<void(std::string_view)> navigate = {},
        std::function<void(MusicItem)> open_playlist = {}, std::function<void()> create_playlist = {}, MediaMenu menu = {}
    );
    void select(std::string_view id);
    void set_playlists(const std::vector<MusicItem>& playlists, const std::function<bool(const MusicItem&)>& pending = {});
    void set_playlist_pending(std::string_view id, bool pending);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    void add_option(std::string id, std::string text, std::string icon_path, bool selected = false);

    ui::Container* m_options;
    ui::Container* m_playlists;
    ThumbnailCache& m_thumbnails;
    OptionsWidget* m_selected_option = nullptr;
    std::function<void(std::string_view)> m_navigate;
    std::function<void(MusicItem)> m_open_playlist;
    std::function<void()> m_create_playlist;
    MediaMenu m_menu;
    std::string m_selected_id = "home";
};
