// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "pbkdf2.h"
#include <bit>
#include <cstring>
#include <string>

#pragma GCC optimize("O3")  // the rest of the firmware is compiled for size

using State = std::array<uint32_t, 8>;
using Block = std::array<uint32_t, 16>;

static constexpr State START = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

static constexpr uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
    0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
    0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
    0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static void compress(State& state, Block w)
{
    State s = state;
    for (int i = 0; i < 64; i++) {
        if (i >= 16) {
            const uint32_t a = w[(i + 1) & 15], b = w[(i + 14) & 15];
            w[i & 15] += (std::rotr(a, 7) ^ std::rotr(a, 18) ^ a >> 3) + w[(i + 9) & 15] +
                         (std::rotr(b, 17) ^ std::rotr(b, 19) ^ b >> 10);
        }
        const uint32_t t1 = s[7] + (std::rotr(s[4], 6) ^ std::rotr(s[4], 11) ^ std::rotr(s[4], 25)) +
                            ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i & 15];
        const uint32_t t2 = (std::rotr(s[0], 2) ^ std::rotr(s[0], 13) ^ std::rotr(s[0], 22)) +
                            ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        s = {t1 + t2, s[0], s[1], s[2], s[3] + t1, s[4], s[5], s[6]};
    }
    for (int i = 0; i < 8; i++) state[i] += s[i];
}

static Block loadBlock(const uint8_t* bytes)
{
    Block w;
    for (int i = 0; i < 16; i++, bytes += 4) {
        w[i] = uint32_t{bytes[0]} << 24 | uint32_t{bytes[1]} << 16 | uint32_t{bytes[2]} << 8 | bytes[3];
    }
    return w;
}

// Processes the rest of a message that was preceded by done bytes (a multiple of 64)
static State finish(State state, std::string_view data, size_t done = 0)
{
    const uint64_t bits = (uint64_t{done} + data.size()) * 8;
    for (; data.size() >= 64; data.remove_prefix(64)) compress(state, loadBlock(reinterpret_cast<const uint8_t*>(data.data())));
    uint8_t last[128] = {};
    memcpy(last, data.data(), data.size());
    last[data.size()]  = 0x80;
    const size_t total = data.size() < 56 ? 64 : 128;
    for (int i = 0; i < 8; i++) last[total - 1 - i] = bits >> (8 * i);
    for (size_t at = 0; at < total; at += 64) compress(state, loadBlock(last + at));
    return state;
}

static Digest toBytes(const State& state)
{
    Digest out;
    for (int i = 0; i < 32; i++) out[i] = state[i / 4] >> (24 - i % 4 * 8);
    return out;
}

Digest sha256(std::string_view data)
{
    return toBytes(finish(START, data));
}

// Appends a hash to the first 64 bytes (already included in state), that is always exactly one block
static State extend(State state, const State& hash)
{
    Block w = {};
    for (int i = 0; i < 8; i++) w[i] = hash[i];
    w[8]  = 0x80000000;
    w[15] = (64 + 32) * 8;
    compress(state, w);
    return state;
}

Digest pbkdf2(std::string_view phrase, std::string_view salt, uint32_t rounds, void (*pause)())
{
    uint8_t key[64] = {};
    if (phrase.size() > sizeof(key)) {
        const Digest hashed = sha256(phrase);
        memcpy(key, hashed.data(), hashed.size());
    } else {
        memcpy(key, phrase.data(), phrase.size());
    }
    // HMAC always begins with the same two blocks, computing them once is enough
    State inner = START, outer = START;
    for (uint8_t& b : key) b ^= 0x36;
    compress(inner, loadBlock(key));
    for (uint8_t& b : key) b ^= 0x36 ^ 0x5c;
    compress(outer, loadBlock(key));

    std::string first(salt);
    first.append("\0\0\0\1", 4);  // 32 bytes are exactly one output block
    State u      = extend(outer, finish(inner, first, 64));
    State result = u;
    for (uint32_t i = 1; i < rounds; i++) {
        u = extend(outer, extend(inner, u));
        for (int j = 0; j < 8; j++) result[j] ^= u[j];
        if (pause && i % 2048 == 0) pause();
    }
    return toBytes(result);
}
