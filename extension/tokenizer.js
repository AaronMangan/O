'use strict';

const TOKEN_TYPES = [
  'keyword',
  'type',
  'function',
  'operator',
  'comment',
  'class',
  'variable',
];

const TOKEN_MODIFIERS = [
  'declaration',
  'defaultLibrary',
  'readonly',
];

const CANONICAL_STYLES = {
  // Control keywords
  if: { tokenType: 'keyword', tokenModifiers: [] },
  else: { tokenType: 'keyword', tokenModifiers: [] },
  while: { tokenType: 'keyword', tokenModifiers: [] },
  for: { tokenType: 'keyword', tokenModifiers: [] },
  match: { tokenType: 'keyword', tokenModifiers: [] },
  default: { tokenType: 'keyword', tokenModifiers: [] },
  return: { tokenType: 'keyword', tokenModifiers: [] },
  try: { tokenType: 'keyword', tokenModifiers: [] },
  catch: { tokenType: 'keyword', tokenModifiers: [] },
  finally: { tokenType: 'keyword', tokenModifiers: [] },
  throw: { tokenType: 'keyword', tokenModifiers: [] },
  include: { tokenType: 'keyword', tokenModifiers: [] },
  namespace: { tokenType: 'keyword', tokenModifiers: [] },
  use: { tokenType: 'keyword', tokenModifiers: [] },

  // Declaration keywords
  set: { tokenType: 'keyword', tokenModifiers: ['declaration'] },
  type: { tokenType: 'keyword', tokenModifiers: ['declaration'] },
  function: { tokenType: 'keyword', tokenModifiers: ['declaration'] },
  class: { tokenType: 'keyword', tokenModifiers: ['declaration'] },
  singleton: { tokenType: 'keyword', tokenModifiers: ['declaration'] },
  extends: { tokenType: 'keyword', tokenModifiers: ['declaration'] },
  new: { tokenType: 'keyword', tokenModifiers: ['declaration'] },
  public: { tokenType: 'keyword', tokenModifiers: ['declaration'] },
  protected: { tokenType: 'keyword', tokenModifiers: ['declaration'] },
  private: { tokenType: 'keyword', tokenModifiers: ['declaration'] },

  // Built-in functions / statements
  print: { tokenType: 'function', tokenModifiers: ['defaultLibrary'] },
  input: { tokenType: 'function', tokenModifiers: ['defaultLibrary'] },
  wait: { tokenType: 'function', tokenModifiers: ['defaultLibrary'] },

  // Constants & special variables
  true: { tokenType: 'keyword', tokenModifiers: ['readonly'] },
  false: { tokenType: 'keyword', tokenModifiers: ['readonly'] },
  null: { tokenType: 'keyword', tokenModifiers: ['readonly'] },
  this: { tokenType: 'variable', tokenModifiers: ['readonly', 'defaultLibrary'] },

  // Types
  integer: { tokenType: 'type', tokenModifiers: [] },
  float: { tokenType: 'type', tokenModifiers: [] },
  string: { tokenType: 'type', tokenModifiers: [] },
  boolean: { tokenType: 'type', tokenModifiers: [] },
  array: { tokenType: 'type', tokenModifiers: [] },
  object: { tokenType: 'type', tokenModifiers: [] },
  void: { tokenType: 'type', tokenModifiers: [] },

  // Operators
  '+': { tokenType: 'operator', tokenModifiers: [] },
  '-': { tokenType: 'operator', tokenModifiers: [] },
  '*': { tokenType: 'operator', tokenModifiers: [] },
  '/': { tokenType: 'operator', tokenModifiers: [] },
  '++': { tokenType: 'operator', tokenModifiers: [] },
  '--': { tokenType: 'operator', tokenModifiers: [] },
  '+=': { tokenType: 'operator', tokenModifiers: [] },
  '-=': { tokenType: 'operator', tokenModifiers: [] },
  '=': { tokenType: 'operator', tokenModifiers: [] },
  '==': { tokenType: 'operator', tokenModifiers: [] },
  '!=': { tokenType: 'operator', tokenModifiers: [] },
  '===': { tokenType: 'operator', tokenModifiers: [] },
  '!==': { tokenType: 'operator', tokenModifiers: [] },
  '<': { tokenType: 'operator', tokenModifiers: [] },
  '>': { tokenType: 'operator', tokenModifiers: [] },
  '<=': { tokenType: 'operator', tokenModifiers: [] },
  '>=': { tokenType: 'operator', tokenModifiers: [] },
  '!': { tokenType: 'operator', tokenModifiers: [] },
  '&&': { tokenType: 'operator', tokenModifiers: [] },
  '||': { tokenType: 'operator', tokenModifiers: [] },
  '??': { tokenType: 'operator', tokenModifiers: [] },
  '=>': { tokenType: 'operator', tokenModifiers: [] },
  'is null': { tokenType: 'operator', tokenModifiers: [] },
  'is not null': { tokenType: 'operator', tokenModifiers: [] },
  '.': { tokenType: 'operator', tokenModifiers: [] },
};

const BUILTIN_FUNCTIONS = new Set(['count', 'inArray', 'mergeArrays', 'splitArray', 'toJson']);
const FIXED_SYMBOLS = [
  '===', '!==', '=>', '==', '!=', '<=', '>=', '++', '--',
  '+=', '-=', '*=', '/=', '&&', '||', '??', '?', ':',
];

function normalizePhrase(raw) {
  return String(raw).trim().replace(/\s+/g, ' ');
}

function isWordPhrase(s) {
  return /^[A-Za-z_][A-Za-z0-9_ ]*$/.test(s);
}

function isWordStart(ch) {
  return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch === '_';
}

function isWordChar(ch) {
  return isWordStart(ch) || (ch >= '0' && ch <= '9');
}

function createDefaultConfig() {
  const wordAliases = new Map();
  const symbolAliases = new Map();
  let maxAliasWords = 1;

  function registerAlias(rawAlias, canonical) {
    const style = CANONICAL_STYLES[canonical];
    if (!style) return;
    const alias = normalizePhrase(rawAlias);
    if (!alias) return;

    const entry = {
      canonical,
      tokenType: style.tokenType,
      tokenModifiers: style.tokenModifiers,
    };

    if (isWordPhrase(alias)) {
      wordAliases.set(alias, entry);
      const wordCount = alias.split(' ').length;
      if (wordCount > maxAliasWords) {
        maxAliasWords = wordCount;
      }
    } else {
      symbolAliases.set(alias, entry);
    }
  }

  for (const canonical of Object.keys(CANONICAL_STYLES)) {
    registerAlias(canonical, canonical);
  }
  registerAlias('increase by', '+=');
  registerAlias('decrease by', '-=');

  return {
    lineComment: '//',
    blockCommentOpen: '/*',
    blockCommentClose: '*/',
    wordAliases,
    symbolAliases,
    symbolList: [],
    get maxAliasWords() {
      return maxAliasWords;
    },
    registerAlias,
    finalize() {
      for (const symbol of FIXED_SYMBOLS) {
        if (symbol.length === 1 && this.symbolAliases.has(symbol)) continue;
        this.symbolAliases.set(symbol, {
          canonical: symbol,
          tokenType: 'operator',
          tokenModifiers: [],
        });
      }
      this.symbolList = Array.from(this.symbolAliases.keys()).sort(
        (a, b) => b.length - a.length
      );
    },
  };
}

function parseConfigJson(jsonText) {
  const cfg = createDefaultConfig();
  if (!jsonText) {
    cfg.finalize();
    return cfg;
  }

  let root;
  try {
    root = JSON.parse(jsonText);
  } catch {
    cfg.finalize();
    return cfg;
  }

  if (!root || typeof root !== 'object' || Array.isArray(root)) {
    cfg.finalize();
    return cfg;
  }

  function loadSection(sectionObj) {
    if (!sectionObj || typeof sectionObj !== 'object' || Array.isArray(sectionObj)) {
      return;
    }
    for (const [canonical, aliases] of Object.entries(sectionObj)) {
      if (!CANONICAL_STYLES[canonical] || !Array.isArray(aliases)) continue;
      for (const alias of aliases) {
        if (typeof alias === 'string') {
          cfg.registerAlias(alias, canonical);
        }
      }
    }
  }

  loadSection(root.keywords);
  loadSection(root.operators);
  loadSection(root.comparison);
  loadSection(root.conditionals);

  if (root.variables && typeof root.variables === 'object') {
    loadSection(root.variables.types);
  }

  if (root.comments && typeof root.comments === 'object') {
    if (typeof root.comments.line === 'string' && root.comments.line.length > 0) {
      cfg.lineComment = root.comments.line;
    }
    if (root.comments.block && typeof root.comments.block === 'object') {
      if (
        typeof root.comments.block.open === 'string' &&
        root.comments.block.open.length > 0
      ) {
        cfg.blockCommentOpen = root.comments.block.open;
      }
      if (
        typeof root.comments.block.close === 'string' &&
        root.comments.block.close.length > 0
      ) {
        cfg.blockCommentClose = root.comments.block.close;
      }
    }
  }

  cfg.finalize();
  return cfg;
}

function collectWordsOnLine(line, startIdx, maxWords) {
  const words = [];
  let idx = startIdx;

  while (words.length < maxWords && idx < line.length) {
    if (!isWordStart(line[idx])) break;
    const wordStart = idx;
    idx++;
    while (idx < line.length && isWordChar(line[idx])) {
      idx++;
    }
    words.push({
      text: line.slice(wordStart, idx),
      start: wordStart,
      end: idx,
    });

    // Skip spaces/tabs between words for multi-word aliases
    while (idx < line.length && (line[idx] === ' ' || line[idx] === '\t')) {
      idx++;
    }
  }

  return words;
}

function tokenizeDocument(text, config) {
  const tokens = [];
  const lines = text.split('\n');
  const customLineComment = config.lineComment !== '//';
  const customBlockComment =
    config.blockCommentOpen !== '/*' || config.blockCommentClose !== '*/';

  let inBlockComment = false;
  let inStringQuote = null;
  let pausedStringQuote = null;
  let interpBraceDepth = 0;
  let prevCanonical = null;
  let pendingFunctionName = false;

  for (let lineIdx = 0; lineIdx < lines.length; lineIdx++) {
    const rawLine = lines[lineIdx];
    const line = rawLine.endsWith('\r') ? rawLine.slice(0, -1) : rawLine;
    let i = 0;

    if (inBlockComment) {
      const closeIdx = line.indexOf(config.blockCommentClose, i);
      if (closeIdx === -1) {
        if (customBlockComment && line.length > 0) {
          tokens.push({
            line: lineIdx,
            start: 0,
            length: line.length,
            tokenType: 'comment',
            tokenModifiers: [],
          });
        }
        continue;
      }
      const end = closeIdx + config.blockCommentClose.length;
      if (customBlockComment && end > 0) {
        tokens.push({
          line: lineIdx,
          start: 0,
          length: end,
          tokenType: 'comment',
          tokenModifiers: [],
        });
      }
      inBlockComment = false;
      i = end;
    }

    while (i < line.length) {
      if (inStringQuote !== null) {
        if (line[i] === '\\') {
          i += 2;
          continue;
        }
        if (inStringQuote !== '"' && line.startsWith('@{', i)) {
          pausedStringQuote = inStringQuote;
          inStringQuote = null;
          interpBraceDepth = 1;
          prevCanonical = null;
          i += 2;
          continue;
        }
        if (line[i] === inStringQuote) {
          inStringQuote = null;
        }
        i++;
        continue;
      }

      if (line.startsWith(config.lineComment, i)) {
        if (customLineComment && line.length > i) {
          tokens.push({
            line: lineIdx,
            start: i,
            length: line.length - i,
            tokenType: 'comment',
            tokenModifiers: [],
          });
        }
        break;
      }

      if (line.startsWith(config.blockCommentOpen, i)) {
        const searchFrom = i + config.blockCommentOpen.length;
        const closeIdx = line.indexOf(config.blockCommentClose, searchFrom);
        if (closeIdx === -1) {
          if (customBlockComment && line.length > i) {
            tokens.push({
              line: lineIdx,
              start: i,
              length: line.length - i,
              tokenType: 'comment',
              tokenModifiers: [],
            });
          }
          inBlockComment = true;
          break;
        }
        const end = closeIdx + config.blockCommentClose.length;
        if (customBlockComment) {
          tokens.push({
            line: lineIdx,
            start: i,
            length: end - i,
            tokenType: 'comment',
            tokenModifiers: [],
          });
        }
        i = end;
        continue;
      }

      const ch = line[i];

      if (ch === '"' || ch === "'" || ch === '`') {
        inStringQuote = ch;
        prevCanonical = null;
        i++;
        continue;
      }

      if (interpBraceDepth > 0) {
        if (ch === '{') {
          interpBraceDepth++;
          prevCanonical = null;
          i++;
          continue;
        }
        if (ch === '}') {
          interpBraceDepth--;
          prevCanonical = null;
          if (interpBraceDepth === 0) {
            inStringQuote = pausedStringQuote;
            pausedStringQuote = null;
          }
          i++;
          continue;
        }
      }

      if (ch === ' ' || ch === '\t') {
        i++;
        continue;
      }

      if (ch >= '0' && ch <= '9') {
        i++;
        while (i < line.length && line[i] >= '0' && line[i] <= '9') {
          i++;
        }
        if (
          i < line.length &&
          line[i] === '.' &&
          i + 1 < line.length &&
          line[i + 1] >= '0' &&
          line[i + 1] <= '9'
        ) {
          i++;
          while (i < line.length && line[i] >= '0' && line[i] <= '9') {
            i++;
          }
        }
        prevCanonical = null;
        continue;
      }

      if (isWordStart(ch)) {
        const words = collectWordsOnLine(line, i, config.maxAliasWords);
        let matched = false;

        for (let count = words.length; count >= 1; count--) {
          const phrase = words
            .slice(0, count)
            .map((w) => w.text)
            .join(' ');
          const entry = config.wordAliases.get(phrase);
          if (entry) {
            const first = words[0];
            const last = words[count - 1];
            tokens.push({
              line: lineIdx,
              start: first.start,
              length: last.end - first.start,
              tokenType: entry.tokenType,
              tokenModifiers: entry.tokenModifiers,
            });
            prevCanonical = entry.canonical;
            if (entry.canonical === 'function') pendingFunctionName = true;
            i = last.end;
            matched = true;
            break;
          }
        }

        if (!matched) {
          const first = words[0];
          const isCall = /^\s*\(/.test(line.slice(first.end));
          const isDeclaration = pendingFunctionName &&
            (isCall || /^\s*$/.test(line.slice(first.end)));
          if (isDeclaration) {
            tokens.push({
              line: lineIdx,
              start: first.start,
              length: first.end - first.start,
              tokenType: 'function',
              tokenModifiers: ['declaration'],
            });
            pendingFunctionName = false;
          } else if (isCall && prevCanonical !== '.' &&
                     BUILTIN_FUNCTIONS.has(first.text)) {
            tokens.push({
              line: lineIdx,
              start: first.start,
              length: first.end - first.start,
              tokenType: 'function',
              tokenModifiers: ['defaultLibrary'],
            });
          } else if (prevCanonical === 'class') {
            tokens.push({
              line: lineIdx,
              start: first.start,
              length: first.end - first.start,
              tokenType: 'class',
              tokenModifiers: ['declaration'],
            });
          } else if (prevCanonical === 'new') {
            tokens.push({
              line: lineIdx,
              start: first.start,
              length: first.end - first.start,
              tokenType: 'class',
              tokenModifiers: [],
            });
          }
          prevCanonical = null;
          i = first.end;
        }
        continue;
      }

      let matchedSymbol = false;
      for (const sym of config.symbolList) {
        if (line.startsWith(sym, i)) {
          const entry = config.symbolAliases.get(sym);
          tokens.push({
            line: lineIdx,
            start: i,
            length: sym.length,
            tokenType: entry.tokenType,
            tokenModifiers: entry.tokenModifiers,
          });
          prevCanonical = entry.canonical;
          i += sym.length;
          matchedSymbol = true;
          break;
        }
      }
      if (matchedSymbol) continue;

      if (ch === '(' || ch === ';' || ch === '{' || ch === '}') {
        pendingFunctionName = false;
      }
      prevCanonical = null;
      i++;
    }
  }

  return tokens;
}

module.exports = {
  TOKEN_TYPES,
  TOKEN_MODIFIERS,
  parseConfigJson,
  tokenizeDocument,
};
