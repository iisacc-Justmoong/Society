#pragma once

/// Process entry boundary. The application owns OS path discovery, UI lifetime
/// and CLI output; destructive work remains in the injected uninstall job.
int runSocietyUninstaller(int argc, char **argv);
