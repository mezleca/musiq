#pragma once

#include <arbor/layout/container.hpp>
#include <functional>
#include <cstdint>
#include "../widgets/button.hpp"
#include "../widgets/context-menu.hpp"

class MusiqText;
class MediaCoverWidget;
class ThumbnailCache;
class PlaybackController;
class MpvPlayer;
class SpinnerWidget;
class MusiqSliderWidget;
class MediaLinkHandler;
class mediaBylineWidget;
struct MusicItem;

class QueueButtonWidget final : public MusiqAccentIconButtonWidget {
public:
    QueueButtonWidget();

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    void draw_after() override;
};

class PlayerBarOverlay final : public ui::Container {
public:
    PlayerBarOverlay(
        ThumbnailCache& thumbnails, MpvPlayer& player, PlaybackController& playback, std::function<void(int)> volume_changed,
        MediaLinkHandler& links, MediaMenuHandler& menu
    );
    void refresh();
    void set_volume(int volume) {
        m_volume = volume;
    }

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
    MpvPlayer& m_player;
    PlaybackController& m_playback;
    MusiqText* m_title;
    mediaBylineWidget* m_byline;
    MusiqText* m_duration;
    MusiqText* m_position;
    MusiqText* m_status;
    ui::Widget* m_selection;
    MediaCoverWidget* m_cover;
    MusiqButtonWidget* m_previous;
    MusiqButtonWidget* m_next;
    MusiqIconButtonWidget* m_random;
    MusiqIconButtonWidget* m_repeat;
    MusiqIconButtonWidget* m_play;
    SpinnerWidget* m_spinner;
    MusiqSliderWidget* m_seek;
    std::uint64_t m_current_id = 0;
    double m_volume = 80;
    double m_progress = 0;
    int m_position_seconds = -1;
    int m_duration_seconds = -1;
};
