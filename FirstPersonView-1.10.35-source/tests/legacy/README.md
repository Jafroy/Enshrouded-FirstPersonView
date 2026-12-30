# Legacy configuration regression fixtures

These checked-in JavaScript and markup fragments reproduce historical config parsing, settings schema, six locale labels, and UI/file-handle interactions in a Node VM with test doubles. They are retained solely for backwards-compatibility regression. `fixture.mjs` assembles markup in memory; no standalone Config Tool file or executable is generated or distributed. `node tests/legacy/config.mjs` runs the fixture tests from the project root. `tools/generate.mjs` refreshes the generated schema fixture alongside the native declarations.
