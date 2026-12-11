"""Tests for the refactor tooling. Run: python3 -m unittest discover scripts/tests"""
import importlib.machinery
import importlib.util
import json
import sqlite3
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load(name: str, path: Path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(module)
    return module


dump_db = load("dump_db", ROOT / "scripts" / "dump-db")
guard = load("protect_golden", ROOT / ".claude" / "hooks" / "protect_golden.py")

SCHEMA = """
PRAGMA foreign_keys = ON;
CREATE TABLE range (device TEXT NOT NULL REFERENCES device(id), idx INTEGER NOT NULL,
                    max REAL, unit TEXT, PRIMARY KEY (device, idx)) STRICT;
CREATE TABLE device (id TEXT PRIMARY KEY, draft INTEGER NOT NULL) STRICT;
"""


def database(rows_sql: str = "") -> sqlite3.Connection:
    db = sqlite3.connect(":memory:")
    db.executescript(SCHEMA + rows_sql)
    return db


class DumpDb(unittest.TestCase):
    def setUp(self):
        self.db = database()
        self.db.executemany("INSERT INTO device VALUES (?, ?)", [("z", 0), ("a", 1)])
        self.db.executemany(
            "INSERT INTO range VALUES (?, ?, ?, ?)",
            [("z", 1, 0.1, "it's"), ("a", 0, None, "nA"), ("z", 0, 200.0, "nA")],
        )

    def test_parents_are_dumped_before_children(self):
        self.assertEqual(dump_db.tables(self.db), ["device", "range"])

    def test_rows_are_ordered_by_primary_key_and_quoted(self):
        lines = dump_db.dump(self.db).splitlines()
        self.assertIn("""INSERT INTO "range" ("device", "idx", "max", "unit") VALUES ('a', 0, NULL, 'nA');""", lines)
        self.assertLess(lines.index(next(l for l in lines if "('z', 0," in l)),
                        lines.index(next(l for l in lines if "('z', 1," in l)))
        self.assertTrue(any("'it''s'" in l for l in lines))

    def test_dump_load_dump_is_identical(self):
        first = dump_db.dump(self.db)
        self.assertEqual(dump_db.dump(database(first)), first)


class GoldenGuard(unittest.TestCase):
    def blocked(self, tool: str, **tool_input) -> bool:
        return guard.blocked({"tool_name": tool, "tool_input": tool_input})

    def test_edits_to_goldens_are_blocked(self):
        self.assertTrue(self.blocked("Edit", file_path="/repo/tests/golden/snapshot/A.txt"))
        self.assertTrue(self.blocked("Write", file_path="tests/golden/new.txt"))

    def test_shell_writes_to_goldens_are_blocked(self):
        self.assertTrue(self.blocked("Bash", command="echo x > tests/golden/a.txt"))
        self.assertTrue(self.blocked("Bash", command="git checkout -- tests/golden"))

    def test_regenerating_goldens_is_blocked(self):
        self.assertTrue(self.blocked("Bash", command="E384COMMLIB_UPDATE_GOLDEN=1 ./e384commlib_tests"))

    def test_reading_goldens_and_editing_code_are_allowed(self):
        self.assertFalse(self.blocked("Bash", command="diff tests/golden/a.txt out.txt"))
        self.assertFalse(self.blocked("Edit", file_path="/repo/src/messagedispatcher.cpp"))

    def test_hook_exit_code_blocks_with_2(self):
        event = json.dumps({"tool_name": "Edit", "tool_input": {"file_path": "tests/golden/a"}})
        result = subprocess.run([sys.executable, guard.__file__], input=event,
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)
        self.assertIn("read-only", result.stderr)


if __name__ == "__main__":
    unittest.main()
