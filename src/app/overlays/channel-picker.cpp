#include "channel-picker.hpp"
#include "../theme.hpp"
#include "../widgets/button.hpp"
#include "../widgets/text.hpp"
#include "../../youtube/session.hpp"

#include <algorithm>
#include <ranges>
#include <utility>

using namespace ui;

ChannelPickerOverlay::ChannelPickerOverlay(Node& anchor, std::function<void(std::string)> select)
    : LayerContainer("channel-picker", LayerMode::Popup), m_anchor(anchor), m_select(std::move(select)) {
    set_type_name("ChannelPickerOverlay");
    set_size({px(320), fit()});
    set_spacing(8.0f);
    set_input_mode(InputMode::Blocker);
    set_visible(false);

    add<MusiqText>("Choose your YouTube channel", FontWeight::Bold, 22.0f);
    m_status = &add<MusiqText>("Could not open this channel. Try again.");
    m_status->set_visible(false);
    m_channels = &add<Container>("identities", StackDirection::Vertical);
    m_channels->set_size({grow(), fit()});
    m_channels->set_spacing(8.0f);
}

void ChannelPickerOverlay::apply_theme_defaults(const Theme& theme) {
    LayerContainer::apply_theme_defaults(theme);

    configure_all_styles([&theme](Style& style) {
        style.padding({12.0f});
        style.background_color(MusiqTheme::navigation_control_background(theme.background_secondary_color));
        style.border(BorderEdge{.size = 1.0f, .type = BorderType::Solid});
        style.border_radius(theme.metrics.popup_rounding);
        style.border_color(theme.border_color);
    });
}

void ChannelPickerOverlay::show(const std::vector<MusicIdentity>& identities, bool failed) {
    refresh(identities, failed);
    m_dismissed = false;
    set_visible(true);
    open_popup();
}

void ChannelPickerOverlay::refresh(const std::vector<MusicIdentity>& identities, bool failed) {
    auto buttons = m_channels->children() | std::views::filter([](const auto& node) { return !node->removal_pending(); });
    const bool reuse = std::ranges::equal(buttons, identities, [](const auto& button, const MusicIdentity& identity) {
        return button->id() == identity.data_sync_id;
    });
    if (!reuse) m_channels->clear();

    auto existing = buttons.begin();
    for (const auto& identity : identities) {
        auto label = identity.name;
        if (!identity.handle.empty()) label += "  " + identity.handle;

        if (reuse) {
            static_cast<MusiqButtonWidget*>((*existing++).get())->set_text(std::move(label));
            continue;
        }

        auto& button = m_channels->add<MusiqButtonWidget>(std::move(label), LayoutSize{grow(), fit()});
        button.set_id(identity.data_sync_id);
        button.set_text_alignment({0.0f, 0.5f});
        button.on_click([this, id = identity.data_sync_id] { m_select(id); });
    }

    m_status->set_visible(failed);
}

bool ChannelPickerOverlay::take_dismissed() {
    return std::exchange(m_dismissed, false);
}

bool ChannelPickerOverlay::paint() {
    const auto anchor = m_anchor.layout().visual_rect();
    set_popup_position({anchor.max.x - layout().size().x, anchor.max.y + 4.0f});

    if (LayerContainer::paint()) {
        return true;
    }

    set_visible(false);
    m_dismissed = true;
    return false;
}
