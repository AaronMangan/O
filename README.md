# O Programming Language (`oc`)

**O** is a compiled, hackable programming language written in C++17. Developers can customize keywords, operators, comparisons, conditionals, and comment syntax using a `config.json` file, and compile `.o` source files into native executables.

## Prerequisites

- A C++17 compiler (`clang++` or `g++`)
- `make`

## Building the Compiler

Build the `oc` compiler binary (`bin/oc`) from the repository root:

```bash
make
```

To clean build artifacts:

```bash
make clean
```

## Running the Compiler

Compile an `.o` source file into a native executable:

```bash
./bin/oc <input.o> [options]
```

### Options

| Flag | Description |
| --- | --- |
| `-o <output>` | Specify the output executable path (or `.cpp` path with `--emit-cpp`). Defaults to the input filename without `.o`. |
| `-c <config.json>` | Path to a custom `config.json` keyword configuration file. By default, `oc` checks for `config.json` next to the input file, then in the current working directory. |
| `--emit-cpp` | Output the generated C++17 source code instead of compiling to a native binary. |
| `-v`, `--verbose` | Print the underlying `clang++` command and compilation status. |
| `-h`, `--help` | Show usage information. |

### Examples

Compile and run [examples/basic.o](./examples/basic.o):

```bash
./bin/oc examples/basic.o -o basic
./basic Aaron
```

Output:

```text
Oh! it's Aaron!
```

Compile with an explicit `config.json`:

```bash
./bin/oc my_program.o -c config.json -o my_program
./my_program
```

Inspect the generated C++17 code:

```bash
./bin/oc examples/basic.o --emit-cpp -o basic.cpp
```

Use a different C++ compiler backend via `CXX`:

```bash
CXX=g++ ./bin/oc examples/basic.o -o basic
```

## Customizing Keywords (`config.json`)

See [config.json](./config.json) and [LANGUAGE_SPECIFICATION.md](./LANGUAGE_SPECIFICATION.md) for the full syntax and supported aliases. `config.json` supports custom aliases across:

- `keywords` (`set`, `function`, `while`, `print`, etc.)
- `operators` (`+`, `-`, `*`, `/`, `++`, `--`, `=`)
- `comparison` (`==`, `!=`, `===`, `!==`)
- `conditionals` (`if`, `else`, `!`)
- `comments` (`line`, `block.open`, `block.close`)

## Running Tests

Run the end-to-end test suite:

```bash
make test
```
