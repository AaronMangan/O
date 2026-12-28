# Compiler and execution

[Documentation index](README.md) | [Language reference](language.md)

## Build and compile

Prerequisites are `make` and a C++17 compiler. From the repository root:

```sh
make
./bin/oc path/to/program.o -o program
./program
```

The compiler reads O source and its imports, tokenizes and parses them,
generates C++17, and invokes a native compiler. The executable runs without an
O interpreter; native library dependencies may still be required.

`make test` runs the end-to-end suite; HTTP tests require the `curl` command
and libcurl development files. `make clean` removes `bin/` and compiler object
files.

## CLI

```text
oc <input.o> [-o <output>] [-c <config.json>] [--emit-cpp] [-v]
```

| Option | Effect |
| --- | --- |
| `-o <path>` | Executable output path, or C++ output path with `--emit-cpp`. Default: source filename without `.o`, in the working directory. |
| `-c <path>` | Use the specified syntax configuration. Its containing directory is the project root for imports. |
| `--emit-cpp` | Write C++ instead of compiling it. The default name ends in `.cpp`. |
| `-v`, `--verbose` | Display the native compiler command and status. |
| `-h`, `--help` | Display usage. |

`CXX` selects the backend executable; the compiler otherwise invokes
`clang++`. For example:

```sh
./bin/oc program.o --emit-cpp -o program.cpp
CXX=g++ ./bin/oc program.o -o program
```

The emitted C++ must be compiled and linked with the native libraries used by
the program. In particular, `Lib.Http` requires libcurl (`-lcurl`) and
`Lib.Regex` requires the PCRE2 static archive (`libpcre2-8.a`); database
support may require SQLite, MySQL, or PostgreSQL libraries. `oc` statically
links PCRE2 when compiling directly. When compiling emitted C++ yourself,
provide the archive path to the linker. See
[standard-library.md](standard-library.md).

## Configuration and imports

Without `-c`, `oc` searches from the source directory up its ancestors for
`config.json`, then checks the working directory and locations near `oc`. If
none is found, the built-in syntax is used. A selected configuration applies
to all files in that compilation. Details and alias tables are in
[customization.md](customization.md).

`use A.B.C;` is resolved relative to the importing file, project root, and
working directory, in that root order. The resolver tries, in order:

1. `A/B/C.o` in each root;
2. `A/B.o` in each root, allowing the last component to name a declaration
   within its parent module;
3. all `.o` files in an `A/B/C` directory, sorted by path;
4. `C.o` in each root.

At each path component, an exact spelling wins; otherwise the resolver tries
case-insensitive matching and reports ambiguous matches. A direct file lookup
does not select the importing file itself. A source file is loaded once per
compilation, even when reached by multiple imports.

`include "relative/path.o";` loads a file relative to the including file,
with project-root and working-directory fallbacks. `use` and `include` merge
the loaded declarations into one compilation; they are not separately linked
O modules.

## Entry point and arguments

Top-level statements, if any, are emitted into the native entry point before
the O `main` function is called. The `main` function may be declared inside a
namespace. If multiple `main` functions are loaded, the first loaded one is
used (imports are loaded before the importing file). If no `main` exists,
top-level statements still run.

```o
function main(string name) {
    print `Hello, @name`;
}
```

With one string parameter, `main` receives the first command-line argument,
or an empty string if none was supplied. The compiler does not provide a
general argument-vector API. Multiple parameters and non-string parameter
types are not generally supported by the generated entry point. An integer
return value becomes the executable's exit status; a void `main` exits with
status zero.

## Failures and diagnostics

`oc` reports lexical, parse, type, import, and generated native compilation
errors and exits unsuccessfully. Parser messages include a line, column, and
nearby token; some type errors include a line. Not all semantic errors have
dedicated O diagnostics: the generated C++ compiler can report errors too.

Programs can also fail at runtime, for example on an invalid numeric cast,
an out-of-bounds array read, or malformed JSON. These are currently C++
runtime errors, not an O exception-handling facility.
