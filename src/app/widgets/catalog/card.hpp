#pragma once

#include "app/widgets/button.hpp"

struct MusicItem;
class MediaActions;
class PlaybackController;

class CatalogTileWidget final : public MusiqButtonWidget {
public:
    CatalogTileWidget(const MusicItem& item, MediaActions& media, PlaybackController& playback);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
};
