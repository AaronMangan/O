'use strict';

(() => {
  const { parseConfigJson, tokenizeDocument } =
    typeof require === 'function' ? require('../tokenizer') : module.exports;

  function tokens(source, config) {
    const lines = source.split('\n');
    return tokenizeDocument(source, parseConfigJson(config)).map((token) => ({
      text: lines[token.line].slice(token.start, token.start + token.length),
      type: token.tokenType,
      modifiers: token.tokenModifiers,
    }));
  }

  function expect(condition, message) {
    if (!condition) throw new Error(message);
  }

  function has(result, text, type, modifier) {
    return result.some((token) => token.text === text && token.type === type &&
      (!modifier || token.modifiers.includes(modifier)));
  }

  const source = [
    'namespace Demo;',
    'use Lib.Math;',
    'type Choice = integer;',
    'class Panel extends Parent {',
    '  protected function string? render(integer count = 1) {',
    '    match (count) { 1 => toJson(mergeArrays([], [])), default => {} }',
    '    foreach (items as key => value) { count += 1; }',
    '    return count > 0 ? splitArray(items, count) : inArray(count, items);',
    '  }',
    '}',
    'function string toJson(string value) { return value; }',
    'object.toJson();',
    'string literal = "inArray(items)"; // mergeArrays()',
  ].join('\n');
  const result = tokens(source, JSON.stringify({
    keywords: { for: ['foreach'] },
    operators: { '=': ['as'] },
  }));
  for (const keyword of ['namespace', 'use', 'type', 'extends', 'protected', 'match', 'default']) {
    expect(has(result, keyword, 'keyword'), `Missing keyword ${keyword}`);
  }
  for (const name of ['inArray', 'mergeArrays', 'splitArray', 'toJson']) {
    expect(has(result, name, 'function', 'defaultLibrary'), `Missing built-in call ${name}`);
  }
  expect(has(result, 'render', 'function', 'declaration'), 'Typed function declaration missing');
  expect(has(result, 'toJson', 'function', 'declaration'), 'Shadowing declaration missing');
  expect(has(tokens('function unfinished', null), 'unfinished', 'function', 'declaration'),
    'Incomplete declarations should still be highlighted');
  expect(result.filter((token) => token.text === 'toJson' &&
    token.modifiers.includes('defaultLibrary')).length === 1,
  'Method calls and declarations must not be marked as built-ins');
  expect(result.filter((token) => token.text === '=>').length === 3, 'Match or foreach arrow missing');
  for (const symbol of ['?', ':', '+=']) {
    expect(has(result, symbol, 'operator'), `Missing operator ${symbol}`);
  }
  for (const name of ['inArray', 'mergeArrays']) {
    expect(result.filter((token) => token.text === name &&
      token.modifiers.includes('defaultLibrary')).length === 1,
    `Unexpected built-in token in string or comment: ${name}`);
  }

  const config = JSON.stringify({
    keywords: {
      match: ['choose'],
      default: ['otherwise'],
      namespace: ['scope'],
      use: ['import'],
      type: ['alias'],
      extends: ['inherits'],
      protected: ['guarded'],
      function: ['routine'],
    },
    operators: { '=>': ['yields'], '+': ['+='] },
  });
  const aliases = tokens([
    'scope Demo;',
    'import Module;',
    'alias Name = integer;',
    'class Child inherits Parent { guarded routine integer run() {} }',
    'choose (1) { 1 yields inArray(1, []), otherwise yields 0 }',
    'value += 1;',
  ].join('\n'), config);
  for (const keyword of ['scope', 'import', 'alias', 'inherits', 'guarded', 'routine', 'choose', 'otherwise']) {
    expect(has(aliases, keyword, 'keyword'), `Missing alias ${keyword}`);
  }
  expect(has(aliases, 'run', 'function', 'declaration'), 'Aliased typed declaration missing');
  expect(has(aliases, 'yields', 'operator'), 'Arrow alias missing');
  expect(has(aliases, '+=', 'operator'), 'Compound operator should be one token');
  const symbolAliases = tokens('? "hello";', JSON.stringify({ keywords: { print: ['?'] } }));
  expect(has(symbolAliases, '?', 'function', 'defaultLibrary'),
    'Single-character keyword aliases must take precedence over punctuation');
  const memberCall = tokens('item->toJson();', JSON.stringify({ operators: { '.': ['->'] } }));
  expect(!has(memberCall, 'toJson', 'function', 'defaultLibrary'),
    'Member calls through aliases must not be marked as built-ins');
  expect(has(tokens('print `@{toJson(items)}`;', null), 'toJson', 'function', 'defaultLibrary'),
    'Built-in calls in interpolation should be highlighted');

  const grammar = typeof require === 'function'
    ? require('../syntaxes/o.tmLanguage.json')
    : JSON.parse(readFile('extension/syntaxes/o.tmLanguage.json'));
  const patterns = grammar.repository.operators.patterns;
  for (const [symbol, scope] of [
    ['=>', 'keyword.operator.assignment.o'],
    ['+=', 'keyword.operator.assignment.o'],
    ['++', 'keyword.operator.arithmetic.o'],
    ['>=', 'keyword.operator.comparison.o'],
    ['??', 'keyword.operator.ternary.o'],
  ]) {
    const pattern = patterns.find((entry) => new RegExp(`^(?:${entry.match})`).test(symbol));
    const match = pattern && new RegExp(`^(?:${pattern.match})`).exec(symbol);
    expect(pattern && pattern.name === scope && match[0] === symbol,
      `Incorrect TextMate operator scope for ${symbol}`);
  }
  const declaration = grammar.repository.declarations.patterns[1].match;
  const typed = new RegExp(declaration).exec('function string? render(integer n)');
  const inferred = new RegExp(declaration).exec('function run()');
  expect(typed && typed[2] === 'string?' && typed[3] === 'render',
    'Typed TextMate declaration incorrect');
  expect(inferred && !inferred[2] && inferred[3] === 'run',
    'Inferred TextMate declaration incorrect');
  const builtins = new RegExp(grammar.repository['builtin-functions'].patterns[0].match);
  expect(builtins.test('inArray(value, items)') && !builtins.test('object.toJson()'),
    'TextMate built-in function scope incorrect');
  const calls = new RegExp(grammar.repository.calls.patterns[0].match);
  expect(calls.test('random(0, 3)') && calls.test('o_math_random(0, 3)'),
    'Math calls should retain function highlighting');

  if (typeof console !== 'undefined') console.log('PASS: extension tokenizer');
  else print('PASS: extension tokenizer');
})();
