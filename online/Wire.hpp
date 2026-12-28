#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

// Packs values into messages, and reads them back without ever trusting the sender.
namespace online {
    class Writer {
    public:
        std::string out;

        template <class T>
        Writer& num(T value) {
            char raw[sizeof(T)];
            std::memcpy(raw, &value, sizeof(T));
            out.append(raw, sizeof(T));
            return *this;
        }
        Writer& raw(std::string_view text) { out.append(text); return *this; }
        Writer& str(std::string_view text) {
            this->num(static_cast<uint32_t>(text.size()));
            return this->raw(text);
        }
    };

    // Once anything is missing or too long, ok() is false and every further read gives zeroes.
    class Reader {
    public:
        explicit Reader(std::string_view in) : m_in(in) {}

        bool ok() const { return m_ok; }
        bool done() const { return !m_ok || m_in.empty(); }

        template <class T>
        T num() {
            T value {};
            if (auto const raw = this->raw(sizeof(T)); m_ok) std::memcpy(&value, raw.data(), sizeof(T));
            return value;
        }
        std::string_view raw(size_t size) {
            if (!m_ok || m_in.size() < size) {
                m_ok = false;
                return {};
            }
            auto const part = m_in.substr(0, size);
            m_in.remove_prefix(size);
            return part;
        }
        std::string_view str(size_t longest) {
            auto const size = this->num<uint32_t>();
            if (size > longest) m_ok = false;
            return this->raw(size);
        }

    private:
        std::string_view m_in;
        bool m_ok = true;
    };
}
