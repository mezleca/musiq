#pragma once

#include <arbor/widgets/image.hpp>
#include "../../youtube/schema/common.hpp"
#include <memory>
#include <optional>
#include <span>

class ThumbnailCache;
struct ThumbnailRequest;

class MediaCoverWidget : public ui::ImageWidget {
public:
    MediaCoverWidget(
        ThumbnailCache& thumbnails, float size, std::span<const MusicThumbnail> sources = {}, bool preserve_aspect = false
    );
    void set_thumbnails(std::span<const MusicThumbnail> thumbnails);
    std::optional<ui::Color> accent() const;
    bool awaiting_artwork() const {
        return !m_url.empty() && !m_loaded;
    }

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    void on_update(float dt) override;
    void draw_before() override;
    void paint_content(const ui::PaintContext& context) override;
    void set_texture(ui::TextureHandle texture);

private:
    ThumbnailCache& m_thumbnails;
    std::string m_url;
    std::optional<ui::Color> m_accent;
    ui::Color m_placeholder;
    std::shared_ptr<ThumbnailRequest> m_download;
    const float m_size;
    const bool m_preserve_aspect;
    bool m_loaded = false;
    bool m_has_texture = false;
    bool m_seen_in_draw = false;
};

class avatarWidget final : public MediaCoverWidget {
public:
    avatarWidget(ThumbnailCache& thumbnails, float size, std::span<const MusicThumbnail> sources = {});

private:
    void apply_theme_defaults(const ui::Theme& theme) override;

    float m_radius;
};
