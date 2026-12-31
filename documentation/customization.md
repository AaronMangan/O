# Syntax customization

[Documentation index](README.md) | [Language reference](language.md)

O can assign alternative words or symbols to existing language tokens. This
changes spelling, not the underlying behavior. One configuration is used for
the entire compilation, including imports. Canonical spellings are registered
by default; a configuration adds or replaces token mappings. Avoid collisions
with identifiers, keywords, or other aliases: registering the same alias for
multiple tokens can change how code is tokenized.

## Configuration format

Pass a JSON file using `oc program.o -c custom.json`; see
[compiler.md](compiler.md) for automatic discovery. A minimal example:

```json
{
  "keywords": {
    "set": ["define"],
    "print": ["say"]
  },
  "operators": {
    "+": ["plus"]
  },
  "conditionals": {
    "if": ["where"]
  },
  "comments": {
    "line": "#",
    "block": { "open": "/*", "close": "*/" }
  }
}
```

With this configuration:

```o
define total = 1 plus 2;
where (total == 3) {
    say total;
}
```

Mappings in `keywords`, `operators`, `comparison`, and `conditionals` are
objects whose keys are canonical token spellings and whose values are arrays
of aliases. Type aliases in the syntax configuration go under
`variables.types`. All these sections use the compiler's canonical token map;
the section names are organizational rather than separate grammars. This is
distinct from an O `type` declaration.

Unknown canonical keys, values of the wrong shape, and non-string alias entries
are ignored. The configuration root must be a JSON object; a missing or invalid
explicit configuration is an error. Empty comment delimiters are ignored.

An alias can be a word, a phrase, or a symbol. Word phrases are normalized for
whitespace when registered; matching in source uses spaces or tabs between
words and prefers the longest matching phrase. Aliases are case-sensitive.
Multi-character symbol matches prefer longer spellings, subject to built-in
operator precedence in the lexer. Phrase aliases should not cross lines.

## Built-in tokens

These are registered even when no configuration file is found:

```text
set function while for print input wait include namespace use type return
if else match default class singleton new this true false null public protected private extends
integer float string boolean array object
```

Core operators are `+ - * / ++ -- = == != === !== < > <= >= ! && || ?? =>`
and `.`. The lexer also recognizes `+= -= *= /=`, `?`, `:`, punctuation,
and the null predicates `is null` and `is not null`. Operators and
punctuation are explained in [language.md](language.md).

## Repository-provided aliases

The checked-in [config.json](../config.json) additionally provides:

| Canonical token | Aliases |
| --- | --- |
| `set` | `let`, `define`, `def` |
| `function` | `func`, `procedure`, `method` |
| `while` | `until` |
| `for` | `foreach`, `loop` |
| `print` | `say`, `output` |
| `input` | `inp`, `read`, `ask` |
| `wait` | `pause`, `sleep` |
| `integer` | `int`, `number` |
| `float` | `decimal`, `real` |
| `string` | `str`, `text` |
| `boolean` | `bool`, `flag` |
| `array` | `list`, `arr` |
| `object` | `dict`, `map` |
| `null` | `none`, `nil`, `empty` |
| `+` / `-` | `plus`, `add` / `minus`, `take` |
| `*` / `/` | `multiple`, `times` / `divide` |
| `++` / `--` | `increment` / `decrement` |
| `=` / `.` | `equals`, `equal`, `as` / `->` |
| `==` / `!=` | `is` / `is not` |
| `===` / `!==` | `strictly is` / `strictly is not` |
| `>` / `<` | `greater than`, `gt` / `less than`, `lt` |
| `>=` / `<=` | `greater than or equal`, `gte` / `less than or equal`, `lte` |
| `if` / `else` / `!` | `where` / `otherwise` / `not` |

`strictly is not` is spelled that way in the checked-in configuration.
`until` is an alias for `while`, not a negated loop. These aliases are not
available when using a different configuration unless that configuration
defines them.

## Comments

The defaults are `//` to the end of the line and `/* ... */` for a block.
Set `comments.line`, `comments.block.open`, and `comments.block.close` to
change them. Configured delimiters replace the corresponding defaults.
Block comments do not nest. Comments are recognized before other tokens;
choose delimiters that do not conflict with operators.
