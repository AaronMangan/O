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
    '    count -= 1; count increase by 2; count decrease by 1;',
    '    print count(items); print items.count();',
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
  for (const name of ['count', 'inArray', 'mergeArrays', 'splitArray', 'toJson']) {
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
  for (const symbol of ['?', ':', '+=', '-=']) {
    expect(has(result, symbol, 'operator'), `Missing operator ${symbol}`);
  }
  for (const alias of ['increase by', 'decrease by']) {
    expect(has(tokens(`value ${alias} 1;`, null), alias, 'operator'),
      `Missing compound assignment alias ${alias}`);
  }
  expect(result.filter((token) => token.text === 'count' &&
    token.modifiers.includes('defaultLibrary')).length === 1,
  'Array methods must not be marked as built-in functions');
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
    operators: { '=>': ['yields'], '+': ['+='], '+=': ['grow by'], '-=': ['shrink by'] },
  });
  const aliases = tokens([
    'scope Demo;',
    'import Module;',
    'alias Name = integer;',
    'class Child inherits Parent { guarded routine integer run() {} }',
    'choose (1) { 1 yields inArray(1, []), otherwise yields 0 }',
    'value += 1;',
    'value grow by 2; value shrink by 1;',
  ].join('\n'), config);
  for (const keyword of ['scope', 'import', 'alias', 'inherits', 'guarded', 'routine', 'choose', 'otherwise']) {
    expect(has(aliases, keyword, 'keyword'), `Missing alias ${keyword}`);
  }
  expect(has(aliases, 'run', 'function', 'declaration'), 'Aliased typed declaration missing');
  expect(has(aliases, 'yields', 'operator'), 'Arrow alias missing');
  expect(has(aliases, '+=', 'operator'), 'Compound operator should be one token');
  for (const alias of ['grow by', 'shrink by']) {
    expect(has(aliases, alias, 'operator'), `Missing compound operator alias ${alias}`);
  }
  const symbolAliases = tokens('? "hello";', JSON.stringify({ keywords: { print: ['?'] } }));
  expect(has(symbolAliases, '?', 'function', 'defaultLibrary'),
    'Single-character keyword aliases must take precedence over punctuation');
  const memberCall = tokens('item->toJson();', JSON.stringify({ operators: { '.': ['->'] } }));
  expect(!has(memberCall, 'toJson', 'function', 'defaultLibrary'),
    'Member calls through aliases must not be marked as built-ins');
  expect(!has(tokens('items->count();', JSON.stringify({ operators: { '.': ['->'] } })),
    'count', 'function', 'defaultLibrary'),
  'Array methods through aliases must not be marked as built-ins');
  expect(has(tokens('function count() {}', null), 'count', 'function', 'declaration'),
    'A count function declaration must not be marked as a built-in call');
  expect(!has(tokens('"count(items)"; // count(items)', null), 'count', 'function', 'defaultLibrary'),
    'Count in strings and comments must not be marked as a built-in call');
  expect(has(tokens('print `@{count(items)}`;', null), 'count', 'function', 'defaultLibrary'),
    'Count in interpolation should be highlighted');
  expect(has(tokens('print `@{toJson(items)}`;', null), 'toJson', 'function', 'defaultLibrary'),
    'Built-in calls in interpolation should be highlighted');

  const singleton = tokens([
    'singleton class AppEnvironment {',
    '  function constructor() {}',
    '}',
    'AppEnvironment env = new AppEnvironment();',
    'string message = "singleton"; // singleton',
    'integer singletonValue = 1;',
  ].join('\n'), null);
  expect(singleton.filter((token) => token.text === 'singleton').length === 1 &&
    has(singleton, 'singleton', 'keyword', 'declaration'),
  'Singleton must be a declaration keyword outside strings and comments');
  expect(has(singleton, 'AppEnvironment', 'class', 'declaration') &&
    singleton.some((token) => token.text === 'AppEnvironment' &&
      token.type === 'class' && token.modifiers.length === 0),
  'Singleton class declarations and construction should retain class highlighting');
  expect(!singleton.some((token) => token.text === 'singletonValue' && token.type === 'keyword'),
    'Identifiers starting with singleton must not be keywords');

  const singletonAlias = tokens('one and only class Settings {}',
    JSON.stringify({ keywords: { singleton: ['one and only'] } }));
  expect(has(singletonAlias, 'one and only', 'keyword', 'declaration') &&
    has(singletonAlias, 'Settings', 'class', 'declaration'),
  'Configured singleton aliases should retain declaration highlighting');

  const grammar = typeof require === 'function'
    ? require('../syntaxes/o.tmLanguage.json')
    : JSON.parse(readFile('extension/syntaxes/o.tmLanguage.json'));
  const patterns = grammar.repository.operators.patterns;
  for (const [symbol, scope] of [
    ['=>', 'keyword.operator.assignment.o'],
    ['+=', 'keyword.operator.assignment.o'],
    ['-=', 'keyword.operator.assignment.o'],
    ['increase by', 'keyword.operator.assignment.o'],
    ['decrease by', 'keyword.operator.assignment.o'],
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
  const declarationKeywords = new RegExp(grammar.repository.keywords.patterns[1].match);
  const singletonClass = new RegExp(grammar.repository.declarations.patterns[0].match);
  const classMatch = singletonClass.exec('singleton class AppEnvironment {}');
  expect(declarationKeywords.test('singleton') && !declarationKeywords.test('singletonValue') &&
    classMatch && classMatch[1] === 'class' && classMatch[2] === 'AppEnvironment',
  'Singleton and its class declaration need TextMate highlighting');
  const builtins = new RegExp(grammar.repository['builtin-functions'].patterns[0].match);
  expect(builtins.test('count(items)') && builtins.test('a>count(items)') &&
    builtins.test('inArray(value, items)') &&
    !builtins.test('items.count()') && !builtins.test('items->count()') &&
    !builtins.test('object.toJson()'),
    'TextMate built-in function scope incorrect');
  const calls = new RegExp(grammar.repository.calls.patterns[0].match);
  expect(calls.test('random(0, 3)') && calls.test('o_math_random(0, 3)'),
    'Math calls should retain function highlighting');

  if (typeof console !== 'undefined') console.log('PASS: extension tokenizer');
  else print('PASS: extension tokenizer');
})();
