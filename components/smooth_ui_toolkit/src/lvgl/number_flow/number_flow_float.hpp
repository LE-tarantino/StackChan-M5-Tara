/**
 * @file number_flow_float.hpp
 * @author Forairaaaaa
 * @brief
 * @version 0.1
 * @date 2025-07-26
 *
 * @copyright Copyright (c) 2025
 *
 */
// Refs: https://number-flow.barvian.me
#pragma once
#include "../lvgl_cpp/obj.hpp"
#include "number_flow.hpp"
#include <lvgl.h>
#include <memory>
#include <cmath>
#include <string>
#include <string_view>

namespace smooth_ui_toolkit {
namespace lvgl_cpp {

class NumberFlowFloat : public Widget<lv_obj_create> {
public:
    using Widget::Widget;

    // no copy constructor and copy assignment operator
    NumberFlowFloat(const NumberFlowFloat&) = delete;
    NumberFlowFloat& operator=(const NumberFlowFloat&) = delete;

    // Spring will feels more natural
    AnimationType animationType = AnimationType::Spring;
    bool transparentBg = true;
    bool showPositiveSign = false;
    int decimalPlaces = 2; // decimal places

    void init()
    {
        // Mask basic
        setPadding(0, 0, 0, 0);
        removeFlag(LV_OBJ_FLAG_SCROLLABLE);
        if (transparentBg) {
            setOutlineWidth(0);
            setBorderWidth(0);
            setBgOpa(LV_OPA_TRANSP);
        }

        // Font height and width
        _font_height = lv_font_get_line_height(getTextFont());
        _font_width = lv_font_get_glyph_width(getTextFont(), '0', '0');

        setSize(LV_SIZE_CONTENT, _font_height);

        // Create integer part
        if (!_integer_flow) {
            _integer_flow = std::make_unique<NumberFlow>(this->raw_ptr());
            _integer_flow->animationType = animationType;
            _integer_flow->transparentBg = true;
            _integer_flow->showPositiveSign = showPositiveSign;
            // Set prefix and suffix first, then call init
            _integer_flow->setPrefix(_prefix);
            _integer_flow->setSuffix("."); // the suffix of the integer part is the decimal point
            _integer_flow->init();
        }

        // Create decimal part
        if (!_decimal_flow) {
            _decimal_flow = std::make_unique<NumberFlow>(this->raw_ptr());
            _decimal_flow->animationType = animationType;
            _decimal_flow->transparentBg = true;
            _decimal_flow->showPositiveSign = false;  // no sign in the fractional part
            _decimal_flow->minDigits = decimalPlaces; // minimum number of digits, for the leading zeros
            // Set the suffix first, then call init
            _decimal_flow->setSuffix(_suffix);
            _decimal_flow->init();
        }

        // Set the initial value
        if (_current_value != 0.0f || !_is_initialized) {
            setValue(_current_value);
            _is_initialized = true;
        }
    }

    void update()
    {
        if (!_integer_flow || !_decimal_flow) {
            init();
            return;
        }

        _integer_flow->update();
        _decimal_flow->update();

        updateLayout();
    }

    float value() const
    {
        return _current_value;
    }

    void setValue(float targetValue)
    {
        _current_value = targetValue;

        if (!_integer_flow || !_decimal_flow) {
            init();
            return;
        }

        // Split into integer and fractional part
        int integer_part = static_cast<int>(targetValue);
        float decimal_part = std::abs(targetValue - integer_part);

        // Fractional part as an integer
        int decimal_multiplier = static_cast<int>(std::pow(10, decimalPlaces));
        int decimal_int = static_cast<int>(std::round(decimal_part * decimal_multiplier));

        // Handle the carry
        if (decimal_int >= decimal_multiplier) {
            integer_part += (targetValue >= 0) ? 1 : -1;
            decimal_int = 0;
        }

        _integer_flow->setValue(integer_part);
        _decimal_flow->setValue(decimal_int);

        updateLayout();
    }

    void setPrefix(std::string_view newPrefix)
    {
        _prefix = newPrefix;
        if (_integer_flow) {
            _integer_flow->setPrefix(_prefix);
        }
    }

    void setSuffix(std::string_view newSuffix)
    {
        _suffix = newSuffix;
        if (_decimal_flow) {
            _decimal_flow->setSuffix(_suffix);
        }
    }

    void setDecimalPlaces(int places)
    {
        decimalPlaces = places;
        if (_decimal_flow) {
            _decimal_flow->minDigits = decimalPlaces;
        }
    }

    // Set the color of the prefix
    void setPrefixColor(lv_color_t color)
    {
        if (_integer_flow) {
            _integer_flow->setPrefixColor(color);
        }
    }

    // Set the color of the suffix
    void setSuffixColor(lv_color_t color)
    {
        if (_decimal_flow) {
            _decimal_flow->setSuffixColor(color);
        }
    }

    // Set the color of the digits
    void setDigitColor(lv_color_t color)
    {
        if (_integer_flow) {
            _integer_flow->setDigitColor(color);
        }
        if (_decimal_flow) {
            _decimal_flow->setDigitColor(color);
        }
    }

    int getTotalWidth()
    {
        if (!_integer_flow || !_decimal_flow)
            return 0;

        int integer_width = _integer_flow->getTotalWidth();
        int decimal_width = _decimal_flow->getTotalWidth();
        return integer_width + decimal_width;
    }

protected:
    float _current_value = 0.0f;
    int32_t _font_height = 0;
    int32_t _font_width = 0;
    bool _is_initialized = false;
    std::string _prefix = "";
    std::string _suffix = "";

    std::unique_ptr<NumberFlow> _integer_flow;
    std::unique_ptr<NumberFlow> _decimal_flow;

    void updateLayout()
    {
        if (!_integer_flow || !_decimal_flow) {
            return;
        }

        // Position of the integer part
        _integer_flow->setPos(0, 0);

        // Position of the fractional part (right behind the integer part)
        int integer_width = _integer_flow->getTotalWidth();
        _decimal_flow->setPos(integer_width, 0);
    }
};

} // namespace lvgl_cpp
} // namespace smooth_ui_toolkit