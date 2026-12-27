// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "playback.h"

bool Playback::add(Block block)
{
    std::unique_lock lock(mutex_);
    const unsigned round = round_;
    changed_.wait(lock, [&] { return round != round_ || blocks_.size() < max_; });
    if (round != round_) return false;
    blocks_.push_back(std::move(block));
    changed_.notify_all();
    return true;
}

void Playback::addNow(Block block)
{
    std::lock_guard lock(mutex_);
    blocks_.push_back(std::move(block));
    changed_.notify_all();
}

void Playback::clear()
{
    std::unique_lock lock(mutex_);
    round_++;
    changed_.notify_all();
    if (blocks_.empty()) return;  // nothing to report, or played() does it
    blocks_.clear();
    reportIfSilent(lock);
}

bool Playback::silent() const
{
    std::lock_guard lock(mutex_);
    return blocks_.empty() && !playing_;
}

Playback::Block Playback::next()
{
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [this] { return !blocks_.empty(); });
    Block block = std::move(blocks_.front());
    blocks_.pop_front();
    playing_      = true;
    playingRound_ = round_;
    changed_.notify_all();
    return block;
}

void Playback::played()
{
    std::unique_lock lock(mutex_);
    playing_ = false;
    reportIfSilent(lock);
}

bool Playback::cancelled() const
{
    std::lock_guard lock(mutex_);
    return playingRound_ != round_;
}

void Playback::reportIfSilent(std::unique_lock<std::mutex>& lock)
{
    if (!blocks_.empty() || playing_) return;
    lock.unlock();  // the callback may ask silent()
    if (onSilent_) onSilent_();
}
