#pragma once

#include <arbor/layout/container.hpp>
#include <cstdint>
#include <functional>

namespace ui {
    class Widget;
}

class MusiqText;
class MusiqButtonWidget;
class MusiqIconButtonWidget;
class MediaCoverWidget;
class PlaybackController;
class MediaActions;
class SpinnerWidget;
class MusiqSliderWidget;
class mediaBylineWidget;

class PlayerBar final : public ui::Container {
public:
    PlayerBar(
        PlaybackController& playback, MediaActions& media, std::function<void()> open_queue,
        std::function<void(int)> volume_changed
    );
    void refresh();

    void set_volume(int volume) {
        m_volume = volume;
    }

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;

private:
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
