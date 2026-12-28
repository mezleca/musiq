#include "queue.hpp"
#include "app/actions/media.hpp"
#include "app/widgets/button.hpp"
#include "app/widgets/menu/context.hpp"
#include "app/widgets/media/card.hpp"
#include "app/widgets/text.hpp"
#include "playback/controller.hpp"

#include <algorithm>
#include <arbor/style/theme.hpp>
#include <cstdint>
#include <format>
#include <unordered_set>
#include <utility>

using namespace ui;

class QueueLoadMoreButton final : public MusiqIconButtonWidget {
public:
    QueueLoadMoreButton() : MusiqIconButtonWidget("icons/plus.svg", 40.0f, 20.0f) {}

protected:
    void apply_theme_defaults(const Theme& theme) override {
        MusiqIconButtonWidget::apply_theme_defaults(theme);
        style().background_color(theme.accent_color).color(rgb(255, 255, 255)).border_radius(20.0f);
        set_widget_style(button_style(theme, theme.accent_hover_color));
    }
};

QueueOverlay::QueueOverlay(PlaybackController& playback, MediaActions& media) : ModalOverlay("queue"), m_playback(playback) {
    set_type_name("QueueOverlay");
    auto& panel = content();
    panel.set_size({{px(0), px(680)}, percent(75)});

    auto& heading = panel.add<Container>("heading", StackDirection::Horizontal);
    heading.set_size({grow(), fit()});
    heading.set_content_alignment(Anchor::CenterLeft);
    auto& title = heading.add<MusiqText>("Queue", FontWeight::Bold, 22.0f);
    title.set_size({grow(), fit()});

    auto& close = heading.add<MusiqIconButtonWidget>("icons/close.svg");
    close.on_click([this] { set_visible(false); });

    m_status = &panel.add<MusiqText>("");

    m_tracks = &panel.add<TrackList>(media);
    m_tracks->set_size({grow(), grow()});
    m_tracks->set_spacing(6.0f);
    m_tracks->set_overscan(2);
    m_tracks->set_items(1, [this, &media](std::size_t index) -> Node& {
        const auto& entries = m_playback.queue().entries();
        if (entries.empty() && m_playback.loading() && m_playback.error().empty()) {
            return m_tracks->track_row(index).card;
        }

        // use the extra virtual row for the load-more button
        if (index >= entries.size()) {
            if (!m_more_row) {
                m_more_row = &m_tracks->add<Container>("load-more", StackDirection::Horizontal);
                m_more_row->set_size({grow(), px(64)});
                m_more_row->set_content_alignment(Anchor::Center);
                m_more_row->style().padding({0.0f, 8.0f});
                m_more = &m_more_row->add<QueueLoadMoreButton>();
                m_more->set_enabled(m_playback.queue().current() && !m_playback.page_loading());
                m_more->on_click([this] { m_playback.load_more(); });
            }

            return *m_more_row;
        }

        const auto& entry = entries[index];
        auto [card, needs_binding] = m_tracks->track_row(entry.id, &entry.media);
        if (!needs_binding) return card;

        card.on_click([this, id = entry.id] { m_playback.queue().select(id); });

        attach_context_menu(card, [this, &media, id = entry.id](ImVec2 position) {
            const auto& entries = m_playback.queue().entries();
            const auto found = std::ranges::find(entries, id, &QueueEntry::id);
            return found != entries.end() && media.open_media_menu(found->media, {.queue_entry_id = id}, position);
        });

        auto& remove = card.add<MusiqIconButtonWidget>("icons/close.svg");
        remove.on_event(EventType::Click, [this, id = entry.id](UiEvent& event) {
            m_playback.remove(id);
            event.stop_propagation();
        });

        return card;
    });
}

void QueueOverlay::show() {
    set_visible(true);
    refresh(true);
}

void QueueOverlay::refresh(bool entries_changed) {
    if (!visible()) {
        return;
    }

    auto& queue = m_playback.queue();
    const auto& entries = queue.entries();
    const auto* current = queue.current();

    m_tracks->set_current(current ? current->media.endpoint.video_id : "");

    // retain cards by entry ID so moves and duplicate tracks keep their own rows
    if (entries_changed) {
        std::unordered_set<std::uint64_t> ids;
        ids.reserve(entries.size());

        for (const auto& entry : entries) {
            ids.insert(entry.id);
        }

        m_tracks->retain([&ids](std::uint64_t id) { return ids.contains(id); });
    }

    auto status = m_playback.error();
    const bool loading = status.empty() && m_playback.loading();
    if (status.empty() && !loading) {
        status = entries.empty() ? "The queue is empty." : std::format("{} tracks", entries.size());
    }

    m_tracks->set_items(loading && entries.empty() ? 5 : entries.size() + 1);
    m_status->set_text(std::move(status));
    m_status->set_visible(!loading);

    if (m_more) {
        m_more->set_enabled(current && !m_playback.page_loading());
    }
}
