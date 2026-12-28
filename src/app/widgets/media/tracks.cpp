#include "tracks.hpp"
#include "app/widgets/button.hpp"
#include "card.hpp"
#include "app/widgets/feedback/spinner.hpp"
#include "app/actions/media.hpp"
#include "youtube/schema/common.hpp"

#include <algorithm>
#include <arbor/input/router.hpp>
#include <arbor/surface.hpp>
#include <arbor/widgets/image.hpp>
#include <string>
#include <utility>

class trackActionsWidget final : public ui::Container {
public:
    explicit trackActionsWidget(const MediaCardWidget& card)
        : Container("track-actions", ui::StackDirection::Horizontal), m_card(card),
          m_buttons(add<ui::Container>("buttons", ui::StackDirection::Horizontal)) {
        set_size({ui::fit(), ui::fit()});
        set_input_mode(ui::InputMode::None);

        // keep buttons in layout while hover only fades their visibility
        m_buttons.set_size({ui::fit(), ui::fit()});
        m_buttons.set_spacing(10.0f);
        m_buttons.set_input_mode(ui::InputMode::None);
        m_buttons.set_input_enabled(false);
        m_buttons.set_opacity(0.0f, {});
    }

    ui::Container& buttons() {
        return m_buttons;
    }

private:
    void on_update(float) override {
        const bool shown = m_card.enabled() && m_card.subtree_input_state().hovered;
        if (m_buttons.input_enabled() == shown) return;

        m_buttons.set_input_enabled(shown);
        m_buttons.set_opacity(shown ? 1.0f : 0.0f, {0.1f});
    }

    const MediaCardWidget& m_card;
    ui::Container& m_buttons;
};

class trackLikeButton final : public MusiqIconButtonWidget {
public:
    trackLikeButton(MediaActions& media, const MusicItem& item)
        : MusiqIconButtonWidget("icons/heart.svg", 30.0f, 18.0f), m_media(media), m_video_id(item.endpoint.video_id),
          m_liked(item.liked) {
        set_id("track-like");
    }

    void set_item(const MusicItem& item) {
        m_video_id = item.endpoint.video_id;
        m_liked = item.liked;
    }

protected:
    void apply_theme_defaults(const ui::Theme& theme) override {
        MusiqIconButtonWidget::apply_theme_defaults(theme);

        m_tint.set(icon_tint_target(theme));
        apply_icon_tint();
    }

    void on_update(float dt) override {
        const auto* current_theme = theme();
        if (current_theme == nullptr) {
            return;
        }

        if (m_tint.tick({icon_tint_target(*current_theme), 0.1f}, dt)) {
            apply_icon_tint();
        }

        if (accepts_input()) {
            set_icon(m_media.track_liked(m_video_id, m_liked) ? "icons/heart-fill.svg" : "icons/heart.svg");
        }
    }

    void click_event(ui::UiEvent& event) override {
        event.stop_propagation();
        m_media.toggle_track_like(m_video_id, m_liked);
    }

private:
    ui::Color icon_tint_target(const ui::Theme& theme) const {
        const auto input = input_state();
        const bool highlighted = enabled() && (input.hovered || input.active);
        return highlighted ? theme.accent_color : theme.text_color;
    }

    void apply_icon_tint() {
        icon().style().color(m_tint.value);
    }

    MediaActions& m_media;
    std::string m_video_id;
    bool m_liked;
    ui::ColorValue m_tint;
};

TrackList::TrackList(MediaActions& media, std::string id) : VirtualLayout(std::move(id), 64.0f), m_media(media) {
    set_type_name("TrackList");
}

trackRowView TrackList::track_row(std::uint64_t key, const MusicItem* item, std::size_t number, SubtitleFlags subtitle_flags) {
    if (auto found = m_rows.find(key); found != m_rows.end()) {
        auto& row = found->second;
        row.last_update = m_update;

        // keep the cached card unless its first item has arrived
        if (!item || !row.loading) return {*row.card, false};

        row.card->set_item(*item, m_media, subtitle_flags);
        row.subtitles = subtitle_flags;
        update_track(key, row, *item);
        return {*row.card, true};
    }

    auto& card = item ? add<MediaCardWidget>(*item, m_media, number, subtitle_flags) : add<MediaCardWidget>(number);
    card.set_id(std::to_string(key));

    auto& row = m_rows.emplace(key, TrackRow{"", "", &card, m_update, true, subtitle_flags}).first->second;
    if (item) update_track(key, row, *item);
    return {card, item != nullptr};
}

void TrackList::add_track_control(ui::Container&, std::uint64_t) {}

void TrackList::update_track(std::uint64_t key, TrackRow& row, const MusicItem& item) {
    auto& card = *row.card;
    row.video_id = item.endpoint.video_id;
    row.occurrence_id = item.playlist_set_video_id;
    card.set_selected(!m_current.empty() && m_current == row.video_id);

    auto* actions = static_cast<trackActionsWidget*>(card.find("track-actions"));
    if (!actions) {
        actions = &card.add<trackActionsWidget>(card);
        add_track_control(actions->buttons(), key);
        row.loading = false;
    }

    auto& buttons = actions->buttons();
    const bool playable = is_playable(item);
    if (auto* like = static_cast<trackLikeButton*>(buttons.find("track-like"))) {
        like->set_item(item);
        like->set_visible(playable);
    } else if (playable) {
        buttons.add<trackLikeButton>(m_media, item);
    }

    const bool has_controls = std::ranges::any_of(buttons.children(), [](const auto& button) { return button->visible(); });
    actions->set_visible(has_controls);
    card.set_duration(item.duration, has_controls);

    if (m_pending_lookup) {
        ItemActionFeedback::set_pending(card, m_pending_lookup(row.occurrence_id));
    }
}

void TrackList::refresh_indexed_tracks(std::span<const MusicItem> tracks) {
    for (auto it = m_rows.begin(); it != m_rows.end();) {
        auto& [index, row] = *it;

        // let the row provider populate placeholders and bind their handlers
        if (row.loading) {
            ++it;
            continue;
        }
        if (index >= tracks.size()) {
            remove(*row.card);
            it = m_rows.erase(it);
            continue;
        }

        const auto& item = tracks[index];
        row.card->set_item(item, m_media, row.subtitles);
        update_track(index, row, item);
        ++it;
    }
}

void TrackList::set_track_pending(std::string_view occurrence_id, bool pending) {
    for (auto& [key, row] : m_rows) {
        if (row.occurrence_id == occurrence_id) {
            ItemActionFeedback::set_pending(*row.card, pending);
        }
    }
}

void TrackList::set_pending_lookup(PendingLookup lookup) {
    m_pending_lookup = std::move(lookup);
}

void TrackList::on_update(float) {
    ++m_update;

    const auto& router = surface().input_router();
    const auto* focus = router.focused_node();

    // retain active offscreen rows while draw-time requests catch up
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
