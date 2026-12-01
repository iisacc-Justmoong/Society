#include "AutoreleasePool.h"

namespace society {

void withAutoreleasePool(const std::function<void()> &operation) {
    operation();
}

} // namespace society
