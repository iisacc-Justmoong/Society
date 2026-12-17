"""Exercise macOS SQLite packaging policy with synthetic, unexecuted images."""

import importlib.util
from pathlib import Path
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import resource_workspace


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("sqlite_deployment", ROOT / "cmake/single-app/deploy_macos.py")
deployment = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(deployment)


class SQLitePolicyTests(unittest.TestCase):
    """The selected driver and every visible SQLite import must share a runtime."""

    def setUp(self):
        """Create private fixture inputs; no target image is executed."""
        temporary = resource_workspace.temporary(ROOT, "sqlite-policy-")
        self.root = temporary.__enter__()
        self.addCleanup(temporary.__exit__, None, None, None)
        self.runtime = self.root / "libiiFileProviderSQLite3.dylib"
        self.plugin = self.root / "sqldrivers/libqsqlite.dylib"
        self.plugin.parent.mkdir()
        self.header = self.root / "sqlite3.h"
        self.source_id = "2026-01-01 00:00:00 " + "a" * 64
        self.header.write_text(f'#define SQLITE_VERSION_NUMBER 3055000\n#define SQLITE_SOURCE_ID "{self.source_id}"\n')
        flags = b"\0".join(name.encode() for name in deployment.sqlite_qt_options())
        self.runtime.write_bytes(b"fixture\0" + self.source_id.encode() + b"\0" + flags + b"\0")
        self.plugin.write_bytes(b"driver fixture")

    def validate_inputs(self):
        """Supply controlled Mach-O observations to the real preflight."""
        with patch.object(deployment, "identities", return_value=["@rpath/libiiFileProviderSQLite3.dylib"]), \
             patch.object(deployment, "dependencies", return_value=["@rpath/libiiFileProviderSQLite3.dylib"]), \
             patch.object(deployment, "run", return_value="                 (undefined) external _sqlite3_open_v2 (from libiiFileProviderSQLite3)\n"):
            return deployment.validate_sqlite_inputs(self.plugin, self.runtime, self.header)

    def test_accepts_explicit_compatible_inputs(self):
        """A fixed-version provider with matching source ID and features is accepted."""
        self.assertEqual(self.validate_inputs(), "libiiFileProviderSQLite3.dylib")
        self.assertEqual(deployment.qt_plugins(self.root, [], self.plugin)[0], self.plugin)

    def test_rejects_old_or_mismatched_runtime(self):
        """A stale header or a runtime built from a different source is rejected."""
        self.header.write_text(self.header.read_text().replace("3055000", "3049001"))
        with self.assertRaisesRegex(RuntimeError, "WAL-fixed"):
            self.validate_inputs()
        self.header.write_text(self.header.read_text().replace("3049001", "3055000"))
        self.runtime.write_bytes(self.runtime.read_bytes().replace(self.source_id.encode(), b"other"))
        with self.assertRaisesRegex(RuntimeError, "source ID"):
            self.validate_inputs()

    def test_rejects_missing_query_features_and_embedded_sqlite(self):
        """A candidate must expose the selected features and not embed another core."""
        self.runtime.write_bytes(self.runtime.read_bytes().replace(b"ENABLE_FTS3\0", b"MISSING_FTS3\0"))
        with self.assertRaisesRegex(RuntimeError, "SQLite query feature"):
            self.validate_inputs()
        self.runtime.write_bytes(self.runtime.read_bytes().replace(b"MISSING_FTS3\0", b"ENABLE_FTS3\0"))
        self.plugin.write_bytes(self.source_id.encode())
        with self.assertRaisesRegex(RuntimeError, "embedded SQLite"):
            self.validate_inputs()

    def test_rejects_driver_bound_to_another_runtime(self):
        """The driver's visible SQLite imports must resolve to the selected library."""
        with patch.object(deployment, "identities", return_value=["@rpath/libiiFileProviderSQLite3.dylib"]), \
             patch.object(deployment, "dependencies", return_value=["@rpath/libiiFileProviderSQLite3.dylib"]), \
             patch.object(deployment, "run", return_value="                 (undefined) external _sqlite3_open_v2 (from libsqlite3)\n"):
            with self.assertRaisesRegex(RuntimeError, "does not bind"):
                deployment.validate_sqlite_inputs(self.plugin, self.runtime, self.header)

    def test_rejects_partial_selection_before_bundle_changes(self):
        """An incomplete selection fails before any deployment file is touched."""
        args = SimpleNamespace(sqlite_plugin=self.plugin, sqlite_runtime=None, sqlite_header=None)
        with patch.object(deployment, "purge_retired_runtimes") as purge:
            with self.assertRaisesRegex(RuntimeError, "must be selected together"):
                deployment._deploy_locked(args, self.root / "Fixture.app")
            purge.assert_not_called()

    def test_bundle_binding_rejects_multiple_or_unbound_cores(self):
        """Inspect each consumer, including weak or dynamic imports, against one runtime."""
        runtime, plugin = self.runtime.resolve(), self.plugin.resolve()
        tables = {runtime: {"imports": []}, plugin: {"imports": ["  0x01 _sqlite3_open_v2 (from sqlite)"]}}
        exports = {runtime: {"_sqlite3_open_v2", "_sqlite3_libversion_number"}, plugin: set()}
        links = {runtime: [], plugin: [("sqlite", runtime, None, "@loader_path/runtime.dylib")]}
        deployment.verify_sqlite_tables(tables, exports, links, runtime, plugin)
        links[plugin] = [("sqlite", None, None, "/usr/lib/libsqlite3.dylib")]
        with self.assertRaisesRegex(RuntimeError, "SQLite import"):
            deployment.verify_sqlite_tables(tables, exports, links, runtime, plugin)
        links[plugin] = [("sqlite", runtime, None, "@loader_path/runtime.dylib")]
        exports[plugin] = {"_sqlite3_open_v2"}
        with self.assertRaisesRegex(RuntimeError, "another SQLite definition"):
            deployment.verify_sqlite_tables(tables, exports, links, runtime, plugin)
        exports[plugin] = set()
        tables[plugin]["imports"] = []
        with self.assertRaisesRegex(RuntimeError, "driver has no visible SQLite imports"):
            deployment.verify_sqlite_tables(tables, exports, links, runtime, plugin)

    def test_bundle_binding_rejects_weak_or_dynamic_sqlite_lookup(self):
        """Optional lookup is not proof that a SQLite call reaches this runtime."""
        runtime, plugin = self.runtime.resolve(), self.plugin.resolve()
        tables = {runtime: {"imports": []}, plugin: {"imports": [
            "  0x01 _sqlite3_open_v2 (from sqlite)",
            "  0x02 _sqlite3_close [weak-import] (from <dynamic-lookup>)"]}}
        exports = {runtime: {"_sqlite3_open_v2", "_sqlite3_libversion_number"}, plugin: set()}
        links = {runtime: [], plugin: [("sqlite", runtime, None, "@loader_path/runtime.dylib")]}
        with self.assertRaisesRegex(RuntimeError, "SQLite import"):
            deployment.verify_sqlite_tables(tables, exports, links, runtime, plugin)

    def test_source_identifier_across_read_chunks_is_detected(self):
        """A source identifier split across bounded reads must not evade inspection."""
        self.plugin.write_bytes(b"x" * (1024 * 1024 - 15) + self.source_id.encode())
        self.assertEqual(deployment.sqlite_source_ids(self.plugin), {self.source_id.encode()})


if __name__ == "__main__":
    unittest.main()
