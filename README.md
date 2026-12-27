# O Programming Language (`oc`)

**O** is a compiled, hackable programming language written in C++17. Developers can customize keywords, operators, comparisons, conditionals, and comment syntax using a `config.json` file, and compile `.o` source files into native executables.

For the language reference and guides, see [documentation](./documentation/README.md).

## Prerequisites

- A C++17 compiler (`clang++` or `g++`)
- `make`
- For programs importing `Lib.Http`: libcurl headers and library, and POSIX sockets
- For programs importing `Lib.Regex`: PCRE2 8-bit headers and static archive (`libpcre2-8.a`)
- For programs importing `Lib.Db`: SQLite static archive; optional MySQL and
  PostgreSQL backends require their client development files and static
  archives, plus `mysql_config` and `pkg-config`. Transitive client
  dependencies may remain dynamic.
- For the end-to-end tests: the `curl` command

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
- `operators` (`+`, `-`, `*`, `/`, `++`, `--`, `+=`, `-=`, `=`)
- `comparison` (`==`, `!=`, `===`, `!==`)
- `conditionals` (`if`, `else`, `!`)
- `comments` (`line`, `block.open`, `block.close`)

## Running Tests

Run the end-to-end test suite:

```bash
make test
```

## Namespaces & Imports (`namespace` / `use`)

Files can declare a `namespace` (dotted paths such as `Lib.Math` or `Examples`) and be imported with `use` instead of file-path `include`s.

### Declaring a Namespace

File-level namespace:

```o
// examples/player.o
namespace Examples;

class Player {
    string name;
    ...
}
```

Block-level namespace:

```o
namespace App.Models {
    class User {
        string name;
    }
}
```

### Importing with `use`

`oc` automatically resolves `use` paths to `.o` files relative to the current file, project root (`config.json` directory), and working directory:

Qualified module paths take precedence over a filename-only fallback. Path
components are matched case-insensitively when an exact match is unavailable;
ambiguous case-insensitive matches are reported as errors.

```o
use Lib.Math as M;
use Examples.Player;

function main() {
    // Unqualified, qualified, and aliased access
    print sqrt(16.0);
    print Lib.Math.pow(2.0, 4.0);
    print M.factorial(5);

    Player p = new Examples.Player("Aaron", 28, []);
}
```

## Database Connection Library (`lib/db.o`)

Import `Lib.Db` (`lib/db.o`) to connect to **MySQL**, **SQLite**, or
**PostgreSQL** databases:
`oc` statically links detected client libraries from their `.a` archives, so
the database client itself is not needed on the machine running the executable.
Some transitive dependencies (for example TLS libraries) can remain dynamic.
Install the corresponding development packages and static archives on the
machine compiling the O program.

```o
use Lib.Database;

function main() {
    // MySQL (requires mysql-client installed, e.g. `brew install mysql-client`)
    Database db = connectMySQL("127.0.0.1", 3306, "myapp", "root", "secret");

    // Or SQLite (built-in on macOS/Linux):
    // Database db = connectSQLite("app.db");

    // Or PostgreSQL (requires libpq installed, e.g. `brew install libpq`):
    // Database db = connectPostgres("127.0.0.1", 5432, "myapp", "postgres", "secret");

    if (!db.isConnected()) {
        print `DB Error: @db.getLastError()`;
        return;
    }

    db.execute("CREATE TABLE IF NOT EXISTS users (id INT PRIMARY KEY AUTO_INCREMENT, name VARCHAR(100))");
    db.executeParams("INSERT INTO users (name) VALUES (?)", ["Aaron"]);
    array rows = db.queryParams("SELECT id, name FROM users WHERE name = ?", ["Aaron"]);
    print `Rows: @rows`;
    print rows[0]["name"];

    db.close();
}
```

## Nullable Types & `Date`

- **Nullable types (`type?`)**: Append `?` to any type (`integer?`, `float?`, `string?`, `boolean?`, `Invoice?`) to store `null` and preserve database `NULL`s with `is null`, `is not null`, and `??`. Assigning a nullable type to a non-nullable variable is rejected at compile time.
- **Built-in `Date` class**: Use `new Date()` for the current time or `new Date("YYYY-MM-DD")` to parse a date string, with `<`, `>`, `<=`, `>=`, `.timestamp()`, and `.toString()`.

## Classes, Access Modifiers & Inheritance

- **Access modifiers**: `public` (default), `protected` (class + subclasses), and `private` (class-only) on fields and methods.
- **Inheritance (`extends`)**: `class Child extends Parent` supports inherited `public`/`protected` members, method overriding, `method self` chaining (`return this;`), and polymorphic assignment (`Parent p = new Child(...);`). See [LANGUAGE_SPECIFICATION.md](./LANGUAGE_SPECIFICATION.md) for a full example.

## Math Standard Library (`lib/math.o`)

Import `Lib.Math` (`lib/math.o`) for standard math constants and functions:

- Constants: `pi()`, `e()`
- Arithmetic & clamping: `abs(x)`, `absInt(x)`, `min(a, b)`, `max(a, b)`, `minInt(a, b)`, `maxInt(a, b)`, `clamp(val, lo, hi)`, `mod(a, b)`
- Rounding: `floor(x)`, `ceil(x)`, `round(x)`
- Powers & trig: `sqrt(x)`, `pow(base, exp)`, `sin(x)`, `cos(x)`, `tan(x)`, `log(x)`, `exp(x)`
- Integer helpers: `factorial(n)`, `isEven(n)`, `isOdd(n)`, `gcd(a, b)`, `lcm(a, b)`
- Random integers: `random(min, max)` (inclusive; `max` defaults to 100000)

## Regular Expression Standard Library (`lib/regex.o`)

Import `Lib.Regex` for PCRE2 regular-expression matching, captures, replacement,
splitting, and literal escaping. Programs using it require PCRE2 headers and
the static archive; `oc` links PCRE2 into the executable, so it is not needed
on the machine running that program. On macOS, install it with `brew install pcre2`.
When compiling `--emit-cpp` output yourself, link it with the
`libpcre2-8.a` archive.
See the [standard library guide](./documentation/standard-library.md#regular-expressions--libregex)
for the API and supported options.

## Environment Configuration Standard Library (`lib/env.o`)

Import `Lib.Env` and call `loadEnv(".env")` to read key/value pairs into an
O array without changing the process environment. See the [standard library
guide](./documentation/standard-library.md#environment-configuration--libenv)
for the file format and database configuration example.

## HTTP Standard Library (`lib/http.o`)

Import `Lib.Http` for HTTP/HTTPS client requests and a small localhost HTTP server.
Programs using this library require libcurl development headers and `-lcurl`;
`oc` adds the link flag automatically. When compiling `--emit-cpp` output
yourself, link it with `-lcurl`.

```o
use Lib.Http;

function main() {
    HttpResponse response = httpGet("https://example.com/");
    if (response.error != "") {
        print response.error;
    } else {
        print response.status;
        print response.body;
    }
}
```

`httpPost(url, contentType, body)` sends a POST; `httpRequest(verb, url,
contentType, body)` accepts another HTTP method. A completed HTTP response,
including a 4xx or 5xx response, has an empty `error`. A transport failure has
status `0` and a nonempty `error`. HTTPS uses libcurl's certificate
verification. Redirects are not followed. Connection and total timeouts are
5 and 30 seconds; response bodies are limited to 10 MiB. Custom request and
response headers are not currently exposed. The response `body` is a string;
use `Lib.Json` to parse a JSON response.

The server provides explicit request handling:

```o
use Lib.Http;

function main() {
    HttpServer server = new HttpServer(8080);
    HttpRequest request = server.accept();
    if (request.verb == "GET" && request.target == "/hello") {
        request.respond(200, "text/plain", "Hello from O!");
    } else {
        request.respond(404, "text/plain", "Not found");
    }
    server.close();
}
```

Run [examples/http_server.o](./examples/http_server.o) and then
[examples/http_client.o](./examples/http_client.o) in another terminal. The
example server handles one request and exits; applications can call `accept()`
in a loop. A port of `0` selects an available port, obtainable via `server.port()`.
`target` includes any query string. Respond to each accepted request once, or
call `request.close()` to close it without a response. Close the server when
finished. Socket and invalid-argument failures raise runtime errors.

The server is an **experimental, localhost-only** HTTP/1.0 and HTTP/1.1 subset
for development, not a production or internet-facing server. It handles one
connection at a time, closes it after each response, limits headers to 16 KiB
and bodies to 10 MiB, and uses a five-second socket I/O timeout. It supports
`Content-Length` bodies, but rejects chunked transfer encoding and `Expect`.
TLS, routing, request headers, streaming, and concurrent handling are not
implemented.

## JSON Standard Library (`lib/json.o`)

`parseJson` parses a JSON string into a dynamic value. Use bracket indexing for
object keys and array positions, including nested values:

```o
use Lib.Json;

function main() {
    set data = parseJson('{"name":"Pikachu","id":25,"types":["electric"]}');
    string name = string(data["name"]);
    integer id = integer(data["id"]);
    string kind = string(data["types"][0]);
    print `@name (@id): @kind`;
}
```

Parsing accepts objects, arrays, strings, numbers, booleans, and `null`.
Objects and arrays use O's array representation; a missing object key returns
`null`. Check for `null` before casting a required field. Invalid JSON, invalid
UTF-8, duplicate object keys, nesting beyond 128 levels, and numbers outside
the range of O's signed 64-bit integers or finite floating-point values raise
runtime errors. JSON serialization and dot access to parsed keys are not yet
supported.

`jsonToArray(source)` returns a typed `array` for a JSON object or array:

```o
array data = jsonToArray('{"results":[{"name":"pikachu"}]}');
array results = data["results"];
foreach (results as item) {
    print string(item["name"]);
}
```

`jsonToAssociatedArray(source, key)` converts a JSON array of objects into a
keyed array. The key may be a direct field or a dotted path:

```o
array abilities = jsonToAssociatedArray(
    '[{"ability":{"name":"trace"}},{"ability":{"name":"download"}}]',
    "ability.name");
print string(abilities["trace"]["ability"]["name"]);
print string(abilities["download"]["ability"]["name"]);
```

`associateArray(array, key)` provides the same conversion for an already parsed
array. Missing or duplicate association keys are runtime errors.

PHP-style JSON APIs are also available:

```o
use Lib.Json;
set data = jsonDecode('{"name":"Pikachu","types":["electric"]}');
print jsonEncode(data);
```

The root container counts as level 1. Objects and arrays through level 52 are
converted; each container at level 53 is retained, including all its contents,
as its original JSON string. Primitive values inside level 52 remain typed.
The entire input is validated, including retained JSON. A scalar root or
invalid JSON raises a runtime error. Unlike `jsonToArray`, `parseJson` rejects
nesting beyond 128 levels.

## File Handling Standard Library (`lib/file.o`)

Import `Lib.File` (`lib/file.o`) to read, write, append, and manage files:

```o
use Lib.File;

function main() {
    // Procedural API
    writeFile("notes.txt", "Hello");
    appendFile("notes.txt", ", O!");
    print readFile("notes.txt");

    // OOP API (supports chaining)
    File f = new File("lines.txt").writeLines(["alpha", "beta"]);
    print f.readAll();
    print f.readLines();
    print f.exists();
    print f.size();
    f.remove();
    deleteFile("notes.txt");
}
```



