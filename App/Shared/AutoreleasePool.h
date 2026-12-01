#pragma once

#include <functional>
#include <optional>
#include <type_traits>
#include <utility>

namespace society {

/// Runs one caller-owned operation in a bounded platform autorelease scope.
/// On other platforms it forwards the operation unchanged. The callback is
/// synchronous, may throw, and is never retained after this function returns.
void withAutoreleasePool(const std::function<void()> &operation);

/// Returns a value produced by one synchronous operation. References are not
/// supported because a returned reference could outlive its platform pool.
template<class Operation>
[[nodiscard]] auto withAutoreleasePoolValue(Operation &&operation) -> std::invoke_result_t<Operation &> {
    using Result = std::invoke_result_t<Operation &>;
    static_assert(!std::is_reference_v<Result> && !std::is_void_v<Result>);
    std::optional<Result> result;
    withAutoreleasePool([&] { result.emplace(std::invoke(operation)); });
    return std::move(*result);
}

} // namespace society
