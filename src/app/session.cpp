#include "app.hpp"
#include "../utils/log.hpp"
#include "login.hpp"
#include "overlays/channel-page.hpp"

#include <exception>
#include <utility>

void MusiqApp::sign_in() {
    auto token = open_login(m_surface);
    if (token.empty()) {
        m_profile->set_busy(false);
        return;
    }

    authenticate(std::move(token));
}

void MusiqApp::log_out() {
    clear_session();
    LOG_INFO("[login] logged out");
}

void MusiqApp::authenticate(std::string token, std::string identity) {
    try {
        const auto completion = [this](SessionAction action, YoutubeResult<void> result) {
            session_changed(action, std::move(result));
        };
        if (token.empty()) {
            m_session.select_channel(std::move(identity), completion);
        } else {
            m_session.authenticate(std::move(token), completion);
        }

        m_channel_picker->close_popup();
        m_profile->set_busy(true);
        m_loading->show("Signing in...");
        LOG_INFO("[login] starting authentication");
    } catch (const std::exception& error) {
        LOG_ERROR("[login] could not start authentication: {}", error.what());
        m_profile->set_busy(false);
    }
}

void MusiqApp::choose_channel() {
    if (m_channel_picker->visible()) {
        m_channel_picker->close_popup();
        return;
    }

    m_channel_picker->show(m_session.youtube().identities());
    if (m_session.state() == SessionState::LoadingChannels) return;
    m_session.load_channels([this](SessionAction action, YoutubeResult<void> result) {
        session_changed(action, std::move(result));
    });
}

void MusiqApp::clear_session() {
    m_session.logout();
    m_loading->set_visible(false);
    m_channel_picker->close_popup();
    m_channel_picker->set_visible(false);
    update_profile();
}

void MusiqApp::cancel_channel_selection() {
    if (m_session.youtube().user()) return;
    clear_session();
    LOG_INFO("[login] channel selection cancelled");
}

void MusiqApp::update_session() {
    if (m_channel_picker->take_dismissed() && !m_session.running()) cancel_channel_selection();
}

void MusiqApp::session_changed(SessionAction action, YoutubeResult<void> session) {
    m_loading->set_visible(false);
    m_profile->set_busy(false);

    if (!session) {
        const auto& error = session.error();
        LOG_WARN("[login] session request failed: {} (status={})", error.message, error.status);

        if (action == SessionAction::Refresh) {
            // only a rejection of the current session clears it, a failed channel switch leaves it selected
            if (error.status == 401 || error.status == 403 || error.kind == YoutubeErrorKind::Authentication) {
                clear_session();
            }
            return;
        }

        if (action == SessionAction::Channels) {
            if (m_channel_picker->visible()) m_channel_picker->refresh(m_session.youtube().identities(), true);
            return;
        }

        if (!m_session.youtube().identities().empty()) {
            m_channel_picker->show(m_session.youtube().identities(), true);
        } else if (!m_session.youtube().user()) {
            if (error.kind == YoutubeErrorKind::Authentication) {
                clear_session();
            } else {
                navigate("home");
            }
        }

        return;
    }

    if (action == SessionAction::Channels) {
        if (m_channel_picker->visible()) m_channel_picker->refresh(m_session.youtube().identities());
        return;
    }

    if (!m_session.youtube().user()) {
        m_channel_picker->show(m_session.youtube().identities());
        return;
    }

    if (action == SessionAction::Refresh) {
        // metadata refresh must not invalidate the home request already using the restored credentials
        m_playback.set_session(m_session.youtube());
        refresh_profile();
        if (auto* channel = dynamic_cast<ChannelPage*>(m_current_page)) channel->load(m_catalog, false);
    } else {
        update_profile();
    }

    LOG_INFO("[login] session ready");

    if (m_current_page == m_home && !m_catalog.home_state().page && !m_catalog.home_state().loading) {
        show_page();
    }
}

void MusiqApp::update_profile() {
    m_playlist_writes.clear();

    m_media_actions.reload_track_likes();

    m_context_menu->close();

    if (!m_playlist_to_open.empty()) {
        m_playlist_to_open.clear();
        m_playlist_editor->finish();
    }

    for (auto& [id, item] : m_playlist_items) {
        if (item.deletion == ItemActionState::Pending) {
            item.deletion = ItemActionState::Idle;
            m_playlist_editor->finish();
        }

        item.track_actions.clear();

        if (item.view) {
            item.view->invalidate();
        }
    }

    m_playback.set_session(m_session.youtube());
    m_catalog.set_session(m_session.youtube());
    m_sidebar->set_playlists({});

    show_page();
    refresh_profile();
}

void MusiqApp::refresh_profile() {
    const auto& user = m_session.youtube().user();
    m_settings_page->set_authenticated(user.has_value());
    m_profile->set_user(user);
}
