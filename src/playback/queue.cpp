#include "queue.hpp"
#include "../utils/random.hpp"

#include <algorithm>
#include <utility>

void PlaybackQueue::on_change(std::function<void()> callback) {
    m_on_change = std::move(callback);
}

void PlaybackQueue::changed() {
    m_next_position = choose_next();
    if (m_on_change) {
        m_on_change();
    }
}

void PlaybackQueue::replace(std::vector<MusicItem> tracks, std::size_t start, std::string source, bool from_playlist) {
    if (matches(tracks, source)) return;

    m_source = std::move(source);
    m_play_next_id = 0;

    m_previous_tracks.clear();
    m_entries.clear();
    m_entries.reserve(tracks.size());

    for (auto& track : tracks) {
        m_entries.push_back({m_next_id++, std::move(track), from_playlist ? m_source : std::string{}});
    }

    m_position = m_entries.empty() ? 0 : std::min(start, m_entries.size() - 1);
    changed();
}

void PlaybackQueue::append(MusicItem track, bool preserve_source) {
    if (!preserve_source) m_source.clear();
    m_entries.push_back({m_next_id++, std::move(track)});
    changed();
}

void PlaybackQueue::play_next(MusicItem track) {
    m_source.clear();
    const auto position = m_entries.empty() ? 0 : m_position + 1;
    m_play_next_id = m_next_id++;
    m_entries.insert(m_entries.begin() + static_cast<std::ptrdiff_t>(position), {m_play_next_id, std::move(track)});
    changed();
}

void PlaybackQueue::extend(std::vector<MusicItem> tracks, std::string_view playlist_source) {
    if (tracks.empty()) {
        return;
    }

    for (auto& track : tracks) {
        m_entries.push_back({m_next_id++, std::move(track), std::string(playlist_source)});
    }

    changed();
}

const QueueEntry* PlaybackQueue::current() const {
    return m_entries.empty() ? nullptr : &m_entries[m_position];
}

bool PlaybackQueue::current_from(std::string_view source) const {
    const auto* entry = current();
    return entry && !source.empty() && entry->playlist_source == source;
}

bool PlaybackQueue::matches(const std::vector<MusicItem>& tracks, std::string_view source) const {
    return tracks.size() == m_entries.size() && matches_prefix(tracks, source);
}

bool PlaybackQueue::matches_prefix(const std::vector<MusicItem>& tracks, std::string_view source) const {
    return !source.empty() && m_source == source && tracks.size() <= m_entries.size() &&
           std::equal(tracks.begin(), tracks.end(), m_entries.begin(), [](const MusicItem& track, const QueueEntry& entry) {
               return track.endpoint.video_id == entry.media.endpoint.video_id &&
                      track.playlist_set_video_id == entry.media.playlist_set_video_id;
           });
}

void PlaybackQueue::select(std::uint64_t id) {
    const auto entry = std::ranges::find(m_entries, id, &QueueEntry::id);
    if (entry == m_entries.end()) return;

    const auto position = static_cast<std::size_t>(entry - m_entries.begin());
    if (position == m_position) return;

    move_to(position);
}

void PlaybackQueue::move_to(std::size_t position, bool new_round) {
    if (position != m_position) {
        m_play_next_id = 0;
        m_previous_tracks.push_back(m_entries[m_position].id);
        if (new_round) {
            reset_visits();
        } else {
            m_entries[m_position].visited = true;
        }
    }

    m_position = position;
    changed();
}

bool PlaybackQueue::remove(std::uint64_t id) {
    const auto entry = std::ranges::find(m_entries, id, &QueueEntry::id);
    if (entry == m_entries.end()) return false;

    const auto removed_position = static_cast<std::size_t>(entry - m_entries.begin());
    if (id == m_play_next_id || removed_position == m_position) m_play_next_id = 0;
    m_source.clear();
    m_entries.erase(entry);

    if (removed_position < m_position) {
        --m_position;
    } else if (m_position == m_entries.size() && !m_entries.empty()) {
        m_position = m_entries.size() - 1;
    }

    // removing a visited entry can make two visits to the same row consecutive
    if (std::erase(m_previous_tracks, id) != 0) {
        const auto duplicates = std::ranges::unique(m_previous_tracks);
        m_previous_tracks.erase(duplicates.begin(), duplicates.end());
    }

    if (!m_previous_tracks.empty() && m_previous_tracks.back() == current()->id) {
        m_previous_tracks.pop_back();
    }

    changed();
    return true;
}

bool PlaybackQueue::advance() {
    if (!m_next_position) return false;

    const bool new_round = m_random && m_random_selection_method == RandomSelectionMethod::NeverRepeat &&
                           m_entries[*m_next_position].visited && m_loop == LoopMode::Playlist;
    move_to(*m_next_position, new_round);
    return true;
}

const QueueEntry* PlaybackQueue::next() const {
    return m_next_position ? &m_entries[*m_next_position] : nullptr;
}

std::optional<std::size_t> PlaybackQueue::choose_next() const {
    const auto count = m_entries.size();
    if (m_play_next_id && m_position + 1 < count && m_entries[m_position + 1].id == m_play_next_id) {
        return m_position + 1;
    }

    if (!m_random || count < 2) {
        if (m_position + 1 < count) return m_position + 1;
        if (count && m_loop == LoopMode::Playlist) return 0;
        return std::nullopt;
    }

    const bool never_repeat = m_random_selection_method == RandomSelectionMethod::NeverRepeat;
    if (never_repeat) {
        const auto eligible = [this](const QueueEntry& entry) { return !entry.visited && &entry != current(); };
        const auto remaining = std::ranges::count_if(m_entries, eligible);
        if (remaining > 0) {
            auto index = utils::random::random_index(static_cast<std::size_t>(remaining));
            for (std::size_t position = 0; position < count; ++position) {
                if (eligible(m_entries[position]) && index-- == 0) {
                    return position;
                }
            }
        }

        if (m_loop != LoopMode::Playlist) return std::nullopt;
    }

    // draw directly from the queue, skipping the current position
    const auto index = utils::random::random_index(count - 1);
    return index < m_position ? index : index + 1;
}

bool PlaybackQueue::can_advance() const {
    return m_next_position.has_value();
}

void PlaybackQueue::previous() {
    if (!can_go_previous()) return;

    const auto entry = std::ranges::find(m_entries, m_previous_tracks.back(), &QueueEntry::id);
    m_previous_tracks.pop_back();
    m_entries[m_position].visited = true;
    m_play_next_id = 0;
    m_position = static_cast<std::size_t>(entry - m_entries.begin());
    changed();
}

bool PlaybackQueue::can_go_previous() const {
    return !m_previous_tracks.empty();
}

void PlaybackQueue::set_random(bool enabled) {
    if (m_random == enabled) {
        return;
    }
    m_random = enabled;
    changed();
}

void PlaybackQueue::set_random_selection_method(RandomSelectionMethod method) {
    if (m_random_selection_method == method) return;

    m_random_selection_method = method;
    if (method == RandomSelectionMethod::NeverRepeat) {
        reset_visits();
    }

    changed();
}

void PlaybackQueue::reset_visits() {
    for (auto& entry : m_entries) {
        entry.visited = false;
    }
}

void PlaybackQueue::set_repeat(bool enabled) {
    set_loop(enabled ? LoopMode::Once : LoopMode::None);
}

void PlaybackQueue::set_loop(LoopMode mode) {
    if (m_loop == mode) {
        return;
    }

    m_loop = mode;
    changed();
}

bool PlaybackQueue::take_repeat() {
    if (!current()) return false;
    if (m_loop == LoopMode::Once) {
        set_loop(LoopMode::None);
        return true;
    }
    return m_loop == LoopMode::Track || (m_loop == LoopMode::Playlist && m_entries.size() == 1);
}
