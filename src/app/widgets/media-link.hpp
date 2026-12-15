#pragma once

#include <arbor/layout/container.hpp>
#include <cstdint>
#include <string>

class MediaLinkHandler;
struct MusicItem;
struct MusicTextRun;

enum class SubtitleFlags : std::uint8_t {
    None = 0,
    Type = 1 << 0,
    Artist = 1 << 1,
    Views = 1 << 2,
};

constexpr SubtitleFlags operator|(SubtitleFlags lhs, SubtitleFlags rhs) {
    return static_cast<SubtitleFlags>(static_cast<std::uint8_t>(lhs) | static_cast<std::uint8_t>(rhs));
}

constexpr bool has_flag(SubtitleFlags flags, SubtitleFlags flag) {
    return (static_cast<std::uint8_t>(flags) & static_cast<std::uint8_t>(flag)) != 0;
}

class mediaBylineWidget final : public ui::Container {
public:
    explicit mediaBylineWidget(MediaLinkHandler& links);
    void set_item(const MusicItem& item, SubtitleFlags flags = SubtitleFlags::Artist);
    void set_author(const MusicTextRun& author);

private:
    MediaLinkHandler& m_links;
};
