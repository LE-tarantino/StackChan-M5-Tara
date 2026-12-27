// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Reads the body of a request to one of the device's own web servers
#pragma once
#include <esp_http_server.h>
#include <string>

// false = aborted or too slow. body already has the expected length. A peer that stops sending must not hold the only
// task of the server.
inline bool receiveBody(httpd_req_t* req, std::string& body)
{
    static constexpr int MAX_WAITS = 3;
    int waits                      = 0;
    for (size_t got = 0; got < body.size();) {
        const int n = httpd_req_recv(req, body.data() + got, body.size() - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++waits < MAX_WAITS) continue;
        if (n <= 0) return false;
        got += n;
    }
    return true;
}
