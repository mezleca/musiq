#pragma once

#include "../youtube/schema/common.hpp"
#include <functional>
#include <string_view>

struct QueueEntry {
    std::uint64_t id;
    MusicItem media;
    std::string playlist_source;
    bool visited = false;
};

enum class LoopMode {
    None,
    Once,
    Track,
    Playlist
};

enum class RandomSelectionMethod {
    TrueRandom,
    NeverRepeat
};

class PlaybackQueue {
public:
    void on_change(std::function<void()> callback);
    // replaying an unchanged named playlist preserves the selected occurrence
    void replace(std::vector<MusicItem> tracks, std::size_t start = 0, std::string source = {}, bool from_playlist = false);
    void play_next(MusicItem track);
    void append(MusicItem track, bool preserve_source = false);
    // continuation pages retain the source associated with the current queue
    void extend(std::vector<MusicItem> tracks, std::string_view playlist_source = {});
    bool remove(std::uint64_t id);
    void select(std::uint64_t id);
    bool advance();
    // returns the occurrence advance() will select without changing playback or history
    const QueueEntry* next() const;
    bool can_advance() const;
    void previous();
    bool can_go_previous() const;
    void set_random(bool enabled);
    void set_random_selection_method(RandomSelectionMethod method);
    void set_repeat(bool enabled);
    void set_loop(LoopMode mode);
    bool take_repeat();

    bool random() const {
        return m_random;
    }

    bool repeat() const {
        return m_loop != LoopMode::None;
    }

    LoopMode loop() const {
        return m_loop;
    }

    const QueueEntry* current() const;
    bool current_from(std::string_view source) const;
    // source identity alone does not prove that a refreshed playlist still matches the queue
    bool matches(const std::vector<MusicItem>& tracks, std::string_view source) const;
    bool matches_prefix(const std::vector<MusicItem>& tracks, std::string_view source) const;

    std::size_t position() const {
        return m_position;
    }

    const std::vector<QueueEntry>& entries() const {
        return m_entries;
    }

    const std::string& source() const {
        return m_source;
    }

private:
    void move_to(std::size_t position, bool new_round = false);
    void reset_visits();
    void changed();
    std::optional<std::size_t> choose_next() const;

    std::vector<QueueEntry> m_entries;
    std::vector<std::uint64_t> m_previous_tracks;
    std::function<void()> m_on_change;

    std::string m_source;
    std::size_t m_position = 0;
    std::optional<std::size_t> m_next_position;
    std::uint64_t m_play_next_id = 0;
    std::uint64_t m_next_id = 1;
    bool m_random = false;
    RandomSelectionMethod m_random_selection_method = RandomSelectionMethod::TrueRandom;
    LoopMode m_loop = LoopMode::None;
};
