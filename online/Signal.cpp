#include "Signal.hpp"

#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <chrono>
#include <utility>

namespace {
    constexpr wchar_t SERVER[] = L"ntfy.sh";
    constexpr size_t LONGEST_LINE = 64 * 1024;

    std::wstring wide(std::string_view ascii) { return { ascii.begin(), ascii.end() }; }

    bool answeredOk(HINTERNET request) {
        DWORD status = 0;
        DWORD size = sizeof(status);
        return WinHttpReceiveResponse(request, nullptr)
            && WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr)
            && status == 200;
    }

    // Notes only ever hold letters, digits, - and _, so there is nothing to unescape
    std::string noteIn(std::string_view line) {
        if (!line.contains("\"event\":\"message\"")) return {};
        constexpr std::string_view key = "\"message\":\"";
        auto const start = line.find(key);
        if (start == std::string_view::npos) return {};
        auto const rest = line.substr(start + key.size());
        return std::string(rest.substr(0, rest.find('"')));
    }
}

online::Signal::Signal(std::string topic, std::function<void(std::string const&)> onNote)
    : m_topic(std::move(topic)), m_onNote(std::move(onNote)) {
    m_session = WinHttpOpen(L"claudes-plan", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    // The board sends a sign of life every 45 seconds
    if (m_session) WinHttpSetTimeouts(m_session, 8'000, 8'000, 8'000, 70'000);
    if (m_session) m_connection = WinHttpConnect(m_session, SERVER, INTERNET_DEFAULT_HTTPS_PORT, 0);
    m_listener = std::thread([this] { this->listen(); });
    m_writer = std::thread([this] { this->write(); });
}

online::Signal::~Signal() {
    {
        std::lock_guard const lock(m_mutex);
        m_stop = true;
        // Closing the request is what ends a read that is still waiting
        if (m_stream) WinHttpCloseHandle(std::exchange(m_stream, nullptr));
    }
    m_wake.notify_all();
    m_listener.join();
    m_writer.join();
    if (m_connection) WinHttpCloseHandle(m_connection);
    if (m_session) WinHttpCloseHandle(m_session);
}

void online::Signal::publish(std::string note) {
    {
        std::lock_guard const lock(m_mutex);
        m_notes.push_back(std::move(note));
    }
    m_wake.notify_all();
}

// True if it is time to stop
bool online::Signal::pause(int milliseconds) {
    std::unique_lock lock(m_mutex);
    return m_wake.wait_for(lock, std::chrono::milliseconds(milliseconds), [this] { return m_stop.load(); });
}

void online::Signal::listen() {
    while (!m_stop) {
        this->readStream();
        m_listening = false;
        if (this->pause(3'000)) return;
    }
}

void online::Signal::readStream() {
    if (!m_connection) return;
    HINTERNET request = nullptr;
    {
        std::lock_guard const lock(m_mutex);
        if (m_stop) return;
        // Notes from the last minutes come along too, so none get lost between two connections
        request = WinHttpOpenRequest(
            m_connection, L"GET", (L"/" + wide(m_topic) + L"/json?since=10m").c_str(),
            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE
        );
        m_stream = request;
    }
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) && answeredOk(request)) {
        m_listening = true;
        std::string pending;
        while (!m_stop) {
            DWORD ready = 0;
            if (!WinHttpQueryDataAvailable(request, &ready) || ready == 0) break;
            std::string part(std::min<DWORD>(ready, 16 * 1024), '\0');
            DWORD got = 0;
            if (!WinHttpReadData(request, part.data(), static_cast<DWORD>(part.size()), &got) || got == 0) break;
            pending.append(part, 0, got);
            for (size_t end; (end = pending.find('\n')) != std::string::npos; pending.erase(0, end + 1)) {
                if (auto const note = noteIn(std::string_view(pending).substr(0, end)); !note.empty()) m_onNote(note);
            }
            if (pending.size() > LONGEST_LINE) break;
        }
    }
    std::lock_guard const lock(m_mutex);
    if (m_stream) WinHttpCloseHandle(std::exchange(m_stream, nullptr));
}

void online::Signal::write() {
    while (true) {
        std::string note;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stop || !m_notes.empty(); });
            if (m_stop) return;
            note = std::move(m_notes.front());
            m_notes.pop_front();
        }
        for (int attempt = 0; attempt < 3 && !this->post(note); attempt++) {
            if (this->pause(1'500)) return;
        }
    }
}

bool online::Signal::post(std::string const& note) {
    if (!m_connection) return false;
    auto const request = WinHttpOpenRequest(
        m_connection, L"POST", (L"/" + wide(m_topic)).c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE
    );
    if (!request) return false;
    WinHttpSetTimeouts(request, 8'000, 8'000, 8'000, 8'000);
    auto const size = static_cast<DWORD>(note.size());
    bool const sent = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, const_cast<char*>(note.data()), size, size, 0)
        && answeredOk(request);
    WinHttpCloseHandle(request);
    return sent;
}
