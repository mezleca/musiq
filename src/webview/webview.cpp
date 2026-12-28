#include "webview.hpp"
#include <utility>

WebView::WebView(std::string_view title) {
    m_window.set_title(std::string(title)).ensure_ok();
    m_window.set_size(480, 720, WEBVIEW_HINT_NONE).ensure_ok();
}

void WebView::run(std::string_view url, std::function<void()> poll) {
    m_window.navigate(std::string(url)).ensure_ok();

    std::stop_source polling;
    m_poll_stop = polling.get_token();
    m_poll = std::move(poll);
    start_poll();
    auto result = m_window.run();
    polling.request_stop();
    stop_poll();
    m_poll = {};

    result.ensure_ok();
}

void WebView::close() {
    m_window.terminate();
}

void WebView::cookies(std::string_view url, std::function<void(std::string)> callback) {
    read_cookies(std::string(url), [stop = m_poll_stop, callback = std::move(callback)](std::string cookies) {
        // closing the login window invalidates callbacks that captured its stack state
        if (stop.stop_possible() && !stop.stop_requested()) {
            callback(std::move(cookies));
        }
    });
}
