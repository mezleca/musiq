#include "channel-card.hpp"
#include "media-cover.hpp"
#include "text.hpp"
#include "../media-link-handler.hpp"

#include <utility>

using namespace ui;

class ChannelAvatarWidget final : public MediaCoverWidget {
public:
    ChannelAvatarWidget(ThumbnailCache& thumbnails, float size, std::span<const MusicThumbnail> sources)
        : MediaCoverWidget(thumbnails, size, sources), m_radius(size / 2.0f) {}

protected:
    void apply_theme_defaults(const Theme& theme) override {
        MediaCoverWidget::apply_theme_defaults(theme);
        configure_all_styles([this](Style& style) { style.border_radius(m_radius); });
    }

private:
    float m_radius;
};

ChannelCardWidget::ChannelCardWidget(const MusicItem& item, ThumbnailCache& thumbnails, MediaLinkHandler& links, bool tile)
    : Container("channel", tile ? StackDirection::Vertical : StackDirection::Horizontal), m_item(item), m_links(links) {
    set_type_name("ChannelCardWidget");
    set_size({tile ? px(192.0f) : grow(), fit()});
    set_content_alignment(tile ? Anchor::TopCenter : Anchor::CenterLeft);
    set_input_mode(InputMode::Target);
    set_spacing(tile ? 8.0f : 12.0f);
    const bool can_open = m_links.supports(item.endpoint);
    configure_all_styles([can_open](Style& style) {
        style.padding({8.0f}).cursor(can_open ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_NotAllowed);
    });
    add<ChannelAvatarWidget>(thumbnails, tile ? 168.0f : 60.0f, item.thumbnails);

    auto& details = add<Container>("details", StackDirection::Vertical);
    details.set_size({grow(), fit()});
    details.set_spacing(2.0f);
    const ImVec2 alignment{tile ? 0.5f : 0.0f, 0.5f};
    auto& name = details.add<MusiqText>(item.title, FontWeight::Semibold, 18.0f);
    name.set_size({grow(), fit()});
    name.set_overflow(TextOverflow::Ellipsis);
    name.set_alignment(alignment);

    std::string subtitle;
    for (const auto& run : item.subtitle) {
        subtitle += run.text;
    }
    if (subtitle.empty()) {
        subtitle = item.endpoint.page_type == "MUSIC_PAGE_TYPE_USER_CHANNEL" ? "Profile" : "Artist";
    }
    details.add<MusiqSecondaryText>(std::move(subtitle)).set_alignment(alignment);
}

void ChannelCardWidget::event(UiEvent& event) {
    if (event.type == EventType::Click && m_links.supports(m_item.endpoint)) {
        event.stop_propagation();
        m_links.open(m_item);
    }
}
