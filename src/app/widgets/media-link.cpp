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
    mediaLinkWidget(MediaLinkHandler& links, const MusicTextRun& link, FontWeight weight = FontWeight::Regular, bool muted = true)
        : musiqLinkText(link.text, weight), m_links(links), m_endpoint(link.endpoint), m_muted(muted) {
        set_overflow(TextOverflow::Ellipsis);
    }

protected:
    void apply_theme_defaults(const Theme& theme) override {
        musiqLinkText::apply_theme_defaults(theme);
        update_color(theme);
    }

    void input_state_changed() override {
        musiqLinkText::input_state_changed();
        if (const auto* current_theme = theme()) {
            update_color(*current_theme);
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
    void update_color(const Theme& theme) {
        const auto input = input_state();
        const bool muted = (input.hovered || input.active) ? !m_muted : m_muted;
        style().color(muted ? theme.text_secondary_color : theme.text_color);
    }

    MediaLinkHandler& m_links;
    MusicEndpoint m_endpoint;
    bool m_muted;
};

mediaBylineWidget::mediaBylineWidget(MediaLinkHandler& links) : Container("artist", StackDirection::Horizontal), m_links(links) {
    set_size({grow(), fit()});
    style().overflow(Overflow::Clip);
}

void mediaBylineWidget::set_item(const MusicItem& item, SubtitleFlags flags) {
    clear();
    bool has_content = false;
    const auto add_separator = [&] {
        if (has_content) {
            add<MusiqText>(" • ");
        }
    };

    if (has_flag(flags, SubtitleFlags::Type)) {
        auto type = media_type(item);
        // playlist sections already identify their contents, so the type would be redundant
        if (!type.empty() && type != "Playlist") {
            add<MusiqText>(std::move(type));
            has_content = true;
        }
    }

    if (has_flag(flags, SubtitleFlags::Artist)) {
        bool has_link = false;
        for (const auto& artist : item.subtitle) {
            if (!is_channel(artist.endpoint) || !m_links.supports(artist.endpoint) || artist.text.empty()) continue;
            if (has_link) {
                add<MusiqText>(", ");
            } else {
                add_separator();
            }
            add<mediaLinkWidget>(m_links, artist);
            has_link = true;
        }
        if (has_link) {
            has_content = true;
        } else {
            auto name = media_artist(item);
            if (!name.empty()) {
                add_separator();
                auto& artist = add<MusiqSecondaryText>(std::move(name), 17.0f);
                const bool trailing_views = has_flag(flags, SubtitleFlags::Views) && !item.views.empty();
                // keep trailing views next to the artist instead of pushing them to the row end
                artist.set_size({trailing_views ? fit() : grow(), fit()});
                artist.set_overflow(TextOverflow::Ellipsis);
                has_content = true;
            } else if (!has_content) {
                if (const auto* album = media_album(item); album && m_links.supports(album->endpoint)) {
                    add<mediaLinkWidget>(m_links, *album).set_size({grow(), fit()});
                    has_content = true;
                }
            }
        }
    }

    if (has_flag(flags, SubtitleFlags::Views) && !item.views.empty()) {
        add_separator();
        add<MusiqText>(item.views);
        has_content = true;
    }

    set_visible(has_content);
}

void mediaBylineWidget::set_author(const MusicTextRun& author) {
    clear();
    set_visible(!author.text.empty());
    if (author.text.empty()) {
        return;
    }

    if (m_links.supports(author.endpoint)) {
        add<mediaLinkWidget>(m_links, author, FontWeight::Semibold, false).set_size({grow(), fit()});
    } else {
        auto& text = add<MusiqText>(author.text, FontWeight::Semibold);
        text.set_size({grow(), fit()});
        text.set_overflow(TextOverflow::Ellipsis);
    }
}
