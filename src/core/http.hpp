// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - the little of HTTP the built-in web control needs: parsing a
// request and deciding who may talk to us.
#pragma once
#include <map>
#include <string>
#include <string_view>

namespace ft8 {

struct HttpRequest {
    std::string method, path, body;
    std::map<std::string, std::string> headers;   // names in lower case
};

enum class HttpParse { Incomplete, Ok, Bad };

constexpr size_t kHttpMaxHeader = 8192;
constexpr size_t kHttpMaxBody = 4096;

// One request from the start of 'in'. The query string is dropped from the path.
HttpParse parseHttpRequest(std::string_view in, HttpRequest& out);

// Loopback, private, link-local or carrier-grade NAT (Tailscale) address.
bool isLocalAddress(std::string_view ip);

// The Host header names us the way a local user would: an address, "localhost",
// a plain name, or one under .local / .lan / .ts.net. Anything else may be a
// foreign web page reaching in through DNS rebinding.
bool isLocalHostHeader(std::string_view host);

} // namespace ft8
