# O Language VS Code Extension

Provides syntax highlighting and language configuration (comments, brackets, auto-closing pairs) for the **O** programming language (`.o` files).

It also reads your workspace's `config.json` (and watches it for changes) to dynamically apply custom keyword, type, operator, and comment aliases to code highlighting via semantic tokens.

## Installing Locally

Symlink the `extension` folder into your VS Code extensions directory:

```bash
ln -s "$(pwd)/extension" ~/.vscode/extensions/o-language
```

Then reload VS Code (`Developer: Reload Window`).

Or open the `extension/` folder in VS Code and press `F5` to launch an Extension Development Host window.
