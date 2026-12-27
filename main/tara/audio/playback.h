// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// What is still to be played: the voice and the sounds, in blocks with a volume each. It does not know the hardware.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string_view>
#include <vector>

class Playback {
public:
    struct Block {
        std::vector<int16_t> pcm;
        int volume = -1;         // in percent, -1 = volume of the voice
        std::string_view file;  // a sound in Ogg Opus instead of pcm
    };

    // onSilent: everything has been played or discarded. It is called once each time, in the task that caused it.
    Playback(size_t maxBlocks, std::function<void()> onSilent) : max_(maxBlocks), onSilent_(std::move(onSilent)) {}

    // Waits while there is enough in stock. false: discarded, because clear() came in the meantime
    bool add(Block block);
    // Does not wait, for sounds
    void addNow(Block block);
    void clear();
    bool silent() const;

    // For the task that plays: waits for a block, played() reports it as done
    Block next();
    void played();
    // clear() came since next(), the rest of a longer block is not wanted any more
    bool cancelled() const;

private:
    const size_t max_;
    const std::function<void()> onSilent_;
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Block> blocks_;
    unsigned round_        = 0;      // rises with every clear()
    unsigned playingRound_ = 0;
    bool playing_          = false;  // next() handed out a block that is not played yet

    void reportIfSilent(std::unique_lock<std::mutex>& lock);
};
