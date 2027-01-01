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
| `jsonToAssociatedArray(string source, string key) : array` | Convert a JSON array of objects into an associated array keyed by a field or dotted field path. |
| `jsonDecode(string source, boolean associative = true)` | PHP-style JSON decoding; objects and arrays use O keyed/positional arrays. |
| `jsonEncode(value) : string` | PHP-style JSON encoding for arrays and primitive values. |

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

Use `jsonToAssociatedArray` to name object entries by a field. Dotted paths
can select nested fields:

```o
string source = '[{"slot":1,"ability":{"name":"trace"}},{"slot":2,"ability":{"name":"download"}}]';
array abilities = jsonToAssociatedArray(source, "ability.name");

print string(abilities["trace"]["slot"]);
print string(abilities["download"]["ability"]["name"]);
```

The generic `associateArray(array, key)` built-in performs the same operation
on an already parsed array. Association keys may be strings, integers,
floating-point numbers, or booleans. Missing, null, non-primitive, or duplicate
keys are runtime errors.

PHP-style aliases are also available:

```o
set data = jsonDecode('{"name":"Pikachu","types":["electric"]}');
print jsonEncode(data);
```

With `jsonDecode(source, true)`, JSON object fields are accessible by string
key, including inside arrays. Iterate them with `foreach (data as key => value)`.
Printing or interpolating a keyed array displays its keys as JSON.
The `associative` argument currently does not change the result: `false` also
produces keyed O arrays, not PHP objects. Unlike PHP's default `json_decode`,
invalid JSON raises a runtime exception.

`parseJson` accepts at most 128 nested object/array containers. `jsonToArray`
converts containers through level 52, counting the root as level 1; each
container at level 53 is retained verbatim as a JSON string. Primitive values
inside level 52 remain typed. It validates even the retained content.

Invalid JSON, invalid UTF-8, duplicate object keys, out-of-range numbers, and
the `parseJson` nesting limit produce runtime errors. Integers use signed
64-bit storage and floating-point values use finite `double` values. Object
key dot access is not currently exposed as a JSON library function. The
built-in `toJson(value)` serializes arrays and primitive values without an
import; see the [array reference](language.md#arrays-and-indexing). String
interpolation of arrays or objects has its own JSON-like output behavior.

## Environment configuration — `Lib.Env`

`Environment` is a singleton class. Create its shared instance with
`new Environment()` and call `loadEnv(path) : array` to read a `.env` file and
return its entries as an O array keyed by environment-variable name. Access
values with string keys, such as `config["DB_HOST"]`; missing keys return
`null`. It does not modify the process environment or interpolate references
to other variables. `values` starts empty; assign the result of `loadEnv` to
it explicitly if shared access to file entries is needed.

`get(key) : string` reads a variable from the process environment. It returns
an empty string for a variable set to an empty value and raises a runtime error
for an unset variable or an invalid name (empty, containing `=`, or containing
a NUL character). Values returned by `loadEnv` are not available through
`get` unless they were also set in the process environment.

`has(key) : boolean` reports whether a process environment variable exists,
including variables with empty values. `overwrite(key, value)` changes an
existing process environment variable; it raises a runtime error if the
variable is missing, the name is invalid, the value contains a NUL character,
or the operating system cannot update it. These changes apply to the current
process and its future child processes, not the parent shell. `has` and
`overwrite` use the same name validation as `get`.

The parser accepts `KEY=VALUE` lines and an optional `export ` prefix. Blank
lines and lines beginning with `#` are ignored. Keys must start with a letter
or underscore and contain only letters, digits, or underscores. Unquoted
values are trimmed; an inline comment begins at `#` when preceded by
whitespace. Single-quoted values are literal. Double-quoted values support
`\n`, `\r`, `\t`, `\\`, `\"`, and `\$` escapes. Quoted values may contain
`#` characters and can be followed by a comment. Duplicate keys use the last
value. Multiline values and variable expansion are not supported. Malformed
entries and missing files raise runtime errors. Unrecognized escapes in
double-quoted values are preserved as written.

```o
use Lib.Env.Environment;

function main() {
    Environment environment = new Environment();
    environment.values = environment.loadEnv(".env");
    print environment.values["DB_HOST"];
}
```

## Regular expressions — `Lib.Regex`

`Lib.Regex` uses the PCRE2 8-bit engine and supports PCRE2 pattern syntax,
including lookarounds, backreferences, named captures, and Unicode properties.
Install the PCRE2 development package to compile programs that import it
(`brew install pcre2` on macOS, or `libpcre2-dev` on Debian-based Linux).
The package must include the PCRE2 shared library. `oc` links it dynamically,
so it must be available on the machine running the program. When compiling
emitted C++ yourself, link with `-lpcre2-8`.
See the runnable [regex example](../examples/regex.o).

| Function | Description |
| --- | --- |
| `regexMatch(pattern, subject) : boolean` | True only if the pattern matches the entire subject. |
| `regexSearch(pattern, subject) : array` | First match record, or an empty array when there is no match. |
| `regexFindAll(pattern, subject) : array` | Array of non-overlapping match records. |
| `regexReplace(pattern, subject, replacement) : string` | Replace all matches. |
| `regexReplaceFirst(pattern, subject, replacement) : string` | Replace only the first match. |
| `regexSplit(pattern, subject) : array` | Split the subject at matches; delimiters are omitted. |
| `regexEscape(literal) : string` | Quote a literal for use as a pattern fragment outside a character class. |

Each operation except `regexEscape` also has a `WithOptions` variant which
takes an options string as its final argument—for example,
`regexSearchWithOptions(pattern, subject, "im")`.

| Option | Meaning |
| --- | --- |
| `i` | Case-insensitive matching. |
| `m` | `^` and `$` match line boundaries. |
| `s` | `.` matches newline characters. |
| `x` | Extended pattern mode; unescaped whitespace and `#` comments are ignored. |
| `U` | Un-greedy quantifiers by default. |
| `u` | Enable UTF-8 validation and Unicode character properties. Without it, matching is byte-oriented. |
| `A` | Anchor the pattern at the start of the subject. |
| `D` | Make `$` match only at the end of the subject. |
| `J` | Allow duplicate named capture groups. |

Match records are arrays with numeric entries `[text, start, end, captures]`
and named entries `["text"]`, `["start"]`, `["end"]`, and `["captures"]`.
`start` and `end` are zero-based byte offsets, with `end` exclusive. Captures
are zero-based by group number (group 1 is `captures[0]`) and can also be
looked up by name, such as `captures["user"]`. An unmatched optional group is
`null`. Replacement strings support PCRE2 capture references such as `$1` and
`${user}`.

Invalid patterns, unknown options, and match-limit errors raise runtime errors.
Matching is limited to 1,000,000 PCRE2 match operations and recursion depth
1,000 per operation. A search with no match returns `[]`; `regexFindAll`
returns `[]` when there are no matches.

```o
use Lib.Regex;

function main() {
    set email = regexSearch(
        "(?<user>[a-z0-9._%+-]+)@(?<host>[a-z0-9.-]+)",
        "Contact: o@example.com"
    );
    print email["captures"]["user"];
    print email["captures"]["host"];
    print regexReplace("[0-9]+", "order 42", "#$0");
}
```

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

Use `new File(path)` to access a file:

| Method | Description |
| --- | --- |
| `getPath() : string` | Return the file path. |
| `readAll() : string` | Read the entire file. |
| `readLines() : array` | Read lines without their newline terminators. |
| `write(content) : self` | Replace file contents. |
| `append(content) : self` | Append content, creating the file if needed. |
| `writeLines(lines) : self` | Replace with one text-converted item per line. |
| `exists() : boolean` | Test path existence. |
| `remove() : boolean` | Remove a path. |
| `size() : integer` | Size in bytes; `-1` on error. |

`write`, `append`, and `writeLines` return the same `File` for chaining.
Failure to open a file for reading and write failures raise runtime errors.
The former standalone file functions have been removed; use these instance
methods instead.

```o
use Lib.File;

function main() {
    File notes = new File("notes.txt");
    notes.write("Hello");
    print notes.readAll();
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
| `random(min, max = 100000)` | Pseudorandom integer between `min` and `max`, inclusive. |

These are ordinary O functions backed in part by C++ math routines. They do
not add checked arithmetic or comprehensive domain validation. `random`
raises a runtime error if `min > max` and is not suitable for security-sensitive
randomness.

```o
use Lib.Math;

function main() {
    print sqrt(16.0);
    print factorial(5);
}
```

## Database — `Lib.Database`

`Lib.Database` supports SQLite, MySQL/MariaDB, and PostgreSQL through native
libraries, subject to the libraries detected and linked by the compiler.
The compiler dynamically links each detected client library. SQLite development
files are required; MySQL and PostgreSQL additionally need their respective
client development files and linker metadata tools (`mysql_config` and
`pkg-config`). The linked shared libraries and their dependencies must also be
available on the machine running the executable. If a detected backend's
shared library or required linker metadata is unavailable, compilation fails.

`new Database()` returns a shared singleton. Its first construction reads
process variables using `Environment.get()` and attempts to connect:

| Variable | Meaning |
| --- | --- |
| `DB_DRIVER` | `sqlite`, `sqlite3`, `mysql`, `postgres`, or `postgresql`. |
| `DB_NAME` | SQLite path or `:memory:`, or the MySQL/PostgreSQL database name. |
| `DB_HOST`, `DB_PORT`, `DB_USER`, `DB_PASSWORD` | Required for MySQL/PostgreSQL; the port must be 1–65535. |

Set these in the process environment before first construction; `.env` files
loaded into `Environment.values` are not automatically exported. Missing
variables, invalid ports, and unsupported drivers raise errors. A connection
failure instead leaves the instance disconnected: check `isConnected()` and
`getLastError()`.
After `close()`, `connect()` reconnects using the stored settings; calling it
on an open connection leaves it unchanged. All references share that state.
The former `connectSQLite`, `connectMySQL`, and `connectPostgres` functions
have been removed. Other methods include `close()`, `execute(sql)`,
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
use Lib.Database;

function main() {
    Database db = new Database();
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

For this example, run with `DB_DRIVER=sqlite DB_NAME=:memory:`.

## Dates — `Lib.Dates`

`Lib.Dates` provides a `DateTime` class using ICU and its IANA time-zone
database. Install ICU development headers and libraries (`brew install icu4c`
or `libicu-dev`). `oc` dynamically links ICU when this library is imported;
the shared libraries and their data must also be available at runtime. When
compiling emitted C++ yourself, supply ICU's include/library paths and link
`-licui18n -licuuc`.

```o
use Lib.Dates;

function main() {
    DateTime meeting = new DateTime("2024-03-09T12:00:00", "America/New_York");
    meeting.addDays(1);
    print meeting.toString(); // 2024-03-10T12:00:00-04:00
    print meeting.format("%A, %B %d, %Y %I:%M %p");
    DateTime utc = dateFromTimestamp(meeting.timestamp(), "UTC");
    print utc.toString();
}
```

`new DateTime(value, timezone = "UTC")` accepts `YYYY-MM-DD` or
`YYYY-MM-DDTHH:MM:SS`, optionally replacing `T` with a space. A time may
end in `Z` or a numeric `+HH:MM`/`-HH:MM` offset; an optional `:SS` supports
historical offsets. With an offset, the input
identifies an instant which is displayed in the specified zone; otherwise it
is interpreted as local time in that zone. Years 0001–9999 in the proleptic
Gregorian calendar are supported, subject to the corresponding Unix instant
also falling within that range. Fractional seconds and leap seconds are not
supported. Invalid dates, offsets, zones, and out-of-range values raise errors.
Zone names must be recognized ICU system zone IDs, such as `UTC` or
`America/New_York`.

| API | Behavior |
| --- | --- |
| `dateNow(zone = "UTC")`, `dateFromTimestamp(seconds, zone = "UTC")` | Create an instance from the current time or Unix seconds. |
| `timestamp()`, `timezone()` | Return Unix seconds or the current zone ID. |
| `setTimestamp(seconds)`, `setTimezone(zone)` | Mutate and return the instance. Changing zones preserves the instant. |
| `format(pattern = "%FT%T%z")`, `toString()` | Format in the current zone. |
| `year()`, `month()`, `day()`, `hour()`, `minute()`, `second()` | Return local date/time components. |
| `weekday()`, `dayOfYear()`, `daysInMonth()`, `isLeapYear()` | Calendar information; weekday is Monday=1 through Sunday=7. |
| `addSeconds`, `addMinutes`, `addHours`, `addDays`, `addMonths`, `addYears` | Mutate and return the instance; pass a negative integer to subtract. |
| `differenceSeconds`, `differenceMinutes`, `differenceHours`, `differenceDays` | Signed elapsed difference from another `DateTime`, truncated toward zero for larger units. |
| `compare(other)` | Return -1, 0, or 1 by instant. |

Days, months, and years use local calendar arithmetic; month/year arithmetic
clamps to the last valid day. Hours, minutes, and seconds represent elapsed
time. Thus a calendar day across a daylight-saving transition can be shorter
or longer than 24 hours. An ambiguous local time chooses the earlier instant;
a nonexistent local time advances to the first valid time. Results depend on
the installed ICU time-zone data.

Formatting supports `%Y`, `%m`, `%d`, `%H`, `%M`, `%S`, `%I` (12-hour),
`%p` (AM/PM), `%a`/`%A` (English weekday), `%b`/`%B` (English month),
`%j` (day of year), `%u` (weekday), `%F` (date), `%T` (time), `%z` (numeric
offset, `+HH:MM`, with seconds for historical offsets), `%Z` (zone ID), and
`%%`. Unknown or incomplete tokens raise errors.

`DateTime` is mutable and separate from the built-in `Date`. Assigning a
`DateTime` shares the same instance; use `dateFromTimestamp` to create an
independent copy.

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
