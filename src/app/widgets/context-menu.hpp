#pragma once

#include <arbor/widgets/context-menu.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

struct MusicItem;

struct MediaMenuContext {
    std::string_view playlist_id{};
    std::uint64_t queue_entry_id = 0;
    bool library_entry = false;
    bool active_track = false;
};

class MediaContextMenu final : public ui::ContextMenuWidget {
public:
    bool open_at(ui::ContextMenuItems items, ImVec2 position, bool above = false);

private:
    void on_measure() override;
    ImVec2 m_position{};
    bool m_above = false;
};

class MediaMenuHandler {
public:
    virtual ~MediaMenuHandler() = default;
    virtual bool open_media_menu(const MusicItem& item, MediaMenuContext context, ImVec2 position) = 0;
};

using OpenMenu = std::function<bool(ImVec2)>;

void add_menu_action(ui::ContextMenuItems& items, std::string label, std::function<void()> run);

void attach_context_menu(
    ui::Widget& owner, OpenMenu open, ui::Container* button_parent = nullptr, ImVec2 anchor = ui::Anchor::TopRight
);
