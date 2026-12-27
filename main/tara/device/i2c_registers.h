// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// A chip on the I2C bus whose registers have one byte. A disturbed transfer is only logged, the callers can live with it.
#pragma once
#include <cstdint>
#include <driver/i2c_master.h>
#include <esp_log.h>

class I2cRegisters {
public:
    I2cRegisters(i2c_master_bus_handle_t bus, uint8_t address) : address_(address)
    {
        const i2c_device_config_t config = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = address, .scl_speed_hz = 400000, .scl_wait_us = 0, .flags = {}};
        ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &config, &chip_));
    }
    I2cRegisters(const I2cRegisters&)            = delete;
    I2cRegisters& operator=(const I2cRegisters&) = delete;

    esp_err_t read(uint8_t reg, uint8_t* data, size_t count) const
    {
        return i2c_master_transmit_receive(chip_, &reg, 1, data, count, TIMEOUT_MS);
    }

    bool write(uint8_t reg, uint8_t value) const
    {
        const uint8_t message[] = {reg, value};
        return logged(i2c_master_transmit(chip_, message, sizeof(message), TIMEOUT_MS), reg);
    }

    // Changes only the bits in mask. Nothing is written if the register cannot be read.
    bool change(uint8_t reg, uint8_t mask, uint8_t bits) const
    {
        uint8_t old = 0;
        if (!logged(read(reg, &old, 1), reg)) return false;
        const uint8_t value = (old & ~mask) | (bits & mask);
        return value == old || write(reg, value);
    }

private:
    static constexpr int TIMEOUT_MS = 100;
    const uint8_t address_;
    i2c_master_dev_handle_t chip_ = nullptr;

    bool logged(esp_err_t err, uint8_t reg) const
    {
        if (err != ESP_OK) ESP_LOGW("I2C", "Chip 0x%02X, register 0x%02X: %s", address_, reg, esp_err_to_name(err));
        return err == ESP_OK;
    }
};
