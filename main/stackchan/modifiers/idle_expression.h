/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "../modifiable.h"
#include "../utils/random.h"
#include <smooth_ui_toolkit.hpp>
#include <ai/faces.h>
#include <hal/hal.h>
#include <cstdint>
#include <functional>

namespace stackchan {

/**
 * @brief Keeps the face alive while waiting: looks around and shows a face from the table for a moment every now and then
 *
 */
class IdleExpressionModifier : public Modifier {
public:
    using ShowFace = std::function<void(const Face&)>;

    IdleExpressionModifier(ShowFace show, uint32_t interval_min = 1500, uint32_t interval_max = 4500)
        : _show(std::move(show)), _interval_min(interval_min), _interval_max(interval_max)
    {
        _next_tick = GetHAL().millis() + 500;
    }

    void _update(Modifiable& stackchan) override
    {
        if (!stackchan.hasAvatar() || stackchan.avatar().isModifyLocked()) {
            return;
        }

        uint32_t now = GetHAL().millis();
        if (now < _next_tick) {
            return;
        }

        // Somebody else has changed the face: the head is being petted. That reaction puts the old face back itself.
        if (stackchan.avatar().getEmotion() != _shown->emotion && _foreign < 10) {
            _foreign++;
            _next_tick = now + 1000;
            return;
        }
        _foreign = 0;

        uint32_t delay = Random::getInstance().getInt(_interval_min, _interval_max);
        if (_shown != &faces().front()) {
            show(faces().front());
        } else if (Random::getInstance().getInt(0, 99) < 45) {
            show(random_face());
            delay = _shown->idleMs;
        } else {
            look_around(stackchan.avatar());
        }
        _next_tick = now + delay;
    }

private:
    void show(const Face& face)
    {
        _shown = &face;
        _show(face);
    }

    // Weighted, and never the same face twice in a row
    const Face& random_face()
    {
        int sum = 0;
        for (const Face& face : faces()) {
            if (&face != _last) sum += face.idleWeight;
        }
        int pick = Random::getInstance().getInt(1, sum);
        for (const Face& face : faces()) {
            if (&face == _last || face.idleWeight == 0) continue;
            pick -= face.idleWeight;
            if (pick <= 0) {
                _last = &face;
                return face;
            }
        }
        return faces().front();
    }

    void look_around(avatar::Avatar& avatar)
    {
        auto& random = Random::getInstance();
        // Mostly small movements, sometimes far to the side
        const int range = random.getInt(0, 3) == 0 ? 90 : 35;
        const int x     = random.getInt(-range, range);
        const int y     = random.getInt(-range / 2, range / 2);
        avatar.leftEye().setPosition({x, y});
        avatar.rightEye().setPosition({x, y});
        avatar.mouth().setPosition({x / 4, random.getInt(0, 10)});

        // 0 to 3600, sometimes a crooked mouth
        const int rotation = random.getInt(0, 3) == 0 ? random.getInt(-40, 40) : 0;
        avatar.mouth().setRotation(rotation < 0 ? 3600 + rotation : rotation);
    }

    ShowFace _show;
    const Face* _shown = &faces().front();
    const Face* _last  = nullptr;
    int _foreign       = 0;
    uint32_t _interval_min;
    uint32_t _interval_max;
    uint32_t _next_tick = 0;
};

}  // namespace stackchan
