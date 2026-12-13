#include "NativeBackendWire.h"
#include <iiJson/Json.h>
#include <algorithm>
#include <concepts>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <variant>

namespace {
// The protocol owns core values, while iiJson versions may either alias that
// type or expose a separate JSON tree. Copy only at this serialization boundary;
// both trees own their children and enforce the same text/number invariants.
// The caller owns the input and the returned tree, and no external state is used.
template<class Destination, class Source>
Destination protocolValue(const Source &source)
{
    if constexpr (std::same_as<Destination, Source>) {
        return source;
    } else {
        return std::visit([](const auto &value) -> Destination {
            using Item = std::decay_t<decltype(value)>;
            if constexpr (std::same_as<Item, std::monostate>) {
                return Destination();
            } else if constexpr (std::same_as<Item, typename Source::Array>) {
                typename Destination::Array result;
                result.reserve(value.size());
                for (const auto &child : value) result.push_back(protocolValue<Destination>(child));
                return Destination(std::move(result));
            } else if constexpr (std::same_as<Item, typename Source::Object>) {
                typename Destination::Object result;
                for (const auto &[key, child] : value) result.emplace(key, protocolValue<Destination>(child));
                return Destination(std::move(result));
            } else {
                return Destination(value);
            }
        }, source.storage());
    }
}
}

namespace society::native {
std::optional<std::string> BackendFrames::encode(const ii::core::Value &object)
{
    if (object.kind() != ii::core::ValueKind::object) return std::nullopt;
    ii::json::Limits limits; limits.output_bytes = maximum_body;
    const auto body = ii::json::stringify(protocolValue<ii::json::Value>(object), limits);
    if (!body || body->empty() || body->size() > maximum_body) return std::nullopt;
    const auto size = static_cast<std::uint32_t>(body->size());
    std::string frame(4, '\0');
    for (int i = 0; i < 4; ++i) frame[i] = static_cast<char>((size >> (24 - 8 * i)) & 0xffu);
    frame += *body; return frame;
}

bool BackendFrames::feed(std::string_view bytes, std::vector<ii::core::Value> &messages)
{
    if (!m_error.empty()) return false;
    while (!bytes.empty()) {
        if (!m_expected) {
            const auto n = std::min<std::size_t>(4 - m_pending.size(), bytes.size());
            m_pending.append(bytes.data(), n); bytes.remove_prefix(n);
            if (m_pending.size() < 4) continue;
            std::uint32_t size = 0;
            for (unsigned char c : m_pending) size = (size << 8) | c;
            m_pending.clear();
            if (!size || size > maximum_body) { m_error = "Invalid backend frame length."; return false; }
            m_expected = size;
        }
        const auto n = std::min(m_expected - m_pending.size(), bytes.size());
        m_pending.append(bytes.data(), n); bytes.remove_prefix(n);
        if (m_pending.size() != m_expected) continue;
        ii::json::Limits limits; limits.input_bytes = maximum_body;
        auto object = ii::json::parse(m_pending, limits);
        if (!object || object->kind() != decltype(object->kind())::object) {
            m_error = "Invalid backend JSON object."; return false;
        }
        messages.push_back(protocolValue<ii::core::Value>(*object)); m_pending.clear(); m_expected = 0;
    }
    return true;
}
void BackendFrames::reset() noexcept { m_pending.clear(); m_error.clear(); m_expected = 0; }
}
