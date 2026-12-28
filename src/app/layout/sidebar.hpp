#pragma once

#include "app/widgets/menu/context.hpp"
#include <arbor/layout/resizable-container.hpp>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

class OptionsWidget;
class MediaActions;
struct MusicItem;

class Sidebar final : public ui::ResizableContainer {
public:
    explicit Sidebar(
        MediaActions& media, std::function<void(std::string_view)> navigate, std::function<void()> create_playlist,
        OpenMenu open_playlist_menu
    );
    void select(std::string_view id);
    void set_playlists(const std::vector<MusicItem>& playlists, const std::function<bool(const MusicItem&)>& pending = {});
    void set_playlist_pending(std::string_view id, bool pending);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    void on_draw_end() override;

private:
    void add_option(std::string id, std::string text, std::string icon_path, bool selected = false);

    MediaActions& m_media;
    std::function<void(std::string_view)> m_navigate;

    ui::Container* m_options;
    ui::Widget* m_playlists;
    OptionsWidget* m_selected_option = nullptr;
    std::string m_selected_id = "home";
};
