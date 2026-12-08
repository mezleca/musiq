#include "track-list.hpp"
#include "catalog-card.hpp"
#include "spinner.hpp"
#include "text.hpp"
#include "../../youtube/schema/common.hpp"
#include <arbor/input/router.hpp>
#include <arbor/surface.hpp>

#include <algorithm>
#include <string>
#include <utility>

TrackList::TrackList(MediaLinkHandler& links, std::string id) : VirtualLayout(std::move(id), 64.0f), m_links(links) {
    set_type_name("TrackList");
}

MediaCardWidget&
TrackList::add_track(std::uint64_t key, const MusicItem& item, ThumbnailCache& thumbnails, bool loading, std::size_t number) {
    auto& card = add<MediaCardWidget>(item, thumbnails, m_links, loading, number);
    card.set_id(std::to_string(key));
    card.set_selected(!m_current.empty() && m_current == item.endpoint.video_id);

    if (!loading && !item.duration.empty()) {
        auto& duration = card.add<MusiqText>(item.duration, ui::FontWeight::Regular);
        duration.set_size({ui::fit(), ui::fit()});
        duration.set_alignment({1.0f, 0.5f});
        duration.configure_all_styles([](ui::Style& style) { style.padding_right(8.0f); });
    }

    if (m_pending_lookup && !loading) {
        ItemActionFeedback::set_pending(card, m_pending_lookup(item.endpoint.video_id, item.playlist_set_video_id));
    }
    m_rows.emplace(key, TrackRow{item.endpoint.video_id, item.playlist_set_video_id, &card, m_update, loading});
    return card;
}

MediaCardWidget* TrackList::find_track(std::uint64_t key, bool loading) {
    const auto row = m_rows.find(key);
    if (row == m_rows.end()) return nullptr;
    if (row->second.loading != loading) {
        remove(*row->second.card);
        m_rows.erase(row);
        return nullptr;
    }

    row->second.last_update = m_update;
    if (m_pending_lookup && !loading) {
        ItemActionFeedback::set_pending(*row->second.card, m_pending_lookup(row->second.video_id, row->second.occurrence_id));
    }
    return row->second.card;
}

void TrackList::set_pending_lookup(PendingLookup lookup) {
    m_pending_lookup = std::move(lookup);
}

void TrackList::on_update(float) {
    ++m_update;

    const auto& router = surface().input_router();
    const auto* focus = router.focused_node();

    // draw-time row requests lag updates, and active input may still reference offscreen rows
    for (auto row = m_rows.begin(); row != m_rows.end();) {
        if (m_update - row->second.last_update > 2 && !row->second.card->contains(router.captured_node()) &&
            !row->second.card->contains(focus) && !row->second.card->subtree_input_state().active) {
            remove(*row->second.card);
            row = m_rows.erase(row);
        } else {
            ++row;
        }
    }
}

void TrackList::retain(const std::function<bool(std::uint64_t)>& keep) {
    std::erase_if(m_rows, [&](const auto& row) {
        if (keep(row.first)) return false;
        remove(*row.second.card);
        return true;
    });
}

void TrackList::clear_tracks() {
    m_rows.clear();
    clear();
}

void TrackList::set_current(std::string_view video_id) {
    if (m_current == video_id) {
        return;
    }

    m_current = video_id;
    for (const auto& [key, row] : m_rows) {
        row.card->set_selected(!m_current.empty() && row.video_id == m_current);
    }
}

void update_track_lists(ui::Node& root, std::string_view video_id) {
    if (!root.visible() || root.removal_pending()) {
        return;
    }

    if (auto* tracks = dynamic_cast<TrackList*>(&root)) {
        tracks->set_current(video_id);
        return;
    }

    if (auto* card = dynamic_cast<MediaCardWidget*>(&root)) {
        card->set_selected(!video_id.empty() && card->id() == video_id);
        return;
    }

    for (const auto& child : root.children()) {
        update_track_lists(*child, video_id);
    }
}
