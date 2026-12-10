#include "catalog-card.hpp"
#include "text.hpp"
#include "media-cover.hpp"
#include "media-link.hpp"
#include "placeholder.hpp"
#include "../media-link-handler.hpp"
#include "../../playback/controller.hpp"
#include "../../utils/media.hpp"
#include "../../youtube/schema/common.hpp"
#include <arbor/surface.hpp>

using namespace ui;
using namespace utils::media;

static std::string playlist_subtitle(const MusicItem& item) {
    const bool album = is_album(item.endpoint);
    auto type = subtitle_part(item);
    if (type != "EP" && type != "Single") type = album ? "Album" : "Playlist";

    const auto artist = media_artist(item);
    return artist.empty() ? type : type + " by " + artist;
}

static void add_card_text(Container& container, std::string text, FontWeight weight, std::string id, bool loading) {
    MusiqText* label;

    if (loading) {
        label = &container.add<PlaceholderText>(weight);
    } else {
        label = &container.add<MusiqText>(std::move(text), weight);
    }

    label->set_id(std::move(id));
    label->set_size({grow(), fit()});
    label->set_overflow(TextOverflow::Ellipsis);
}

static void add_card_cover(Container& container, const MusicItem& item, ThumbnailCache& thumbnails, float size, bool loading) {
    if (loading) {
        container.add<PlaceholderCover>(size);
    } else {
        container.add<MediaCoverWidget>(thumbnails, size, item.thumbnails);
    }
}

MediaCardWidget::MediaCardWidget(
    const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, bool loading, std::size_t number
)
    : MusiqButtonWidget("", {grow(), fit()}), m_numbered(number != 0) {
    set_type_name("MediaCardWidget");
    set_direction(StackDirection::Horizontal);
    set_spacing(10.0f);
    set_content_alignment(Anchor::CenterLeft);
    set_enabled(!loading);

    if (m_numbered) {
        auto& index = add<MusiqText>(std::to_string(number), FontWeight::Regular);
        index.set_id("index");
        index.set_size({px(28), fit()});
        index.set_alignment({0.5f, 0.5f});
    }

    add_card_cover(*this, item, thumbnails, m_numbered ? 44.0f : 48.0f, loading);

    auto& details = add<Container>("details", StackDirection::Vertical);
    details.set_size({grow(), fit()});
    details.set_spacing(m_numbered ? 2.0f : 4.0f);

    add_card_text(details, item.title, FontWeight::Bold, "title", loading);
    if (loading) {
        add_card_text(details, "", FontWeight::Regular, "artist", true);
    } else {
        details.add<mediaBylineWidget>(links).set_item(item);
    }
}

void MediaCardWidget::apply_theme_defaults(const Theme& theme) {
    MusiqButtonWidget::apply_theme_defaults(theme);

    configure_all_styles([this, &theme](Style& style) {
        style.padding(BoxInsets{8.0f, m_numbered ? 6.0f : 8.0f})
            .background_color(theme.transparent)
            .border_radius(theme.controls.rounding)
            .border_thickness(0.0f);
    });

    style(StyleType::HOVER).background_color(theme.controls.hover_color);
    style(StyleType::ACTIVE).background_color(theme.controls.hover_color);
}

void MediaCardWidget::set_selected(bool selected) {
    static_cast<MusiqText*>(find("title"))->set_accented(selected);
}

class PlaylistPlayButton final : public MusiqIconButtonWidget {
public:
    PlaylistPlayButton() : MusiqIconButtonWidget("icons/play.svg", 24.0f) {}

protected:
    void apply_theme_defaults(const Theme& theme) override {
        MusiqIconButtonWidget::apply_theme_defaults(theme);
        configure_all_styles([&theme](Style& style) { style.padding({}).background_color(theme.transparent); });
    }
};

class PlaylistCoverOverlay final : public Container {
public:
    PlaylistCoverOverlay(Widget& owner, const MusicItem& item, PlaybackController& playback)
        : Container("controls"), m_owner(owner), m_playback(playback) {
        set_layout({.size = {grow(), grow()}, .in_flow = false});
        if (!is_playlist_destination(item.endpoint)) {
            return;
        }

        m_source = item.endpoint.browse_id;
        m_button = &add<PlaylistPlayButton>();
        m_button->set_layout({
            .size = {px(24), px(24)},
            .placement = {.anchor = Anchor::BottomRight, .origin = Anchor::BottomRight, .offset = {}},
            .in_flow = false,
        });

        m_button->on_event(EventType::Click, [this, &item](UiEvent& event) {
            if (m_playback.queue().current_from(m_source)) {
                m_playback.toggle_pause();
            } else {
                m_playback.play_playlist(item);
            }
            event.stop_propagation();
        });
    }

    void draw() override {
        const bool current = m_playback.queue().current_from(m_source);
        const auto input = m_owner.subtree_input_state();

        if (!current && !input.hovered && !input.active) {
            return;
        }

        Container::draw();
    }

protected:
    void on_update(float dt) override {
        Container::on_update(dt);

        const bool playing = m_playback.queue().current_from(m_source) && !m_playback.paused();

        // swap icons before drawing so the button stays in the bottom-right corner
        if (m_button && playing != m_playing) {
            m_playing = playing;
            m_button->set_icon(playing ? "icons/pause.svg" : "icons/play.svg");
        }
    }

    void apply_theme_defaults(const Theme& theme) override {
        Container::apply_theme_defaults(theme);
        configure_all_styles([&theme](Style& style) {
            style.padding({6.0f})
                .border_radius(theme.controls.rounding)
                .background_color(gradient(
                    GradientType::Linear, {{0.0f, rgba(0, 0, 0, 0)}, {1.0f, rgba(0, 0, 0, 89)}}, {0.0f, 0.0f}, {1.0f, 0.0f}
                ));
        });
    }

private:
    Widget& m_owner;
    PlaybackController& m_playback;
    std::string m_source;
    MusiqIconButtonWidget* m_button = nullptr;
    bool m_playing = false;
};

CatalogTileWidget::CatalogTileWidget(
    const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, MediaMenuHandler& menu,
    PlaybackController& playback
)
    : MusiqButtonWidget("", {px(176), fit()}) {
    set_type_name("CatalogTileWidget");
    set_direction(StackDirection::Vertical);
    set_spacing(8.0f);
    auto& cover = add<Container>("cover");
    cover.set_size({px(176), px(176)});
    cover.add<MediaCoverWidget>(thumbnails, 176.0f, item.thumbnails);
    auto& overlay = cover.add<PlaylistCoverOverlay>(*this, item, playback);
    attach_context_menu(*this, [&item, &menu](ImVec2 position) { return menu.open_media_menu(item, {}, position); }, &overlay);

    const bool can_open = links.supports(item.endpoint);
    set_enabled(can_open || is_playable(item));
    if (can_open) {
        on_click([&item, &links] { links.open(item); });
    } else {
        on_click([&item, &playback] { playback.play(item); });
    }

    auto& details = add<Container>("details", StackDirection::Vertical);
    details.set_size({grow(), fit()});
    details.set_spacing(4.0f);
    add_card_text(details, item.title, FontWeight::Bold, "title", false);
    add_card_text(
        details, is_playlist_destination(item.endpoint) ? playlist_subtitle(item) : media_artist(item), FontWeight::Regular,
        "metadata", false
    );
}

void CatalogTileWidget::apply_theme_defaults(const Theme& theme) {
    MusiqButtonWidget::apply_theme_defaults(theme);

    configure_all_styles([&theme](Style& style) {
        style.padding({}).background_color(theme.transparent).border_thickness(0.0f);
    });
}
