#include "media-actions.hpp"
#include "app.hpp"
#include "../utils/media.hpp"

#include <utility>

using namespace utils::media;

bool MediaActions::supports(const MusicEndpoint& endpoint) const {
    return !endpoint.browse_id.empty() && (is_playlist_destination(endpoint) || is_channel(endpoint));
}

void MediaActions::open(const MusicItem& item) {
    const auto& endpoint = item.endpoint;
    if (endpoint.browse_id.empty()) return;

    if (is_playlist_destination(endpoint)) {
        m_app.open_playlist(item);
    } else if (is_channel(endpoint)) {
        m_app.m_history.visit({"channel", endpoint.browse_id, endpoint.params});
        m_app.show_page();
    }
}

bool MediaActions::open_media_menu(const MusicItem& item, MediaMenuContext context, ImVec2 position) {
    auto items = m_app.media_menu(item, context);
    if (items.empty()) return false;

    m_app.m_context_menu->set_items(std::move(items));
    m_app.m_context_menu->open_at(position, context.active_track);
    return true;
}
