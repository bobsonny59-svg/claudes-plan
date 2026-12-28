#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace online {
    // A public notice board (ntfy.sh) where two games leave each other a short encrypted note.
    // It is only used to find each other. The level itself never goes through it.
    class Signal {
    public:
        // The handler runs on another thread
        Signal(std::string topic, std::function<void(std::string const&)> onNote);
        // Can take a moment, so don't destroy it on the game's thread
        ~Signal();
        Signal(Signal const&) = delete;

        void publish(std::string note);
        bool listening() const { return m_listening; }

    private:
        void listen();
        void write();
        void readStream();
        bool post(std::string const& note);
        bool pause(int milliseconds);

        std::string const m_topic;
        std::function<void(std::string const&)> const m_onNote;
        std::atomic<bool> m_stop = false;
        std::atomic<bool> m_listening = false;
        std::mutex m_mutex;
        std::condition_variable m_wake;
        std::deque<std::string> m_notes;
        void* m_session = nullptr;
        void* m_connection = nullptr;
        void* m_stream = nullptr;
        std::thread m_listener;
        std::thread m_writer;
    };
}
