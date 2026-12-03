# Device database

Devices are described as data: `schema.sql` defines the model, and each file in `devices/` describes one
device class. At build time the SQL is embedded in the library (`cmake/embed_device_db.cmake`). A
constructor calls `applyDeviceDescription("<Class>")`, which loads the device into an in-memory SQLite
database and sets the members it describes.

| File | What it is |
|---|---|
| `schema.sql` | Tables, constraints, views and `check_*` views (each must return no rows) |
| `devices/<class>.sql` | One device, named after its C++ class in lowercase |
| `devicedescription.h/.cpp` | `devicedb::load()`: the database read into plain structs |
| `coderfactory.h/.cpp` | `devicedb::buildCoders()`: coders created from their specs |
| `applydevicedescription.cpp` | `MessageDispatcher::applyDeviceDescription()`: structs onto members |

## What the database describes

Name, boards and channels, clamping modalities (stimulus and readout range and filter sets with their
defaults, in display order), parameter ranges (compensations, calibration, protocol time), sampling rates
with the ADC filter maps, and every coder: its word, bit, width, axes and scaling. Each coder role is the name
of the `MessageDispatcher` member it is bound to.

Still in the constructors: communication settings, channel sources, protocol flags and layout, compensation
set-up. See `docs/devicedb-coverage-emcr384patchclamp_prot_v04_fw_v04.md`.

## Adding a device

1. Write `devices/<class in lowercase>.sql`. Derived values are written as the C++ expressions, so SQLite
   computes the same doubles. Keep the file ASCII (MSVC re-encodes other characters in string literals).
2. Record the golden snapshot from the *original* constructor first: add the class to
   `tests/test_device_snapshot.cpp` and run the tests with `E384COMMLIB_UPDATE_GOLDEN=1`.
3. Replace what the database now describes in the constructor with `applyDeviceDescription("<Class>")`.
4. The golden test must pass unchanged.

Until devices share ids, each device file is loaded on its own (schema + that file), so ids only need to be
unique within a file.

## SQLite

The library compiles `third_party/sqlite3/sqlite3.c` when it exists (the official amalgamation, needed on
Windows), otherwise it links the system SQLite (>= 3.37, for STRICT tables).

## Tests

```
python -m pytest tests/devicedb                                   # schema and data
cmake -S tests -B build-tests && cmake --build build-tests -j     # C++ (Linux/macOS, no vendor SDKs)
ctest --test-dir build-tests
```
