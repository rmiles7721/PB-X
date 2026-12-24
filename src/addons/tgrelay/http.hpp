/*
 * http.hpp - one HTTPS POST for the Telegram add-on.
 *   Windows: WinHTTP (part of Windows; no extra DLLs).
 *   Linux:   the curl program.
 * A request can be cancelled from another thread (HttpCancel), so the
 * relay's long poll doesn't hold up pbxd when it stops.
 */
#pragma once
#include <string>
#include <vector>

struct HttpCancel;                       /* one per thread that may be cancelled */

HttpCancel *http_cancel_new();
void        http_cancel_free(HttpCancel *);
void        http_cancel(HttpCancel *);   /* from any thread: abort what it is doing */

/* POST application/x-www-form-urlencoded body to url.  Returns true and
   the HTTP status and reply body if the server answered; false and err
   if not (no network, TLS, timeout, cancelled). */
bool http_post(const std::string& url, const std::string& body, int timeoutSec,
               int& status, std::string& reply, std::string& err, HttpCancel *cancel = nullptr,
               const std::vector<std::string> *headers = nullptr);   /* instead of the form type; then redirects aren't followed (keys) */

/* form encoding of one value (UTF-8 in, %XX out) */
std::string url_encode(const std::string& s);
