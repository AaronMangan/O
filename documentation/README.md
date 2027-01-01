# O documentation

This directory documents the current C++ implementation of O. O is an
experimental, compiled language: `oc` translates O source to C++17 and invokes
a C++ compiler to create a native executable. Language features and diagnostics
are still evolving; this is a description of the current implementation, not a
promise of future compatibility.

## Guides

1. [Language reference](language.md): source structure, values, expressions,
   control flow, functions, classes, and modules.
2. [Syntax customization](customization.md): built-in keywords, project aliases,
   comments, and `config.json` resolution.
3. [Compiler and execution](compiler.md): building, CLI options, imports,
   entry points, generated C++, and diagnostics.
4. [Standard library](standard-library.md): JSON, environment config, regex,
   HTTP, files, math, database, time-zone-aware dates, and the built-in `Date` type.

The original design notes are in [LANGUAGE_SPECIFICATION.md](../LANGUAGE_SPECIFICATION.md).
The [project README](../README.md) contains the quick start. Compiler
behavior is implemented in [src](../src), and [tests](../tests) provide
executable examples.
