#include "console.h"
#include <cstdarg>
#include <deque>
#include <mutex>

namespace console {

namespace {
std::mutex g_mutex;
std::deque<std::string> g_lines;
std::string g_partial; // text printed without a trailing newline yet
constexpr size_t kMaxLines = 200;
} // namespace

void print(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    std::lock_guard<std::mutex> lock(g_mutex);
    for (const char* p = buf; *p; ++p) {
        if (*p == '\n') {
            g_lines.push_back(std::move(g_partial));
            g_partial.clear();
            if (g_lines.size() > kMaxLines) g_lines.pop_front();
        } else {
            g_partial += *p;
        }
    }
}

std::vector<std::string> lines() {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<std::string> out(g_lines.begin(), g_lines.end());
    if (!g_partial.empty()) out.push_back(g_partial);
    return out;
}

} // namespace console
