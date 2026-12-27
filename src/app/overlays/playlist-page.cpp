#include "playlist-page.hpp"
#include "../widgets/button.hpp"
#include "../widgets/context-menu.hpp"
#include "../widgets/media-card.hpp"
#include "../widgets/media-cover.hpp"
#include "../widgets/media-link.hpp"
#include "../widgets/text.hpp"
#include "../../playback/controller.hpp"
#include "../../utils/media.hpp"

#include <algorithm>
#include <arbor/surface.hpp>
#include <limits>
#include <utility>

using namespace ui;
using namespace utils::media;

static constexpr float TrackHeight = 56.0f;
static constexpr float TrackSpacing = 2.0f;
static constexpr float PlaylistSpacing = 16.0f;

class playlistControlWidget final : public MusiqIconButtonWidget {
public:
    explicit playlistControlWidget(std::string icon) : MusiqIconButtonWidget(std::move(icon), 34.0f) {
        set_size({px(44), px(34)});
    }

    void set_background(Color background) {
        m_background = std::move(background);
    }

protected:
    void apply_theme_defaults(const Theme& theme) override {
        MusiqIconButtonWidget::apply_theme_defaults(theme);

        style().padding({10.0f, 5.0f});
        style().border_radius(theme.controls.rounding);
    }

    ButtonAppearance resolve_appearance(const ComputedStyle& base) const override {
        auto appearance = MusiqIconButtonWidget::resolve_appearance(base);
        const auto& controls = surface().theme().controls;
        const Color normal = m_background.value_or(controls.background_color);
        appearance.background = normal;
        if (!enabled()) {
            return appearance;
        }

        const Color hover = m_background ? interpolate_color(normal, controls.hover_color, 0.35f) : controls.hover_color;
        const Color pressed = m_background ? hover : controls.active_color;
        const auto input = subtree_input_state();
        appearance.background = input.active ? pressed : input.hovered ? hover : normal;
        appearance.flash = pressed;
        return appearance;
    }

private:
    std::optional<Color> m_background;
};

class recommendationsRefreshButton final : public MusiqButtonWidget {
public:
    recommendationsRefreshButton() : MusiqButtonWidget("Refresh", {fit(), fit()}) {}

protected:
    void apply_theme_defaults(const Theme& theme) override {
        MusiqButtonWidget::apply_theme_defaults(theme);
        style()
            .font_size(19.0f)
            .font_weight(FontWeight::Bold)
            .padding({})
            .background_color(theme.transparent)
            .border_thickness(0.0f);
        set_widget_style(button_style(theme, std::nullopt));
    }
};

class recommendedTrackList final : public TrackList {
public:
    recommendedTrackList(
        MediaLinkHandler& links, ThumbnailCache& thumbnails, const PlaylistPage& page, std::function<void(std::size_t)> add
    )
        : TrackList(links, thumbnails), m_page(page), m_add(std::move(add)) {}

protected:
    void add_track_control(MediaCardWidget& card, std::uint64_t key) override {
        if (!m_page.editable()) return;

        auto& button = card.add<MusiqAccentIconButtonWidget>("icons/plus.svg", 30.0f, 18.0f);
        button.set_tooltip("Add to this playlist");
        button.on_event(EventType::Click, [this, key](UiEvent& event) {
            event.stop_propagation();
            m_add(key);
        });
    }

private:
    const PlaylistPage& m_page;
    std::function<void(std::size_t)> m_add;
};

class playlistDescriptionToggle final : public musiqLinkText {
public:
    using musiqLinkText::musiqLinkText;

protected:
    void input_state_changed() override {
        musiqLinkText::input_state_changed();
        if (const auto* current_theme = theme()) {
            const auto input = input_state();
            style().color(input.hovered || input.active ? current_theme->accent_color : current_theme->text_color);
        }
    }
};

class playlistDescriptionWidget final : public Container {
public:
    playlistDescriptionWidget() : Container("description", StackDirection::Vertical) {
        set_size({grow(), fit()});
        set_spacing(4.0f);
        set_visible(false);

        m_text = &add<MusiqText>("", FontWeight::Regular, FontSize);
        m_text->set_wrap_available();
        m_text->style().overflow(Overflow::Clip);

        m_more = &add<playlistDescriptionToggle>("More");
        m_more->set_visible(false);
        expand(false);
    }

    void set_text(const std::string& text) {
        if (m_text->text() == text) return;

        m_text->set_text(text);
        set_visible(!text.empty());
        expand(false);
    }

protected:
    void event(UiEvent& event) override {
        if (event.type == EventType::Click && event.target == m_more) {
            event.stop_propagation();
            expand(!m_expanded);
        }
    }

    void draw_children() override {
        Container::draw_children();
        m_more->set_visible(m_expanded || m_text->text_overflows());
    }

private:
    void expand(bool expanded) {
        m_expanded = expanded;
        auto height = fit();
        if (!expanded) height.maximum = px(PreviewHeight);

        m_text->set_size({grow(), height});
        m_text->set_overflow(expanded ? TextOverflow::Clip : TextOverflow::Ellipsis);
        m_more->set_text(expanded ? "Less" : "More");
    }

    static constexpr float FontSize = 16.0f;
    static constexpr float PreviewHeight = FontSize + 1.0f;
    MusiqText* m_text;
    MusiqText* m_more;
    bool m_expanded = false;
};

PlaylistPage::PlaylistPage(
    MusicItem item, ThumbnailCache& thumbnails, PlaybackController& playback, MediaLinkHandler& links,
    std::function<void(const MusicPlaylist&)> edit_playlist, MediaMenuHandler& menu, TrackList::PendingLookup pending_track
)
    : OverlayBase("playlist", StackDirection::Vertical), m_item(std::move(item)), m_playback(playback), m_menu(menu) {
    set_type_name("PlaylistPage");
    set_size({grow(), grow()});
    set_spacing(PlaylistSpacing);
    set_scrollable(true);
    set_visible(false);

    auto& header = add<Container>("details", StackDirection::Horizontal);
    header.set_size({grow(), fit()});
    header.set_spacing(20.0f);
    header.set_content_alignment(Anchor::TopLeft);
    header.style().padding({20.0f, 8.0f, 20.0f, 0.0f});
    m_cover = &header.add<MediaCoverWidget>(thumbnails, 208.0f, m_item.thumbnails, true);
    set_cover_gradient([this] { return m_cover->accent(); }, {.use_theme_fallback = true});

    auto& details = header.add<Container>("info", StackDirection::Vertical);
    details.set_size({grow(), grow()});

    auto& metadata = details.add<Container>("metadata", StackDirection::Vertical);
    metadata.set_size({grow(), fit()});
    metadata.set_spacing(8.0f);
    m_title = &metadata.add<MusiqText>(m_item.title, FontWeight::Bold, 30.0f);
    m_author = &metadata.add<mediaBylineWidget>(links);
    m_author->set_item(m_item);
    m_details = &metadata.add<MusiqText>("");
    m_description = &metadata.add<playlistDescriptionWidget>();

    for (auto* text : {m_title, m_details}) {
        text->set_size({grow(), fit()});
        text->set_overflow(TextOverflow::Ellipsis);
    }

    // fill spare cover height without limiting the expanded description
    details.add<Container>("controls-spacer").set_size({grow(), grow()});

    auto& controls = details.add<Container>("controls", StackDirection::Horizontal);
    m_controls = &controls;
    controls.set_size({grow(), fit()});
    controls.set_spacing(8.0f);
    controls.style().padding({0.0f, 8.0f, 0.0f, 5.0f});
    controls.set_enabled(false);
    controls.set_opacity(0.0f, {0.0f});

    m_play = &controls.add<playlistControlWidget>("icons/play.svg");
    m_play->set_enabled(false);
    m_play->on_click([this] {
        if (m_playback.queue().matches_prefix(m_browser.playlist().tracks, m_item.endpoint.browse_id)) {
            m_playback.toggle_pause();
        } else {
            play(0);
        }
    });

    m_edit = &controls.add<playlistControlWidget>("icons/edit.svg");
    m_edit->set_visible(false);
    m_edit->on_click([this, edit_playlist = std::move(edit_playlist)] {
        if (edit_playlist) edit_playlist(m_browser.playlist());
    });

    m_status = &add<MusiqText>("");

    m_tracks = &add<TrackList>(links, thumbnails);
    m_tracks->set_size({grow(), fit()});
    m_tracks->set_scrollable(false);
    m_tracks->set_item_height(TrackHeight);
    m_tracks->set_spacing(TrackSpacing);
    m_tracks->set_overscan(2);
    m_tracks->set_pending_lookup(std::move(pending_track));
    m_tracks->set_items(0, [this](std::size_t index) -> Node& {
        const auto& tracks = m_browser.playlist().tracks;
        const auto* item = index < tracks.size() ? &tracks[index] : nullptr;
        if (!item) m_browser.load_more();

        auto [card, needs_binding] = m_tracks->track_row(index, item, index + 1);
        if (!needs_binding) return card;

        card.on_click([this, index] { play(index); });
        attach_context_menu(card, [this, index](ImVec2 position) {
            const auto& current = m_browser.playlist();
            if (index >= current.tracks.size()) return false;

            return m_menu.open_media_menu(
                current.tracks[index], {.playlist_id = editable() ? current.id : std::string_view{}}, position
            );
        });

        return card;
    });

    m_recommended_section = &add<Container>("recommended", StackDirection::Vertical);
    m_recommended_section->set_size({grow(), fit()});
    m_recommended_section->set_spacing(12.0f);

    auto& recommended_heading = m_recommended_section->add<Container>("heading", StackDirection::Horizontal);
    recommended_heading.set_size({grow(), fit()});
    recommended_heading.set_content_alignment(Anchor::CenterLeft);
    recommended_heading.style().padding_right(8.0f).margin_bottom(2.0f);

    auto& recommended_title = recommended_heading.add<MusiqText>("Recommended", FontWeight::Semibold, 21.0f);
    recommended_title.set_size({grow(), fit()});

    m_recommended_refresh = &recommended_heading.add<recommendationsRefreshButton>();
    m_recommended_refresh->set_visible(false);
    m_recommended_refresh->on_click([this] {
        if (m_browser.refresh_recommendations()) refresh_recommendations();
    });

    m_recommended_status = &m_recommended_section->add<MusiqText>("");
    m_recommended_tracks = &m_recommended_section->add<recommendedTrackList>(links, thumbnails, *this, [this](std::size_t index) {
        const auto& recommendations = m_browser.recommendations();
        if (m_add_recommendation && editable() && index < recommendations.size()) {
            m_add_recommendation(recommendations[index]);
        }
    });
    m_recommended_tracks->set_size({grow(), fit()});
    m_recommended_tracks->set_scrollable(false);
    m_recommended_tracks->set_item_height(TrackHeight);
    m_recommended_tracks->set_spacing(TrackSpacing);
    m_recommended_tracks->set_items(0, [this](std::size_t index) -> Node& {
        const auto& recommendations = m_browser.recommendations();
        const auto* item = index < recommendations.size() ? &recommendations[index] : nullptr;
        auto [card, needs_binding] = m_recommended_tracks->track_row(index, item);
        if (!needs_binding) return card;

        card.on_click([this, index] { m_playback.play(m_browser.recommendations()[index]); });

        attach_context_menu(card, [this, index](ImVec2 position) {
            const auto& recommendations = m_browser.recommendations();
            return index < recommendations.size() && m_menu.open_media_menu(recommendations[index], {}, position);
        });

        return card;
    });

    m_recommended_section->set_visible(false);
}

void PlaylistPage::invalidate() {
    m_browser.invalidate();
    m_controls->set_enabled(false);
    m_controls->set_opacity(0.0f, {0.0f});

    m_tracks->clear_tracks();
    m_recommended_tracks->clear_tracks();
    refresh_track_count();
    refresh_recommendations();
}

bool PlaylistPage::append_added_track(MusicItem track) {
    const auto previous_recommendation_count = m_browser.recommendations().size();
    if (!m_browser.append_added_track(std::move(track))) return false;

    if (m_browser.recommendations().size() != previous_recommendation_count) {
        m_recommended_tracks->refresh_indexed_tracks(m_browser.recommendations());
    }
    refresh();
    return true;
}

void PlaylistPage::set_recommendation_add_action(std::function<void(const MusicItem&)> add) {
    m_add_recommendation = std::move(add);
}

void PlaylistPage::set_track_pending(std::string_view set_video_id, bool pending) {
    m_tracks->set_track_pending(set_video_id, pending);
}

void PlaylistPage::remove_track(std::string_view set_video_id) {
    const auto index = m_browser.remove_track(set_video_id);
    if (!index) return;

    m_tracks->retain([index = *index](std::uint64_t row) { return row < index; });
    refresh_track_count();
    update_playback();
}

void PlaylistPage::update_cover(const std::vector<MusicThumbnail>& thumbnails) {
    m_browser.set_thumbnails(thumbnails);
    m_cover->set_thumbnails(thumbnails.empty() ? m_item.thumbnails : thumbnails);
}

bool PlaylistPage::editable() const {
    return playlist().owned && !is_liked_music_playlist(m_item.endpoint.browse_id);
}

const std::string& PlaylistPage::browse_id() const {
    return m_item.endpoint.browse_id;
}

void PlaylistPage::load(const YoutubeMusicSession& session, PlaylistLoad mode) {
    if (!m_browser.load(session, m_item, mode)) {
        update_playback();
        return;
    }

    if (!m_browser.has_page()) {
        m_controls->set_enabled(false);
        m_controls->set_opacity(0.0f, {0.0f});
    }

    if (mode != PlaylistLoad::Reload) {
        scroll().seek_to({}, ScrollBehavior::Instant);
    }
    refresh();
}

void PlaylistPage::on_change(std::function<void(PlaylistPage&, PlaylistChange)> notify) {
    m_browser.on_change([this, notify = std::move(notify)](PlaylistChange change) {
        if (removal_pending()) return;

        refresh_from_browser(change);
        notify(*this, change);
    });
}

void PlaylistPage::retry_load() {
    m_browser.retry_load(m_item);
}

void PlaylistPage::refresh_from_browser(PlaylistChange change) {
    if (change == PlaylistChange::Recommendations) {
        if (m_browser.recommendations_error().empty()) {
            m_recommended_tracks->refresh_indexed_tracks(m_browser.recommendations());
        }
        refresh_recommendations();
        return;
    }

    if (change == PlaylistChange::Loaded) {
        m_tracks->refresh_indexed_tracks(m_browser.playlist().tracks);
        if (m_browser.recommendations().empty()) {
            m_recommended_tracks->refresh_indexed_tracks({});
        }
        if (!m_controls->enabled()) {
            m_controls->set_enabled(true);
            m_controls->fade_in({0.22f});
        }
    }
    refresh();
}

void PlaylistPage::play(std::size_t start) {
    const auto& playlist = m_browser.playlist();
    auto& queue = m_playback.queue();
    if (!queue.matches_prefix(playlist.tracks, m_item.endpoint.browse_id)) {
        m_playback.play_playlist(
            PlaybackPage{playlist.tracks, playlist.continuation}, start, m_item.endpoint.browse_id, !is_album(m_item.endpoint)
        );
        return;
    }

    if (queue.position() == start) {
        return;
    }

    queue.select(queue.entries()[start].id);
}

void PlaylistPage::show_action_error(std::string message) {
    m_status->set_text(std::move(message));
    m_status->set_visible(!m_status->empty());
}

void PlaylistPage::reveal_track(const MusicItem& track, ScrollBehavior behavior) {
    m_track_reveal = {track.endpoint.video_id, track.playlist_set_video_id, behavior};
}

void PlaylistPage::draw_children() {
    if (const auto gradient = navigation_scroll_style().gradient_color) m_play->set_background(*gradient);

    Container::draw_children();

    if (!m_track_reveal || (m_browser.loading() && !m_browser.appending())) return;

    const auto& target = *m_track_reveal;
    const auto& tracks = m_browser.playlist().tracks;
    const auto track = std::ranges::find_if(tracks, [&target](const MusicItem& item) {
        return item.endpoint.video_id == target.video_id &&
               (target.set_video_id.empty() || item.playlist_set_video_id == target.set_video_id);
    });
    if (track == tracks.end()) {
        if (!m_browser.appending() && !m_browser.load_more()) m_track_reveal.reset();
        return;
    }

    const auto index = static_cast<float>(track - tracks.begin());
    const auto list_top = m_tracks->layout().visual_rect().min.y;
    const auto viewport = layout().visual_rect();
    const auto row_center = list_top + (index * (TrackHeight + TrackSpacing) + TrackHeight / 2.0f) * dpi_scale();
    const auto viewport_center = (viewport.min.y + viewport.max.y) / 2.0f;
    scroll().seek_to({0.0f, scroll().position().y + row_center - viewport_center}, target.behavior);

    m_track_reveal.reset();
}

void PlaylistPage::update_playback() {
    const auto& queue = m_playback.queue();
    const bool paused = !queue.matches_prefix(m_browser.playlist().tracks, m_item.endpoint.browse_id) || m_playback.paused();
    m_play->set_icon(paused ? "icons/play.svg" : "icons/pause.svg");
}

void PlaylistPage::refresh() {
    const auto& playlist = m_browser.playlist();
    const bool loading = m_browser.loading() && !m_browser.appending();

    m_title->set_text(playlist.title.empty() ? m_item.title : playlist.title);
    if (playlist.author.text.empty()) {
        m_author->set_item(m_item);
    } else {
        m_author->set_author(playlist.author);
    }

    auto details = playlist.year;
    if (!details.empty() && !playlist.duration.empty()) {
        details += " · ";
    }
    details += playlist.duration;
    m_details->set_text(std::move(details));
    m_description->set_text(playlist.description);

    m_details->set_visible(!m_details->empty());

    m_play->set_enabled(!playlist.tracks.empty());
    m_edit->set_visible(editable());
    update_playback();

    refresh_track_count();

    m_status->set_text(m_browser.error());
    m_status->set_visible(!loading && !m_status->empty());

    refresh_recommendations();
}

void PlaylistPage::refresh_recommendations() {
    const auto& recommendations = m_browser.recommendations();
    const auto& recommendations_error = m_browser.recommendations_error();
    const bool loading = m_browser.recommendations_loading();
    const bool can_refresh = m_browser.can_refresh_recommendations();
    m_recommended_section->set_visible(can_refresh || loading || !recommendations.empty() || !recommendations_error.empty());
    m_recommended_refresh->set_visible(can_refresh);
    m_recommended_refresh->set_enabled(!loading);
    m_recommended_status->set_text(recommendations_error);
    m_recommended_status->set_visible(!m_recommended_status->empty());
    m_recommended_tracks->set_items(loading && recommendations.empty() ? 4 : recommendations.size());
}

void PlaylistPage::refresh_track_count() {
    const auto max_count = static_cast<std::size_t>(std::numeric_limits<int>::max() - 1);
    const bool initial_load = m_browser.loading() && !m_browser.has_page();
    m_tracks->set_items(initial_load ? 12 : std::min(m_browser.track_count(), max_count));
}

void PlaylistPage::apply_theme_defaults(const Theme& theme) {
    Container::apply_theme_defaults(theme);
    style().padding({12.0f, 0.0f});

    m_cover->style().box_shadow({.offset = {0.0f, 6.0f}, .blur = 24.0f, .color = rgba(0.0f, 0.0f, 0.0f, 0.45f)});

    m_recommended_section->style().margin({0.0f, 20.0f, 0.0f, 24.0f}).padding({12.0f, 0.0f, 12.0f, 10.0f});
}
