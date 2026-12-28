# Project overview

The goal of this project is to create a new hackable programming language. users can add their own keywords to help make the language theirs.

This language will need to be compiled in order to be able to look up the keywords. While the language will have base keywords for everything, the language will also have a json file used to define other keywords.

for example:

`if (a = b)` could also be `if (a equals b)` or `if (a eq b)` or even `if (a is b)`

See LANGUAGE_SPECIFICATION.md for more details.

A config.json file is used for developers to add new definitions to keywords (refer to the config.json for examples)

The language is being developed for allowing developer to change a language in a way that makes the most sense to them.

## Running the Compiler

See [README.md](./README.md) for full build and CLI instructions. Quick start:

```bash
make
./bin/oc examples/basic.o -o basic
./basic Aaron
```

