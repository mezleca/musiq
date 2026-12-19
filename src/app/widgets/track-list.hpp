#pragma once

#include <arbor/layout/virtual-layout.hpp>
#include "media-link.hpp"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

class MediaCardWidget;
class MediaLinkHandler;
class ThumbnailCache;
struct MusicItem;

struct TrackRow {
    std::string video_id;
    std::string occurrence_id;
    MediaCardWidget* card;
    std::uint64_t last_update;
    bool loading;
};

class TrackList : public ui::VirtualLayout {
public:
    using PendingLookup = std::function<bool(const std::string& occurrence_id)>;

    explicit TrackList(MediaLinkHandler& links, std::string id = "tracks");

    MediaCardWidget& add_track(
        std::uint64_t key, const MusicItem& item, ThumbnailCache& thumbnails, bool loading = false, std::size_t number = 0,
        SubtitleFlags subtitle_flags = SubtitleFlags::Artist
    );
    MediaCardWidget* find_track(std::uint64_t key, bool loading = false);

    void retain(const std::function<bool(std::uint64_t)>& keep);
    void clear_tracks();
    void set_current(std::string_view video_id);
    void set_pending_lookup(PendingLookup lookup);
    void set_track_pending(std::string_view occurrence_id, bool pending);

private:
    void on_update(float dt) override;

    MediaLinkHandler& m_links;
    std::unordered_map<std::uint64_t, TrackRow> m_rows;
    PendingLookup m_pending_lookup;
    std::string m_current;
    std::uint64_t m_update = 0;
};

void update_track_lists(ui::Node& root, std::string_view video_id);
