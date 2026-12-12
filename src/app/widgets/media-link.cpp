#include "media-link.hpp"
#include "text.hpp"
#include "../media-link-handler.hpp"
#include "../../utils/media.hpp"
#include "../../youtube/schema/common.hpp"

#include <arbor/style/theme.hpp>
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
    void input_state_changed() override {
        musiqLinkText::input_state_changed();
        if (const auto* current_theme = theme()) {
            const auto input = input_state();
            style().color(input.hovered || input.active ? current_theme->text_secondary_color : current_theme->text_color);
        }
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
    style().overflow(Overflow::Clip);
}

void mediaBylineWidget::set_item(const MusicItem& item, std::string label) {
    clear();
    bool has_link = false;
    for (const auto& artist : item.subtitle) {
        if (!is_channel(artist.endpoint) || !m_links.supports(artist.endpoint) || artist.text.empty()) continue;
        if (has_link) {
            add<MusiqText>(", ");
        } else if (!label.empty()) {
            add<MusiqText>(label + " by ");
        }
        add<mediaLinkWidget>(m_links, artist);
        has_link = true;
    }
    if (has_link) {
        set_visible(true);
        return;
    }

    auto name = media_artist(item);
    if (!name.empty() || !label.empty()) {
        if (!label.empty()) {
            name = name.empty() ? std::move(label) : label + " by " + name;
        }
        auto& artist = add<MusiqText>(std::move(name));
        artist.set_size({grow(), fit()});
        artist.set_overflow(TextOverflow::Ellipsis);
        set_visible(true);
    } else if (const auto* album = media_album(item); album && m_links.supports(album->endpoint)) {
        add<mediaLinkWidget>(m_links, *album).set_size({grow(), fit()});
        set_visible(true);
    } else {
        set_visible(false);
    }
}

void mediaBylineWidget::set_author(const MusicTextRun& author) {
    clear();
    set_visible(!author.text.empty());
    if (author.text.empty()) {
        return;
    }

    if (m_links.supports(author.endpoint)) {
        add<mediaLinkWidget>(m_links, author).set_size({grow(), fit()});
    } else {
        auto& text = add<MusiqText>(author.text);
        text.set_size({grow(), fit()});
        text.set_overflow(TextOverflow::Ellipsis);
    }
}
