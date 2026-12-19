# Standard library

[Documentation index](README.md) | [Language reference](language.md)

Import libraries with `use Lib.Name;` or include their `.o` files directly.
They are compiled with the program. Function aliases and `method` in these
examples assume the repository's [config.json](../config.json).

## JSON — `Lib.Json`

```o
use Lib.Json;

function main() {
    set data = parseJson('{"name":"Pikachu","types":["electric"]}');
    string name = string(data["name"]);
    string kind = string(data["types"][0]);
    print `@name: @kind`;
}
```

| Function | Result |
| --- | --- |
| `parseJson(string source)` | Dynamic parsed value; root may be an object, array, string, number, boolean, or `null`. |
| `jsonToArray(string source) : array` | Parse an object or array into an O array; scalar roots are errors. |

JSON objects and arrays both use O's array representation. Objects support
string-key indexing and arrays support numeric indexing. Missing object keys
return `null`; check required keys before converting them. A parsed nested
array is already an O array, so it need not be parsed again:

```o
set data = parseJson('{"results":[{"name":"O"}]}');
array items = data["results"];
for (items as item) {
    print string(item["name"]);
}
```

`parseJson` accepts at most 128 nested object/array containers. `jsonToArray`
converts containers through level 52, counting the root as level 1; each
container at level 53 is retained verbatim as a JSON string. Primitive values
inside level 52 remain typed. It validates even the retained content.

Invalid JSON, invalid UTF-8, duplicate object keys, out-of-range numbers, and
the `parseJson` nesting limit produce runtime errors. Integers use signed
64-bit storage and floating-point values use finite `double` values. Object
key dot access and general-purpose JSON serialization are not currently
exposed as JSON library functions. Note that string interpolation of arrays
or objects has its own JSON-like output behavior.

## HTTP — `Lib.Http`

The client uses libcurl and the server uses POSIX sockets. Compiling a program
that imports this library requires libcurl headers and `-lcurl`; `oc` adds the
linker flag. When compiling emitted C++ yourself, add it manually.

### Client

| Function | Description |
| --- | --- |
| `httpGet(string url) : HttpResponse` | GET request. |
| `httpPost(string url, string contentType, string body) : HttpResponse` | POST request. |
| `httpRequest(string verb, string url, string contentType, string body) : HttpResponse` | Request with the specified HTTP method. |

`HttpResponse` has public `integer status`, `string body`, and `string error`
fields. The response body is a string, not an automatically parsed object.

```o
use Lib.Http;
use Lib.Json;

function main() {
    HttpResponse response = httpGet("https://example.com/data");
    if (response.error != "") {
        print response.error;
        return;
    }
    if (response.status != 200) {
        print response.status;
        return;
    }
    set data = parseJson(response.body);
    print data["name"];
}
```

The example assumes the endpoint actually returns a JSON object with a `name`
field. HTTP 4xx/5xx responses are completed responses, not transport failures:
inspect `status`. A transport failure returns status `0` and a nonempty
`error`. The client accepts HTTP and HTTPS, verifies TLS certificates via
libcurl, does not follow redirects, uses a five-second connection timeout and
30-second overall timeout, and limits response bodies to 10 MiB. Custom
headers beyond `contentType`, response headers, and streaming are not exposed.

### Server

The experimental server listens on **localhost only** and processes one
connection at a time. It is not intended as a production or internet-facing
HTTP server.

| API | Description |
| --- | --- |
| `new HttpServer(integer port)` | Listen on `127.0.0.1`; `0` selects an available port. |
| `server.port() : integer` | Return the bound port. |
| `server.accept() : HttpRequest` | Block until a supported request is received. |
| `server.close()` | Close the listening socket. |
| `request.verb`, `request.target`, `request.body` | Request method, target including any query string, and body. |
| `request.respond(integer status, string contentType, string body)` | Send a response and close the connection. |
| `request.close()` | Close without a response. |

```o
use Lib.Http;

function main() {
    HttpServer server = new HttpServer(8080);
    HttpRequest request = server.accept();
    if (request.verb == "GET" && request.target == "/hello") {
        request.respond(200, "text/plain", "Hello from O");
    } else {
        request.respond(404, "text/plain", "Not found");
    }
    server.close();
}
```

This example accepts one request and exits; call `accept()` in a loop to
handle more. Respond to or close each request once. Invalid arguments and
socket failures raise runtime errors. The server supports an HTTP/1.0 and
HTTP/1.1 subset with `Content-Length` bodies, up to 16 KiB headers and 10 MiB
bodies, and five-second socket I/O timeouts. It rejects transfer encoding and
`Expect` headers. TLS, custom headers, routing, streaming, persistent
connections, and concurrent handling are not implemented.

## Files — `Lib.File`

| Function | Description |
| --- | --- |
| `readFile(path) : string` | Read the entire file; failure to open raises a runtime error. |
| `writeFile(path, content) : boolean` | Replace file contents. |
| `appendFile(path, content) : boolean` | Append content. |
| `readLines(path) : array` | Read lines without their newline terminators; failure to open raises a runtime error. |
| `writeLines(path, lines) : boolean` | Replace with one text-converted item per line. |
| `fileExists(path) : boolean` | Test path existence. |
| `deleteFile(path) : boolean` | Remove a path. |
| `fileSize(path) : integer` | Size in bytes; `-1` on error. |

All path and content arguments above are strings except `lines`, which is an
array. Write/append operations return false on failure.

`new File(path)` provides `getPath()`, `exists()`, `size()`, `readAll()`,
`readLines()`, and `remove()`. `write(content)`, `append(content)`, and
`writeLines(lines)` return the same `File` for chaining; unlike the
procedural functions, those chainable methods do **not** report their write
result. Use the boolean procedural functions when the result matters.

```o
use Lib.File;

function main() {
    if (writeFile("notes.txt", "Hello")) {
        print readFile("notes.txt");
    }
}
```

## Math — `Lib.Math`

| Functions | Result or behavior |
| --- | --- |
| `pi()`, `e()` | Floating-point constants. |
| `abs(x)`, `min(a,b)`, `max(a,b)`, `clamp(value,lo,hi)` | Floating-point operations. |
| `absInt(x)`, `minInt(a,b)`, `maxInt(a,b)` | Integer operations. |
| `mod(a,b)` | Integer remainder; returns zero when `b` is zero. |
| `floor(x)`, `ceil(x)`, `round(x)` | Return integers. |
| `sqrt(x)`, `pow(base,exp)` | Floating-point square root and power. |
| `sin(x)`, `cos(x)`, `tan(x)`, `log(x)`, `exp(x)` | Standard floating-point math functions. |
| `factorial(n)` | Recursive integer factorial; returns 1 for `n <= 1`. |
| `isEven(n)`, `isOdd(n)` | Integer parity predicates. |
| `gcd(a,b)`, `lcm(a,b)` | Integer greatest common divisor and least common multiple. |

These are ordinary O functions backed in part by C++ math routines. They do
not add checked arithmetic or comprehensive domain validation.

```o
use Lib.Math;

function main() {
    print sqrt(16.0);
    print factorial(5);
}
```

## Database — `Lib.Db`

`Lib.Db` supports SQLite, MySQL/MariaDB, and PostgreSQL through native
libraries, subject to the libraries detected and linked by the compiler.
SQLite requires SQLite development files; MySQL and PostgreSQL require their
respective client development libraries.

| Constructor function | Result |
| --- | --- |
| `connectSQLite(path)` | Connect to a SQLite file or `":memory:"`. |
| `connectMySQL(host, port, database, user, password)` | Connect via MySQL client. |
| `connectPostgres(host, port, database, user, password)` | Connect via PostgreSQL client. |

Each returns a `Database`. Check `isConnected()` and `getLastError()` after
connecting. Its methods include `connect()`, `close()`, `execute(sql)`,
`query(sql)`, `executeParams(sql, params)`, `queryParams(sql, params)`,
`lastInsertId()`, `beginTransaction()`, `commit()`, and `rollback()`.
Transactions return the database instance for chaining. `query` returns an
array of rows; rows can be indexed by column name. Driver behavior and value
types vary; SQLite `NULL` is represented as `null`. Execution and query
failures can raise runtime errors.

**Important:** `executeParams` and `queryParams` currently substitute escaped
values into SQL text in O's runtime. They are **not native prepared
statements**, and the substitution logic is not a full SQL parser. Do not rely
on them as a security boundary for untrusted input.

```o
use Lib.Db;

function main() {
    Database db = connectSQLite(":memory:");
    if (!db.isConnected()) {
        print db.getLastError();
        return;
    }
    db.execute("CREATE TABLE sample (id INTEGER)");
    db.execute("INSERT INTO sample (id) VALUES (1)");
    array rows = db.query("SELECT id FROM sample");
    print rows[0]["id"];
    db.close();
}
```

## Built-in `Date`

`Date` is available without an import:

```o
Date now = new Date();
Date date = new Date("2025-01-15");
print date.toString();
print date.timestamp();
print now > date;
```

`new Date()` uses the current time. A string constructor accepts a
`YYYY-MM-DD`-style date and optional time, interpreted in local time.
`timestamp()` returns epoch seconds; `toString()` formats local time as
`YYYY-MM-DD HH:MM:SS`. Relational comparisons use the timestamps. Parsing is
permissive and invalid/unparseable inputs can become epoch zero rather than
producing a validation error; validate external dates separately.
