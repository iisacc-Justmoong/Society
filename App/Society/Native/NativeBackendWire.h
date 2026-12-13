#pragma once
#include <iiSDKCore/Core/Value/Value.h>
#include <concepts>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace society::native {
namespace detail {
// Convert only at the protocol boundary: older iiJson packages alias Core
// values, while newer packages own a separate tree. The caller owns both the
// input and result; conversion has no external effects or shared state.
template<class Destination, class Source>
[[nodiscard]] Destination protocolValue(const Source &source)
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

// One decoder per connection. A failed decoder is terminal until reset().
class BackendFrames final {
public:
    static constexpr std::size_t maximum_body = 1024 * 1024;
    [[nodiscard]] static std::optional<std::string> encode(const ii::core::Value &object);
    [[nodiscard]] bool feed(std::string_view bytes, std::vector<ii::core::Value> &messages);
    void reset() noexcept;
    [[nodiscard]] const std::string &error() const noexcept { return m_error; }
private:
    std::string m_pending, m_error;
    std::size_t m_expected = 0;
};
}
