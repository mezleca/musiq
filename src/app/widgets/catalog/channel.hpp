#pragma once

#include <arbor/layout/container.hpp>

struct MusicItem;
class MediaActions;

class channelCardBase : public ui::Container {
protected:
    channelCardBase(
        const MusicItem& item, MediaActions& media, ui::StackDirection direction, float avatar_size, float title_size,
        ImVec2 text_alignment
    );
    void event(ui::UiEvent& event) override;

private:
    const MusicItem& m_item;
    MediaActions& m_media;
};

class RowChannelCard final : public channelCardBase {
public:
    RowChannelCard(const MusicItem& item, MediaActions& media);
};

class ChannelCard final : public channelCardBase {
public:
    ChannelCard(const MusicItem& item, MediaActions& media);
};
