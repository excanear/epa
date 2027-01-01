# Writing a module

`modules/hardware/cpu.c` is the reference. To add `hardware example`:

1. Create `modules/hardware/example.c` with a `run()` function and a
   `const epa_module_t epa_module_hardware_example`.
2. Register it in `core/src/module_registry.c` and add the file to `CMakeLists.txt`. Dispatch,
   `help` and `--json` then work without further changes.
3. Add `tests/unit/test_example.c` and its name to `tests/unit/CMakeLists.txt`.

## Rules

- Never print. Add facts (`epa/fact.h`); the renderers produce text and JSON.
- Read `/proc` and `/sys` only through `epa/source.h`, so that tests can supply fake trees.
- External programs (only `smartctl` so far) run through `epa_process_run()`: no shell, with a
  timeout and an output limit.
- Read-only: a module never mounts, writes to or changes anything on the machine.
- Never guess. If a value is missing, call `epa_facts_add_unavailable()` with the reason.
- Return non-zero only if the module could not run at all (e.g. `ENOMEM`).
- Keys are `snake_case` and part of the JSON format: do not rename them casually.

Test at least a normal machine, a machine with missing data, and an empty root.
