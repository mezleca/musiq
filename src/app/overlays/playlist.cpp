#include "playlist.hpp"
#include "../widgets/media-link.hpp"
#include "../theme.hpp"
#include "../../utils/media.hpp"
#include "../widgets/catalog-card.hpp"
#include "../widgets/text.hpp"
#include "../widgets/media-cover.hpp"
#include "../widgets/spinner.hpp"
#include "../../playback/controller.hpp"

#include <algorithm>
#include <limits>
#include <utility>
#include <arbor/surface.hpp>

using namespace ui;
using namespace utils::media;

static constexpr float TrackHeight = 56.0f;
static constexpr float TrackSpacing = 2.0f;
static constexpr float PlaylistSpacing = 16.0f;

class PlaylistControlWidget final : public MusiqIconButtonWidget {
public:
    explicit PlaylistControlWidget(std::string icon) : MusiqIconButtonWidget(std::move(icon), 34.0f) {
        set_size({px(44), px(34)});
    }

protected:
    void apply_theme_defaults(const Theme& theme) override {
        MusiqIconButtonWidget::apply_theme_defaults(theme);

        configure_all_styles([&theme](Style& style) {
            style.background_color(theme.controls.background_color);
            style.padding({10.0f, 5.0f});
            style.border_radius(theme.controls.rounding);
        });

        style(StyleType::HOVER).background_color(theme.controls.hover_color);
        style(StyleType::ACTIVE).background_color(theme.controls.active_color);
    }
};

class playlistDescriptionToggle final : public musiqLinkText {
public:
    using musiqLinkText::musiqLinkText;

protected:
    void apply_theme_defaults(const Theme& theme) override {
        musiqLinkText::apply_theme_defaults(theme);

        style(StyleType::HOVER).color(theme.accent_color);
        style(StyleType::ACTIVE).color(theme.accent_color);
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
        m_text->configure_all_styles([](Style& style) { style.overflow(Overflow::Clip); });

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

PlaylistOverlay::PlaylistOverlay(
    MusicItem item, ThumbnailCache& thumbnails, PlaybackController& playback, MediaLinkHandler& links,
    std::function<void(const MusicPlaylist&)> edit_playlist, MediaMenuHandler& menu, TrackList::PendingLookup pending_track
)
    : NavigationPage("playlist", StackDirection::Vertical), m_item(std::move(item)), m_thumbnails(thumbnails),
      m_playback(playback), m_menu(menu) {
    set_type_name("PlaylistOverlay");
    set_size({grow(), grow()});
    set_spacing(PlaylistSpacing);
    set_scrollable(true);
    set_visible(false);

    auto& header = add<Container>("details", StackDirection::Horizontal);
    header.set_size({grow(), fit()});
    header.set_spacing(20.0f);
    header.set_content_alignment(Anchor::TopLeft);
    header.configure_all_styles([](Style& style) { style.padding({20.0f, 8.0f, 20.0f, 0.0f}); });
    m_cover = &header.add<MediaCoverWidget>(m_thumbnails, 208.0f, m_item.thumbnails, true);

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

    // the spacer consumes spare cover height without constraining an expanded description
    details.add<Container>("controls-spacer").set_size({grow(), grow()});

    auto& controls = details.add<Container>("controls", StackDirection::Horizontal);
    m_controls = &controls;
    controls.set_size({grow(), fit()});
    controls.set_spacing(8.0f);
    controls.configure_all_styles([](Style& style) { style.padding({0.0f, 8.0f, 0.0f, 5.0f}); });
    controls.set_enabled(false);
    controls.set_opacity(0.0f, {0.0f});

    m_play = &controls.add<PlaylistControlWidget>("icons/play.svg");
    m_play->set_enabled(false);
    m_play->on_click([this] {
        if (m_playback.queue().matches_prefix(m_browser.playlist().tracks, m_item.endpoint.browse_id)) {
            m_playback.toggle_pause();
        } else {
            play(0);
        }
    });

    m_edit = &controls.add<PlaylistControlWidget>("icons/edit.svg");
    m_edit->set_visible(false);
    m_edit->on_click([this, edit_playlist = std::move(edit_playlist)] {
        if (edit_playlist) edit_playlist(m_browser.playlist());
    });

    m_status = &add<MusiqText>("");
    m_loading = &add<SpinnerWidget>();

    m_loading->set_size({grow(), px(24)});
    m_loading->set_visible(false);

    m_tracks = &add<TrackList>(links);
    m_tracks->set_size({grow(), fit()});
    m_tracks->set_scrollable(false);
    m_tracks->set_item_height(TrackHeight);
    m_tracks->set_spacing(TrackSpacing);
    m_tracks->set_overscan(2);
    m_tracks->set_pending_lookup(std::move(pending_track));
    m_tracks->set_items(0, [this](std::size_t index) -> Node& {
        const auto& playlist = m_browser.playlist();
        const bool loading = index >= playlist.tracks.size();
        if (loading) {
            m_browser.load_more();
        }

        if (auto* card = m_tracks->find_track(index, loading)) {
            return *card;
        }

        if (loading) {
            return m_tracks->add_track(index, MusicItem{}, m_thumbnails, true, index + 1);
        }

        const auto& item = playlist.tracks[index];
        auto& card = m_tracks->add_track(index, item, m_thumbnails, false, index + 1);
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

    auto& recommended_title = m_recommended_section->add<MusiqText>("Recommended", FontWeight::Semibold);
    recommended_title.configure_all_styles([](Style& style) { style.padding({8.0f, 0.0f}); });

    m_recommended_status = &m_recommended_section->add<MusiqText>("");
    m_recommended_tracks = &m_recommended_section->add<TrackList>(links);
    m_recommended_tracks->set_size({grow(), fit()});
    m_recommended_tracks->set_scrollable(false);
    m_recommended_tracks->set_item_height(TrackHeight);
    m_recommended_tracks->set_spacing(TrackSpacing);
    m_recommended_tracks->set_items(0, [this](std::size_t index) -> Node& {
        if (auto* card = m_recommended_tracks->find_track(index)) {
            return *card;
        }

        const auto& item = m_browser.recommendations()[index];
        auto& card = m_recommended_tracks->add_track(index, item, m_thumbnails);
        card.on_click([this, index] { m_playback.play(m_browser.recommendations()[index]); });

        attach_context_menu(card, [this, index](ImVec2 position) {
            const auto& recommendations = m_browser.recommendations();
            return index < recommendations.size() && m_menu.open_media_menu(recommendations[index], {}, position);
        });

        return card;
    });

    m_recommended_section->set_visible(false);
}

void PlaylistOverlay::invalidate() {
    m_browser.invalidate();
    m_controls->set_enabled(false);
    m_controls->set_opacity(0.0f, {0.0f});
}

bool PlaylistOverlay::append_added_track(MusicItem track) {
    if (!m_browser.append_added_track(std::move(track))) return false;
    refresh();
    return true;
}

void PlaylistOverlay::remove_track(std::string_view set_video_id) {
    const auto index = m_browser.remove_track(set_video_id);
    if (!index) return;

    m_tracks->retain([index = *index](std::uint64_t row) { return row < index; });
    refresh_track_count();
    update_playback();
}

void PlaylistOverlay::update_cover(const std::vector<MusicThumbnail>& thumbnails) {
    m_browser.set_thumbnails(thumbnails);
    m_cover->set_thumbnails(thumbnails.empty() ? m_item.thumbnails : thumbnails);
}

NavigationScrollStyle PlaylistOverlay::navigation_scroll_style() const {
    return {.background_distance = 380.0f, .gradient_color = gradient_color()};
}

Color PlaylistOverlay::gradient_color() const {
    const auto& theme = surface().theme();
    return interpolate_color(theme.background_color, m_cover->accent().value_or(theme.background_secondary_color), 0.55f);
}

bool PlaylistOverlay::editable() const {
    return playlist().owned && !is_liked_music_playlist(m_item.endpoint.browse_id);
}

const std::string& PlaylistOverlay::browse_id() const {
    return m_item.endpoint.browse_id;
}

void PlaylistOverlay::load(const YoutubeMusicSession& session, PlaylistLoad mode) {
    if (!m_browser.load(session, m_item, mode)) {
        update_playback();
        return;
    }

    m_controls->set_enabled(false);
    m_controls->set_opacity(0.0f, {0.0f});

    if (mode != PlaylistLoad::Reload) {
        scroll().seek_to({}, ScrollBehavior::Instant);
        refresh();
    } else {
        m_status->set_visible(false);
        m_loading->set_visible(true);
    }
}

PlaylistChange PlaylistOverlay::poll() {
    const auto change = m_browser.poll(m_item);
    if (change == PlaylistChange::None) return change;

    if (change == PlaylistChange::Recommendations) {
        m_recommended_tracks->clear_tracks();
        refresh_recommendations();
        return change;
    }

    if (change == PlaylistChange::Loaded) {
        m_tracks->clear_tracks();
        m_recommended_tracks->clear_tracks();
        m_controls->set_enabled(true);
        m_controls->fade_in({0.22f});
    }
    refresh();
    return change;
}

void PlaylistOverlay::play(std::size_t start) {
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

void PlaylistOverlay::show_action_error(std::string message) {
    m_status->set_text(std::move(message));
    m_status->set_visible(!m_status->empty());
}

void PlaylistOverlay::reveal_track(const MusicItem& track, ScrollBehavior behavior) {
    m_track_reveal = {track.endpoint.video_id, track.playlist_set_video_id, behavior};
}

void PlaylistOverlay::draw_children() {
    const auto play_background = gradient_color();
    if (m_play->style().background_color().value != play_background) {
        const auto& controls = surface().theme().controls;
        m_play->style().background_color(play_background);
        m_play->style(StyleType::FOCUS).background_color(play_background);
        const auto hover = interpolate_color(play_background, controls.hover_color, 0.35f);
        m_play->style(StyleType::HOVER).background_color(hover);
        m_play->style(StyleType::ACTIVE).background_color(hover);
    }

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

void PlaylistOverlay::update_playback() {
    const auto& queue = m_playback.queue();
    const bool paused = !queue.matches_prefix(m_browser.playlist().tracks, m_item.endpoint.browse_id) || m_playback.paused();
    m_play->set_icon(paused ? "icons/play.svg" : "icons/pause.svg");
}

void PlaylistOverlay::refresh() {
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

    m_loading->set_visible(loading);
    m_status->set_text(m_browser.error());
    m_status->set_visible(!loading && !m_status->empty());

    refresh_recommendations();
}

void PlaylistOverlay::refresh_recommendations() {
    const auto& recommendations_error = m_browser.recommendations_error();
    m_recommended_section->set_visible(
        (!m_browser.loading() || m_browser.appending()) && !m_browser.playlist().continuation &&
        (!m_browser.recommendations().empty() || !recommendations_error.empty())
    );
    m_recommended_status->set_text(recommendations_error);
    m_recommended_status->set_visible(!m_recommended_status->empty());
    m_recommended_tracks->set_items(m_browser.recommendations().size());
}

void PlaylistOverlay::refresh_track_count() {
    const auto max_count = static_cast<std::size_t>(std::numeric_limits<int>::max() - 1);
    m_tracks->set_items(std::min(m_browser.track_count(), max_count));
}

void PlaylistOverlay::apply_theme_defaults(const Theme& theme) {
    Container::apply_theme_defaults(theme);
    configure_all_styles([](Style& style) { style.padding({12.0f, 0.0f}); });

    m_cover->configure_all_styles([](Style& style) {
        style.box_shadow({.offset = {0.0f, 6.0f}, .blur = 24.0f, .color = rgba(0.0f, 0.0f, 0.0f, 0.45f)});
    });

    m_recommended_section->configure_all_styles([](Style& style) {
        style.margin({0.0f, 20.0f, 0.0f, 24.0f}).padding({12.0f, 0.0f, 12.0f, 10.0f});
    });
}
