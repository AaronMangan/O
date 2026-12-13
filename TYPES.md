# Variable Types

`string` - character/s, alphebetic, symbol and numbers can be strings
`integer` - numeric characters to create integers
`float` - for numbers with decimals
`boolean` - for true and false
`array` - for holding multiple values of different type
`object` this is used to represent classes

## Nullable Types (`type?`)

Append `?` to any type (e.g. `integer?`, `float?`, `string?`, `boolean?`, `array?`, `Invoice?`) to allow `null` values:

```o
integer? count = null;
string? name = null;

if (count is null) {
    print count ?? 0;
}
```

Assigning a nullable value (such as `integer?`) directly to a non-nullable variable (`integer`) is rejected at compile time.