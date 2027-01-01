# O - A Compiled Language

> Meet O! The worlds first hackable programming language!

New to development? Don't worry, O is designed to be more understandable. By design it's a friendly language out of the box.

You are also free to tweak the language as you see fit! Therefore the following:

```
set yourName = "Jasper Jaspington";
```

sets a variable which can be referred to as `yourName` can also be specified as:

```
define yourName as "Jasper Jaspington";
```

## General

- All statements end with a semi-colon (;)
- O is a strongly typed language that supports OOP
- The wait keyword is the same as sleep in PHP and will pause execution for the spoecified time in milliseconds

## Variables

Much like other languages, variables are strictly typed should be defined as a specific type:
    - integer
    - float
    - string
    - boolean
    - array
    - object (used for user-defined classes)

```
set name = "o";
```

because of the syntactic duplicity of the language, they could also be:

```
define name = "o";
```

### Nullable Types

Any type can be marked nullable with `?` (such as `integer?`, `string?`, `float?`, `boolean?`, or `Invoice?`) to explicitly hold `null` and work with `is null`, `is not null`, `??`, and database `NULL` values:

```
integer? invoiceNumber = null;
string? note = rows[0]["notes"];
print note ?? "No notes";
```

### Arrays

Use `count(items)`, `items.count()`, or `items.length()` to get the number of
top-level items as an integer. All include `null` entries. `count` rejects a
null or non-array argument.

## Strings

- Strings can be concatenated with the plus operator
- Strings are quoted with `"`, `'`, or backticks
- Variable substitutions are available when using `'` or backticks. doublwe quotes are used for hard string literals.
- String interpolation happens using an @ symbol.


## Operatora

- Ternary operators are supported, using `??` and `? :`
- Uses less than "<" and ">" greater than to compare numbers
- Use `+=` / `increase by` and `-=` / `decrease by` to update numeric values.

## Conditionals

O supports the usual conditions like `if`, `else if`, `else` but these keywords can be adapted into whatever the developer prefers, provided it is not used in another language. This means:

```
define name = 'Jasper';
if (name == 'Jasper') {
    // It's Jasper
} else {
    // Not Jasper? that's ok!
}
```
## Classes

> Classes allow developers to practice OOP and encompasses encapsulation principles

Classes have:
    - Properties: of the same types as variables, defined as those types (see basic.o)
    - Access modifiers: `public`, `protected`, and `private` for properties and methods
    - Inheritance: `class Child extends Parent` with virtual method overriding and polymorphic assignment
    - Singleton classes: `singleton class Settings` shares one lazily created instance throughout a program
    - Are assigned with the . operator (which may then be aliases to -> for example)

Singleton constructors must be public and take no parameters. Use
`new Settings()` wherever the shared instance is needed. A singleton can
extend an ordinary class but cannot itself be extended.

### Access Modifiers

- `public` (default if omitted): accessible anywhere.
- `protected`: accessible inside the class and subclasses that `extend` it; rejected at compile time from outside.
- `private`: accessible only inside the declaring class.

### Inheritance (`extends`)

Subclasses inherit `public` and `protected` properties and methods, can override base methods, and can be assigned to variables of their base class type:

```o
class Animal {
    protected string name = "Unknown";
    private integer secretId = 1;

    public function constructor(string name) {
        this.name = name;
    }

    protected method string tag() : string {
        return `[Animal:@{this.name}]`;
    }

    public method string speak() : string {
        return `@{this.tag()} ...`;
    }
}

class Dog extends Animal {
    public string breed = "Mixed";

    public function constructor(string name, string breed) {
        this.name = name;
        this.breed = breed;
    }

    public method self rename(string newName) {
        this.name = newName;
        return this;
    }

    public method string speak() : string {
        return `@{this.tag()} Woof! (@{this.breed})`;
    }
}

function main() {
    Dog d = new Dog("Rex", "Labrador").rename("Buddy");
    Animal a = d; // Polymorphic assignment
    print a.speak(); // [Animal:Buddy] Woof! (Labrador)
}
```

## Namespaces & Imports

Files can organize classes and functions under a `namespace` and import them in other files with `use` (instead of `include`):

```o
// examples/player.o
namespace Examples;

class Player {
    string name;
}
```

```o
// examples/basic.o
use Examples.Player;
use Lib.Math as M;

function main() {
    Player hero = new Examples.Player("Aaron", 28, []);
    print M.sqrt(16.0);
}
```

## Looping

Two types of lops should be support:

### Counter loop

```o
    until (index = 3) {
        index++;
    }
```

### Object loop

```o
    foreach(fruits as fruit) {
        // fruit is accessible to interact with.
    }
```

## Match

`match` selects the first arm equal to its subject. Arms can call functions or
contain statement blocks. Value-producing matches require a `default` arm;
block arms produce their value with `return`.

```o
string label = match (count) {
    0 => "empty",
    default => { return "nonempty"; },
};
```

## Exceptions

Use `try`, `catch`, `finally`, and `throw` for exception handling. The catch
parameter is optional and can be written with or without an explicit type:

```o
try {
    throw "Something went wrong";
} catch (string error) {
    print error;
} finally {
    print "cleanup";
}
```

## HTTP Library

`use Lib.Http;` imports HTTP/HTTPS client functions and an experimental,
localhost-only HTTP server. See the [README](./README.md#http-standard-library-libhttpo)
for the API, dependencies, and server limitations.

## JSON Library

`use Lib.Json;` imports `parseJson`, which parses a string into a dynamic value.
Access object keys and array elements with brackets, such as `data["name"]`.
`jsonToArray` returns an array from a JSON object or array, converting up to 52
container levels and preserving deeper containers as JSON strings.
`jsonToAssociatedArray(source, key)` converts a JSON array of objects into a
keyed array; dotted keys such as `ability.name` are supported.
`jsonDecode(source, associative)` and `jsonEncode(value)` provide PHP-style
decode/encode names. Decoded objects use keyed arrays.
See the [README](./README.md#json-standard-library-libjsono) for details.

## Date and Time Library

`use Lib.Dates;` imports the `DateTime` class for parsing, formatting,
time-zone conversion, arithmetic, and comparisons. See the
[standard library guide](./documentation/standard-library.md#dates--libdates)
for the API, ICU dependency, and daylight-saving behavior.