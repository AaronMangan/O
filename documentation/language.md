# O language reference

[Documentation index](README.md) | [Syntax customization](customization.md)

This reference describes the current compiler, including important limitations.
Examples use the canonical spellings unless otherwise noted. See
[customization.md](customization.md) for aliases such as `define`, `method`,
`foreach`, and `until`; those particular aliases come from the repository's
`config.json` rather than the built-in defaults.

## Source and program structure

O source files conventionally use the `.o` extension. They can contain
`namespace`, `use`, `include`, `type`, function and class declarations, and
top-level statements. Simple statements end in `;`. Blocks use `{` and `}`;
function, class, conditional, and loop blocks do not require a trailing
semicolon.

```o
function main() {
    string greeting = "Hello, O!";
    print greeting;
}
```

Identifiers begin with a letter or `_`, followed by letters, digits, or `_`.
Keywords and configured aliases are tokens, so they cannot be used freely as
variable, member, or function names. Keywords are case-sensitive.

Whitespace separates tokens. Default comments are `//` line comments and
`/* ... */` block comments. Their delimiters can be configured.

## Literals and types

| Type | Examples | Notes |
| --- | --- | --- |
| `integer` | `0`, `42`, `-7` | Represented by C++ `long long`; decimal integer literals. |
| `float` | `0.5`, `-1.25` | Represented by C++ `double`; ordinary source literals need digits on both sides of `.`. |
| `string` | `"hello"`, `'hello'`, `` `hello` `` | Double quotes are non-interpolated; single quotes and backticks support interpolation. |
| `boolean` | `true`, `false` | Boolean values. |
| `array` | `[]`, `[1, "two", false]` | A heterogeneous, reference-backed sequence; see below. |
| class type | `new Widget()` | Instance of a declared class. |
| `null` | `null` | Absence of a value. Nullable types use `?`. |

`object` is a generic declaration/parameter form used with class instances;
it is not a general JSON/dictionary literal type. Object parameters compile as
templates, and an initialized `object` variable derives its representation from
the initializer.

Named declarations can use a type, inferred `set`, or `set` with a type:

```o
integer count = 3;
set title = "O";
set float price = 1.5;
count = count + 1;
```

Local declarations require an initializer. The compiler checks many declared
assignments and supports integer-to-float assignment; its type checking is
still incomplete, particularly for dynamic array elements and some member
expressions. Use distinct names for declarations in the same scope.
`type` creates a type alias:

```o
type UserId = integer;
UserId id = 42;
```

## Nullability

Append `?` to a primitive or class type to declare a nullable value:

```o
integer? count = null;
string? note = null;
if (note is null) {
    print note ?? "No note";
}
```

`is null`, `is not null`, and `not null` are null predicates. `??` selects a
fallback for supported nullable values. The current implementation emits
`??` as a helper call: **both operands are evaluated**, so do not depend on
short-circuiting. The compiler rejects many assignments from explicitly
nullable variables to non-nullable variables. Its null checking is not
complete for every expression; in particular, do not rely on assigning
`null` directly to a non-nullable type. `set x = null` has special inference
behavior, so prefer an explicit nullable type.

## Strings and interpolation

Double-quoted strings do not interpolate. Single-quoted strings and backticks
interpolate `@name` and braced forms such as `@{person.name}`:

```o
string name = "O";
print "Hello @name";   // Hello @name
print 'Hello @name';   // Hello O
print `Hello @{name}`; // Hello O
print 'An at sign: \@'; // An at sign: @
```

The escape sequence for a literal `@` in an interpolated O string is `\@`.
Supported escapes include `\n`, `\t`, `\r`, `\\`, escaped quotes and
backticks, and `\@`. Interpolation is implemented by
rewriting expression text rather than parsing the entire O expression grammar;
complex calls, aliases, and nested indexing may not work. Compute complicated
values in a variable first. Arrays and class objects are rendered as JSON-like
text during interpolation; keyed arrays include their keys.

String concatenation uses `+`. When one side is a string, the other is
converted to text:

```o
print "Count: " + 3;
```

## Arrays and indexing

Arrays contain mixed primitive values, nested arrays, and `null`:

```o
array values = ["one", 2, true];
values.push("yr d four");
print values.length();
print values.count();  // 4
print values[0];
values[1] = 20;
```

Numeric indexes start at zero. Reading outside the array raises a runtime
error. Writing to a nonnegative index beyond the end grows the array, filling
intermediate positions with `null`; negative numeric indexes are errors.
Arrays are reference-backed, so assigning one array variable to another
shares the same underlying array.
`count()` and `length()` both return the number of array items as an integer.
They count only the top-level items, including `null` entries; for JSON objects
represented as arrays, they return the number of keys.

Values returned by array indexing are dynamically boxed. Nested indexing such
as `rows[0]["name"]` is available. String-key lookups are used for database
rows and parsed JSON objects; a missing key yields `null`. JSON objects and
arrays both use the same underlying array representation. Array literals are
positional; associative literal syntax such as `["name" = "O"]` is not a
dictionary literal.

The following built-in functions are available without an import:

| Function | Result |
| --- | --- |
| `count(array) : integer` | Counts top-level array items, equivalent to `array.count()`. Rejects null and non-array values. |
| `inArray(value, array) : boolean` | Tests values using O's `==` comparison; nested arrays compare by identity. |
| `mergeArrays(first, second) : array` | Returns a new shallow array, appending numeric entries and replacing duplicate string-keyed values with the later value. |
| `splitArray(array, index) : array` | Returns `[before, after]`, split at the zero-based index. Both parts preserve string keys; numeric entries are reindexed. |
| `toJson(value) : string` | Serializes array values and primitives to JSON; nested arrays are supported. |

Neither merge nor split modifies its input, but nested arrays remain shared.
The split index must be between zero and the array length, inclusive; invalid
indexes and non-array arguments cause errors. `toJson` emits positional arrays
as JSON arrays and arrays with string keys as objects. For mixed arrays, numeric
indexes become string keys; duplicate resulting object keys cause an error.
Empty parsed JSON objects and empty pieces split from keyed arrays remain
objects; other empty arrays encode as `[]`.
Cyclic arrays, non-finite numbers, and nesting beyond 128 containers are errors.

For JSON conversion see [standard-library.md](standard-library.md#json--libjson).
In particular, `parseJson` already converts nested JSON containers; do not
pass an already-parsed array to `jsonToArray`, which expects a JSON string.

## Expressions and operators

In decreasing precedence, the parser recognizes:

| Level | Operators/forms |
| --- | --- |
| Postfix | calls `f(...)`, member access `.`, indexing `[]`, postfix `++`, `--` |
| Unary | `!`, unary `-`, prefix `++`, `--`, casts `(type)value` |
| Multiplicative | `*`, `/` |
| Additive | `+`, `-` |
| Relational | `<`, `>`, `<=`, `>=` |
| Equality and null tests | `=`, `==`, `!=`, `===`, `!==`, `is null`, `is not null`, `not null` |
| Logical AND, then OR | `&&`, then `||` |
| Null coalescing | `??` |
| Conditional | `condition ? yes : no` |

Parentheses group expressions. `+`, `-`, `*`, and `/` use the generated C++
numeric behavior; `/` on integers is integer division. There is no `%`
operator; `Lib.Math.mod` supplies integer remainder. `&&` and `||` use C++
short-circuit evaluation. The conditional `? :` evaluates only the selected
branch and can be used in a `print` statement:

```o
print (x strictly is y) ? "EQUAL" : "UNEQUAL";
```

`strictly is` is an alias for `===` in the repository's `config.json`.

Equality `==` compares matching types and permits numeric comparisons between
integer and float; booleans are not treated as numbers by this comparison.
`===` is the stricter comparison. The exact behavior of dynamic array values
and class values follows the current runtime representation; do not assume
deep structural equality.

`=` has a context-dependent meaning: in a declaration or standalone assignment
it assigns, while inside a comparison expression, for example `if (a = b)`, it
is treated as equality. Prefer `==` in conditions for clarity. Standalone
assignments also support `+=`, `-=`, `*=`, and `/=`. Numeric `+=` and `-=`
also have the aliases `increase by` and `decrease by`. They work on variables,
properties, and existing array items; indexed dynamic values must be numeric.
An integer target cannot be updated with a float. String `+=` remains
available for concatenation. The current parser also accepts `==` in a
standalone assignment position; avoid that ambiguous form.

## Casts

Supported explicit casts to `integer`, `float`, `string`, and `boolean` can
be written either `integer(value)` or `(integer) value`. Configured type
aliases also work:

```o
integer n = integer("42");
float amount = (float) "1.25";
string label = string(n);
boolean enabled = boolean(1);
```

String-to-integer accepts an optional sign followed by digits. String-to-float
accepts a signed decimal, such as `1`, `1.5`, or `.5`; exponent notation and
surrounding whitespace are not accepted by these casts. Invalid or out-of-range
numeric conversions raise runtime errors. Casting `null` to a number is an
error; boolean casts treat empty strings, `"false"`, `"0"`, and `null` as
false. Use caution with dynamic array elements, where implicit conversions
are also used by generated C++.

## Branching and loops

```o
if (count > 5) {
    print "many";
} else if (count == 5) {
    print "five";
} else {
    print "few";
}

integer i = 0;
while (i < 3) {
    print i;
    i++;
}

array names = ["Ada", "Grace"];
for (names as name) {
    print name;
}
```

The `for` form iterates an array; it is not C-style `for (init; test; step)`.
The parser accepts `as`, `in`, `:`, or `=` as the separator. An optional item
type can be `integer`, `float`, `string`, or `boolean`; each item is converted
to that type. For example, `for (["1", "2"] as integer n) { print n; }`.
Use `for (entries as key => value)` to iterate keyed arrays; `key` is the
string key for a keyed entry and the numeric index for an ordinary array.
The optional item type applies to `value`.
The checked-in configuration aliases `for` to `foreach` and `loop`, and
`while` to `until`. `until (condition)` therefore runs **while** the
condition is true.

There are currently no `break` or `continue` statements and no `do` loop.
Conditions and loop bodies can be single statements or blocks.

### Match

`match` selects the first matching arm using O's ordinary `==` comparison.
The subject is evaluated once, and conditions are evaluated left to right
until one matches. An arm may list several comma-separated conditions.

```o
match (command) {
    "exit" => running = false,
    "help", "?" => showHelp(),
    default => { print "Unknown command"; },
}

string label = match (count) {
    0 => "empty",
    default => {
        print "Counting items";
        return "nonempty";
    },
};
```

Arm results may be expressions, including named function or method calls, or
blocks of statements. A `return` inside an arm block exits that block, not the
enclosing function. In a standalone match its result is discarded, and no
matching arm means no action. The trailing semicolon is optional for a
standalone match.

A match used as a value requires exactly one `default` arm. Each block arm
must return a value; reaching the end without returning raises a runtime error.
Branches with different primitive or array types produce a dynamic value.
The `match`, `default`, and `=>` tokens can be customized in configuration.

### Exceptions

Use `try`, `catch`, `finally`, and `throw` for exception handling. A catch
parameter is optional; it may include a type or just a name.

```o
try {
   throw "Something went wrong";
} catch (string error) {
   print error;
} finally {
   print "cleanup";
}
```

## Functions

```o
function sum(integer a, integer b) : integer {
    return a + b;
}

function greet(string name) {
    print `Hello, @name`;
}

function main() {
    print sum(2, 3);
    greet("O");
}
```

Functions may use an explicit return type after `:` or immediately before
the name (`function integer add(...)`). O can infer return types in common
cases, including forward references and recursion. Use explicit return types
when inference is ambiguous. `return;` returns no value; a function with no
value return is inferred as void. An untyped parameter is treated as a string.
Functions with `object` parameters are emitted as C++ templates.

Function and method parameters are positional. Trailing parameters may have
literal defaults, for example `function sum(integer x, integer y = 1)`.
Defaults support numbers, booleans, strings, and `null` for nullable
parameters; object-template parameters cannot have defaults. A required
parameter cannot follow one with a default. Named arguments, overloads, and
first-class functions are not supported.
Only one command-line string argument is generally supported by `main`; see
[compiler.md](compiler.md#entry-point-and-arguments).

## Classes and inheritance

```o
class Greeter {
    private string prefix = "Hello";

    function constructor(string value) {
        this.prefix = value;
    }

    public function greet(string name) : string {
        return `@{this.prefix}, @name`;
    }
}

function main() {
    Greeter greeter = new Greeter("Hello");
    print greeter.greet("O");
}
```

Class fields and methods are public by default; `public`, `protected`, and
`private` can be used on each. `protected` permits access from subclasses;
`private` is for the declaring class. The compiler checks access for supported
member expressions. Access modifiers are class-member syntax, not modifiers
on top-level functions.

A constructor can be named `constructor` or match the class name.
Use `new ClassName(...)` to instantiate a class, `this` for the current
instance, and `.` for member access. The project configuration also allows
`->` as an alias for `.`.

Single inheritance uses `class Child extends Parent`. Public and protected
members are inherited, methods can be overridden, and a child instance can
be assigned to a parent-typed variable. A method can return `self` (or `this`)
and `return this;` to support chaining. Class values are reference-backed.
There are no language-level interfaces, traits, or multiple inheritance.

### Singleton classes

Declare `singleton class` to share one instance of a class throughout a
program. Every `new` for that class returns the same instance, including
across imports and namespace aliases:

```o
use Lib.Env.Environment;

singleton class AppEnvironment {
    public array values;

    function constructor() {
        Environment environment = new Environment();
        this.values = environment.loadEnv(".env");
    }
}

function showEnvironment() {
    AppEnvironment env = new AppEnvironment();
    print env.values["APP_ENV"];
}
```

The instance is created on the first `new` and shared for the lifetime of the
process. Its constructor must be public and have no parameters, and `new`
must not supply arguments. If construction throws, a later `new` retries it;
recursive initialization raises a runtime error. A singleton may extend an
ordinary class, but cannot itself be extended. Initialization is thread-safe;
access to mutable fields is not automatically synchronized.

## Namespaces and imports

```o
namespace App.Models;

class Widget {
    string label = "widget";
}
```

`namespace App.Models { ... }` is also supported. Import a module or class
with `use App.Models.Widget;`, or introduce an alias with
`use Lib.Math as M;`. Calls can use the full name, a module alias, or an
unqualified name where resolved. Class names can also be qualified.
`include "path/to/file.o";` imports by path. Import resolution and its
limitations are described in [compiler.md](compiler.md#configuration-and-imports).

## Console I/O and timing

`print expression;` prints a textual value followed by a newline.
`input()` reads a line from standard input as a string; `input("Prompt: ")`
prints and flushes a prompt first. A literal prompt can also follow without
parentheses: `input "Prompt: "`. The repository configuration adds `ask`,
`read`, and `inp` aliases.

`wait expression;` sleeps for the specified number of milliseconds when
positive; nonpositive durations do not sleep. `pause` and `sleep` are
configured aliases.
