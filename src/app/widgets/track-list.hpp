#pragma once

#include "media-link.hpp"

#include <arbor/layout/virtual-layout.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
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
    SubtitleFlags subtitles;
};

struct trackRowView {
    MediaCardWidget& card;
    // bind handlers when the card first receives data
    bool needs_binding;
};

class TrackList : public ui::VirtualLayout {
public:
    using PendingLookup = std::function<bool(const std::string& occurrence_id)>;

    TrackList(MediaLinkHandler& links, ThumbnailCache& thumbnails, std::string id = "tracks");

    trackRowView track_row(
        std::uint64_t key, const MusicItem* item = nullptr, std::size_t number = 0,
        SubtitleFlags subtitle_flags = SubtitleFlags::Artist
    );
    void refresh_indexed_tracks(std::span<const MusicItem> tracks);

    void retain(const std::function<bool(std::uint64_t)>& keep);
    void clear_tracks();
    void set_current(std::string_view video_id);
    void set_pending_lookup(PendingLookup lookup);
    void set_track_pending(std::string_view occurrence_id, bool pending);

protected:
    virtual void add_track_control(MediaCardWidget& card, std::uint64_t key);

private:
    void on_update(float dt) override;
    void update_track(std::uint64_t key, TrackRow& row, const MusicItem& item);

    MediaLinkHandler& m_links;
    ThumbnailCache& m_thumbnails;
    std::unordered_map<std::uint64_t, TrackRow> m_rows;
    PendingLookup m_pending_lookup;
    std::string m_current;
    std::uint64_t m_update = 0;
};

void update_track_lists(ui::Node& root, std::string_view video_id);
