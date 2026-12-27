#pragma once

#include "modal-overlay.hpp"
#include "../widgets/track-list.hpp"

class MediaMenuHandler;
class MusiqText;
class MusiqIconButtonWidget;
class PlaybackController;

class QueueOverlay final : public ModalOverlay {
public:
    QueueOverlay(PlaybackController& playback, ThumbnailCache& thumbnails, MediaLinkHandler& links, MediaMenuHandler& menu);
    void show();
    void refresh(bool entries_changed = false);

private:
    PlaybackController& m_playback;
    MediaMenuHandler& m_menu;
    TrackList* m_tracks;
    MusiqText* m_status;
    ui::Container* m_more_row = nullptr;
    MusiqIconButtonWidget* m_more = nullptr;
};
