#include "channel.hpp"
#include "app/widgets/media/cover.hpp"
#include "app/widgets/text.hpp"
#include "app/widgets/media/link-handler.hpp"

#include <utility>

using namespace ui;

static constexpr float ChannelTileAvatarSize = 104.0f;

channelCardBase::channelCardBase(
    const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, StackDirection direction, float avatar_size,
    float title_size, ImVec2 text_alignment
)
    : Container("channel", direction), m_item(item), m_links(links) {
    set_input_mode(InputMode::Target);

    const bool can_open = m_links.supports(item.endpoint);
    style().padding({8.0f}).cursor(can_open ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_NotAllowed);
    add<avatarWidget>(thumbnails, avatar_size, item.thumbnails);

    auto& details = add<Container>("details", StackDirection::Vertical);
    details.set_size({grow(), fit()});
    details.set_spacing(2.0f);

    auto& name = details.add<MusiqText>(item.title, FontWeight::Bold, title_size);
    name.set_size({grow(), fit()});
    name.set_overflow(TextOverflow::Ellipsis);
    name.set_alignment(text_alignment);

    std::string subtitle;
    for (const auto& run : item.subtitle) {
        subtitle += run.text;
    }

    if (subtitle.empty()) {
        subtitle = item.endpoint.page_type == "MUSIC_PAGE_TYPE_USER_CHANNEL" ? "Profile" : "Artist";
    }

    auto& subtitle_text = details.add<MusiqSecondaryText>(std::move(subtitle));
    subtitle_text.set_alignment(text_alignment);
    subtitle_text.set_size({grow(), fit()});
    subtitle_text.set_overflow(TextOverflow::Ellipsis);
}

void channelCardBase::event(UiEvent& event) {
    if (event.type == EventType::Click && m_links.supports(m_item.endpoint)) {
        event.stop_propagation();
        m_links.open(m_item);
    }
}

RowChannelCard::RowChannelCard(const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links)
    : channelCardBase(item, thumbnails, links, StackDirection::Horizontal, 56.0f, 16.0f, {0.0f, 0.5f}) {
    set_type_name("RowChannelCard");
    set_size({grow(), fit()});
    set_content_alignment(Anchor::CenterLeft);
    set_spacing(10.0f);
}

ChannelCard::ChannelCard(const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links)
    : channelCardBase(item, thumbnails, links, StackDirection::Vertical, ChannelTileAvatarSize, 18.0f, {0.5f, 0.5f}) {
    set_type_name("ChannelCard");
    set_size({px(ChannelTileAvatarSize + 24.0f), fit()});
    set_content_alignment(Anchor::TopCenter);
    set_spacing(8.0f);
}
