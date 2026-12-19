#include "media-cover.hpp"
#include "spinner.hpp"
#include "../theme.hpp"
#include "../resources/thumbnails.hpp"
#include "../../utils/media.hpp"

#include <arbor/runtime.hpp>
#include <arbor/surface.hpp>
#include <algorithm>
#include <utility>

using namespace ui;
using namespace utils::media;

MediaCoverWidget::MediaCoverWidget(
    ThumbnailCache& thumbnails, float size, std::span<const MusicThumbnail> sources, bool preserve_aspect
)
    : m_thumbnails(thumbnails), m_size(size), m_preserve_aspect(preserve_aspect) {
    set_type_name("MediaCoverWidget");
    set_size({px(size), px(size)});
    set_fit(preserve_aspect ? ImageFit::Contain : ImageFit::Cover);

    set_thumbnails(sources);
}

void MediaCoverWidget::set_thumbnails(std::span<const MusicThumbnail> thumbnails) {
    const auto* source = select_thumbnail(thumbnails, m_size * dpi_scale());
    const std::string_view url = source ? std::string_view(source->url) : std::string_view{};
    if (url == m_url) return;

    m_url = url;
    m_download = {};
    m_loaded = false;

    // keep the previous artwork visible until its replacement finishes decoding
    if (m_url.empty()) {
        set_texture(nullptr);
        if (m_preserve_aspect) set_size({px(m_size), px(m_size)});
        m_accent.reset();
    }
}

avatarWidget::avatarWidget(ThumbnailCache& thumbnails, float size, std::span<const MusicThumbnail> sources)
    : MediaCoverWidget(thumbnails, size, sources), m_radius(size / 2.0f) {}

void avatarWidget::apply_theme_defaults(const Theme& theme) {
    MediaCoverWidget::apply_theme_defaults(theme);
    style().border_radius(m_radius);
}

std::optional<Color> MediaCoverWidget::accent() const {
    return m_accent;
}

void MediaCoverWidget::apply_theme_defaults(const Theme& theme) {
    ImageWidget::apply_theme_defaults(theme);
    m_placeholder = MusiqTheme::cover_placeholder_gradient(theme);

    style().color(rgba(255, 255, 255, 255)).border_radius(theme.controls.rounding);
}

void MediaCoverWidget::set_texture(TextureHandle texture) {
    m_has_texture = static_cast<bool>(texture);
    ImageWidget::set_texture(std::move(texture));
}

void MediaCoverWidget::draw_before() {
    const auto rect = layout().visual_rect();
    if (!ImGui::IsRectVisible(rect.min, rect.max)) {
        // let the texture cache evict covers that have scrolled out of view
        if (m_loaded && m_has_texture && !m_url.empty()) {
            set_texture(nullptr);
            m_loaded = false;
        }
        return;
    }

    if (m_loaded) {
        return;
    }

    auto image = m_thumbnails.resolve(surface().runtime().textures(), m_url, m_download);
    if (m_download) {
        return;
    }

    if (m_preserve_aspect) {
        if (image) {
            const auto size = image->size();
            const float scale = m_size / std::max(size.x, size.y);
            set_size({px(size.x * scale), px(size.y * scale)});
        } else {
            set_size({px(m_size), px(m_size)});
        }
    }

    m_accent = m_thumbnails.accent(m_url);
    set_texture(std::move(image));
    m_loaded = true;
}

void MediaCoverWidget::paint_content(const PaintContext& context) {
    if (m_has_texture) {
        ImageWidget::paint_content(context);
    } else {
        context.painter.rect_filled(context.content_rect, m_placeholder, context.style.border_radius());
    }

    if (m_loaded || m_has_texture || m_url.empty()) {
        return;
    }

    const auto rect = context.painter.to_screen(context.content_rect);
    if (!ImGui::IsRectVisible(rect.min, rect.max)) {
        return;
    }

    paint_spinner(context.painter, context.content_rect, surface().theme().text_color);
}
