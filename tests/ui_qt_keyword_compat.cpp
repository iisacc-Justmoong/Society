// Qt defines these tokens before some Society source files include iiGUI.
// The public SDK entry must protect its declarations and restore both macros.
#define slots
#define emit
#include <iiGUI>

#if !defined(slots) || !defined(emit)
#error "The iiGUI entry point must preserve Qt's keyword macros"
#endif

int main() { return 0; }
