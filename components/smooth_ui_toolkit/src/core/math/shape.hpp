/**
 * @file shape.hpp
 * @author Forairaaaaa
 * @brief
 * @version 0.1
 * @date 2025-08-16
 *
 * @copyright Copyright (c) 2025
 *
 */
#pragma once
#include "vector.hpp"

namespace smooth_ui_toolkit {

namespace shape {

enum class Anchor {
    TopLeft,
    TopCenter,
    TopRight,
    CenterLeft,
    Center,
    CenterRight,
    BottomLeft,
    BottomCenter,
    BottomRight
};

/**
 * @brief Get anchor offset relative to top_left
 */
template <typename T>
Vector2Base<T> get_anchor_offset(const Vector4Base<T>& rect, Anchor anchor)
{
    Vector2Base<T> offset{0, 0};

    // X offset
    if (anchor == Anchor::TopCenter || anchor == Anchor::Center || anchor == Anchor::BottomCenter) {
        offset.x = rect.width / 2;
    } else if (anchor == Anchor::TopRight || anchor == Anchor::CenterRight || anchor == Anchor::BottomRight) {
        offset.x = rect.width;
    }

    // Y offset
    if (anchor == Anchor::CenterLeft || anchor == Anchor::Center || anchor == Anchor::CenterRight) {
        offset.y = rect.height / 2;
    } else if (anchor == Anchor::BottomLeft || anchor == Anchor::BottomCenter || anchor == Anchor::BottomRight) {
        offset.y = rect.height;
    }

    return offset;
}

/**
 * @brief Convert anchor point of a rectangle
 *
 * @tparam T
 * @param rect
 * @param from
 * @param to
 * @return Vector4Base<T>
 */
template <typename T>
Vector4Base<T> convert_anchor(const Vector4Base<T>& rect, Anchor from, Anchor to)
{
    Vector4Base<T> result = rect;

    auto from_offset = get_anchor_offset(rect, from);
    auto to_offset = get_anchor_offset(rect, to);

    result.pos_x += from_offset.x - to_offset.x;
    result.pos_y += from_offset.y - to_offset.y;

    return result;
}

/**
 * @brief Scale a rectangle by a scale factor with specified anchor point
 *
 * @tparam T
 * @param rect
 * @param anchor anchor point of the scaling
 * @param scaleFactor
 * @return Vector4Base<T>
 */
template <typename T>
Vector4Base<T> scale(const Vector4Base<T>& rect, const Anchor& anchor, const Vector2Base<T>& scaleFactor)
{
    // Absolute position of the anchor in the original rectangle
    auto anchor_offset = get_anchor_offset(rect, anchor);
    Vector2Base<T> anchor_pos{rect.pos_x + anchor_offset.x, rect.pos_y + anchor_offset.y};

    // Create the scaled rectangle
    Vector4Base<T> scaled_rect = rect;
    scaled_rect.width *= scaleFactor.x;
    scaled_rect.height *= scaleFactor.y;

    // Move the scaled rectangle so that the anchor stays where it was
    auto scaled_anchor_offset = get_anchor_offset(scaled_rect, anchor);
    scaled_rect.pos_x = anchor_pos.x - scaled_anchor_offset.x;
    scaled_rect.pos_y = anchor_pos.y - scaled_anchor_offset.y;

    return scaled_rect;
}

} // namespace shape
} // namespace smooth_ui_toolkit
