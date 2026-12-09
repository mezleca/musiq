#include "media-link.hpp"
#include "text.hpp"
#include "../media-link-handler.hpp"
#include "../../utils/media.hpp"
#include "../../youtube/schema/common.hpp"

#include <utility>

using namespace ui;
using namespace utils::media;

class mediaLinkWidget final : public musiqLinkText {
public:
    mediaLinkWidget(MediaLinkHandler& links, const MusicTextRun& link)
        : musiqLinkText(link.text), m_links(links), m_endpoint(link.endpoint) {
        set_overflow(TextOverflow::Ellipsis);
    }

protected:
    void apply_theme_defaults(const Theme& theme) override {
        musiqLinkText::apply_theme_defaults(theme);

        style(StyleType::HOVER).color(theme.text_secondary_color);
        style(StyleType::ACTIVE).color(theme.text_secondary_color);
    }

    void event(UiEvent& event) override {
        if (event.type != EventType::Click) return;

        MusicItem item;
        item.title = text();
        item.endpoint = m_endpoint;

        // stop the click before it reaches the track card and starts playback
        event.stop_propagation();
        m_links.open(item);
    }

private:
    MediaLinkHandler& m_links;
    MusicEndpoint m_endpoint;
};

mediaBylineWidget::mediaBylineWidget(MediaLinkHandler& links) : Container("artist", StackDirection::Horizontal), m_links(links) {
    set_size({grow(), fit()});
    configure_all_styles([](Style& style) { style.overflow(Overflow::Clip); });
}

void mediaBylineWidget::set_item(const MusicItem& item) {
    clear();
    bool has_link = false;
    for (const auto& artist : item.subtitle) {
        if (!is_channel(artist.endpoint) || !m_links.supports(artist.endpoint) || artist.text.empty()) continue;
        if (has_link) add<MusiqText>(", ");
        add<mediaLinkWidget>(m_links, artist);
        has_link = true;
    }
    if (has_link) return;

    if (auto name = media_artist(item); !name.empty()) {
        auto& artist = add<MusiqText>(std::move(name));
        artist.set_size({grow(), fit()});
        artist.set_overflow(TextOverflow::Ellipsis);
    } else if (const auto* album = media_album(item); album && m_links.supports(album->endpoint)) {
        add<mediaLinkWidget>(m_links, *album).set_size({grow(), fit()});
    }
}
