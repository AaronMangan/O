'use strict';

const fs = require('fs');
const path = require('path');
const vscode = require('vscode');
const {
  TOKEN_TYPES,
  TOKEN_MODIFIERS,
  parseConfigJson,
  tokenizeDocument,
} = require('./tokenizer');

const legend = new vscode.SemanticTokensLegend(TOKEN_TYPES, TOKEN_MODIFIERS);

function findConfigPath(document) {
  const wsFolder = vscode.workspace.getWorkspaceFolder(document.uri);
  const wsRoot = wsFolder ? wsFolder.uri.fsPath : null;

  if (document.uri.scheme === 'file') {
    let dir = path.dirname(document.uri.fsPath);
    while (true) {
      const candidate = path.join(dir, 'config.json');
      if (fs.existsSync(candidate)) {
        return candidate;
      }
      if (wsRoot && dir === wsRoot) {
        break;
      }
      const parent = path.dirname(dir);
      if (parent === dir) {
        break;
      }
      dir = parent;
    }
  }

  if (vscode.workspace.workspaceFolders) {
    for (const folder of vscode.workspace.workspaceFolders) {
      const candidate = path.join(folder.uri.fsPath, 'config.json');
      if (fs.existsSync(candidate)) {
        return candidate;
      }
    }
  }

  return null;
}

function isConfigJsonDocument(doc) {
  return path.basename(doc.uri.fsPath || doc.fileName || '') === 'config.json';
}

function activate(context) {
  const configCache = new Map();
  const defaultConfig = parseConfigJson(null);
  const changeEmitter = new vscode.EventEmitter();

  function getConfigForDocument(document) {
    const configPath = findConfigPath(document);
    if (!configPath) {
      return defaultConfig;
    }

    const openDoc = vscode.workspace.textDocuments.find(
      (doc) => doc.uri.scheme === 'file' && doc.uri.fsPath === configPath
    );
    if (openDoc && openDoc.isDirty) {
      return parseConfigJson(openDoc.getText());
    }

    if (configCache.has(configPath)) {
      return configCache.get(configPath);
    }

    try {
      const raw = fs.readFileSync(configPath, 'utf8');
      const parsed = parseConfigJson(raw);
      configCache.set(configPath, parsed);
      return parsed;
    } catch {
      return defaultConfig;
    }
  }

  function invalidateAndRefresh(uri) {
    if (uri && uri.fsPath) {
      configCache.delete(uri.fsPath);
    } else {
      configCache.clear();
    }
    changeEmitter.fire();
  }

  const watcher = vscode.workspace.createFileSystemWatcher('**/config.json');
  watcher.onDidCreate((uri) => invalidateAndRefresh(uri), null, context.subscriptions);
  watcher.onDidChange((uri) => invalidateAndRefresh(uri), null, context.subscriptions);
  watcher.onDidDelete((uri) => invalidateAndRefresh(uri), null, context.subscriptions);
  context.subscriptions.push(watcher);

  context.subscriptions.push(
    vscode.workspace.onDidChangeTextDocument((event) => {
      if (isConfigJsonDocument(event.document)) {
        invalidateAndRefresh(event.document.uri);
      }
    })
  );

  context.subscriptions.push(
    vscode.workspace.onDidSaveTextDocument((doc) => {
      if (isConfigJsonDocument(doc)) {
        invalidateAndRefresh(doc.uri);
      }
    })
  );

  const provider = {
    onDidChangeSemanticTokens: changeEmitter.event,
    provideDocumentSemanticTokens(document) {
      const config = getConfigForDocument(document);
      const tokens = tokenizeDocument(document.getText(), config);
      const builder = new vscode.SemanticTokensBuilder(legend);

      for (const tok of tokens) {
        builder.push(
          tok.line,
          tok.start,
          tok.length,
          TOKEN_TYPES.indexOf(tok.tokenType),
          encodeModifiers(tok.tokenModifiers)
        );
      }

      return builder.build();
    },
  };

  context.subscriptions.push(
    vscode.languages.registerDocumentSemanticTokensProvider(
      { language: 'o' },
      provider,
      legend
    )
  );
  context.subscriptions.push(changeEmitter);
}

function encodeModifiers(modifiers) {
  let mask = 0;
  for (const mod of modifiers) {
    const idx = TOKEN_MODIFIERS.indexOf(mod);
    if (idx !== -1) {
      mask |= 1 << idx;
    }
  }
  return mask;
}

function deactivate() {}

module.exports = {
  activate,
  deactivate,
};
