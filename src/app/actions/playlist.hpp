#pragma once

#include "utils/tasks/queue.hpp"
#include "youtube/playlist/browser.hpp"
#include "youtube/playlist/api.hpp"
#include "app/widgets/menu/context.hpp"
#include "app/widgets/feedback/spinner.hpp"

#include <map>
#include <memory>
#include <unordered_map>
#include <unordered_set>

class MusiqApp;
class PlaylistPage;

struct PlaylistDraft;

struct PlaylistItem {
    MusicItem media;
    PlaylistPage* view = nullptr;
    ItemActionState deletion = ItemActionState::Idle;
    std::map<std::string, std::weak_ptr<itemActionStatus>> track_additions{};
    std::unordered_set<std::string> track_removals{};
};

using PlaylistItems = std::unordered_map<std::string, PlaylistItem>;

class PlaylistActions {
public:
    PlaylistActions(MusiqApp& app, PlaylistItems& playlists) : m_app(app), m_playlists(playlists) {}

    void save(PlaylistDraft draft);
    void erase(std::string id);
    void reset();
    void page_changed(PlaylistPage& page, PlaylistChange change);
    void update();
    bool track_pending(const std::string& playlist_id, const std::string& occurrence_id) const;
    void refresh(const std::string& playlist_id);
    void add_recommended_track(const std::string& playlist_id, const MusicItem& track);

    bool open_section_menu(ImVec2 position, const std::function<void()>& create_playlist);
    void append_playlist_actions(ui::ContextMenuItems& items, const MusicItem& item, MediaMenuContext context);
    void append_track_actions(
        ui::ContextMenuItems& items, const std::shared_ptr<const MusicItem>& track, MediaMenuContext context,
        ui::TextureHandle check
    );

private:
    void create(PlaylistDraft&& draft);
    void edit(PlaylistDraft&& draft);
    void set_saved(MusicItem item, bool saved);
    void add_track(std::string playlist_id, MusicItem track, std::shared_ptr<itemActionStatus> status);
    void remove_track(std::string playlist_id, MusicPlaylistRemoveRequest::Entry entry);
    void refresh_cover(std::string browse_id);
    void update_cover(const std::string& browse_id, const std::vector<MusicThumbnail>& thumbnails);

    MusiqApp& m_app;
    PlaylistItems& m_playlists;

    std::string m_to_open;
    bool m_refresh_library = false;
    TaskScope m_writes;
};
