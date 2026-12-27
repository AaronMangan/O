#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

cat > "$tmp_dir/json_test.o" <<'EOF'
use Lib.Json;

function main() {
    set doc = parseJson('{"name":"Pika\\u0063hu","id":25,"nested":{"items":[true,null,-1,1.25,{"symbol":"\\uD83D\\uDE00"}]}}');
    print string(doc["name"]);
    print integer(doc["id"]);
    print doc["nested"]["items"][0];
    print doc["nested"]["items"][1] is null;
    print integer(doc["nested"]["items"][2]);
    print float(doc["nested"]["items"][3]);
    print string(doc["nested"]["items"][4]["symbol"]);
    print doc["absent"] is null;
    print parseJson("-9223372036854775808");
    print parseJson("false");
    print parseJson("null") is null;
    set values = Lib.Json.parseJson('[{"name":"first"},2]');
    print string(values[0]["name"]);
    print integer(values[1]);
    set sample = parseJson('{"name":"Pikachu","id":25,"types":["electric"]}');
    string name = string(sample["name"]);
    integer id = integer(sample["id"]);
    string kind = string(sample["types"][0]);
    print `@name (@id): @kind`;
}
EOF

cat > "$tmp_dir/invalid_json.o" <<'EOF'
use Lib.Json;

function main(string source) {
    set data = parseJson(source);
    print data;
}
EOF

cat > "$tmp_dir/json_array.o" <<'EOF'
use Lib.Json;

function main(string source) {
    array root = jsonToArray(source);
    integer i = 0;
    while (i < 51) {
        root = root[0];
        i++;
    }
    print root[0];
}
EOF

cat > "$tmp_dir/json_array_values.o" <<'EOF'
use Lib.Json;

function main() {
    array data = jsonToArray('{"results":[{"name":"pikachu"},{"name":"bulbasaur"}],"id":25}');
    array results = data["results"];
    foreach (results as item) {
        print string(item["name"]);
    }
    print integer(data["id"]);
    array numbers = Lib.Json.jsonToArray("[1,2]");
    print numbers.length();
    print integer(numbers[1]);
    print jsonToArray("[]").length();
    print jsonToArray("{}").length();
    set parsed = parseJson('{"results":[{"name":"charmander"}]}');
    array parsedResults = parsed["results"];
    print string(parsedResults[0]["name"]);
}
EOF

cat > "$tmp_dir/json_array_invalid.o" <<'EOF'
use Lib.Json;

function main(string source) {
    array result = jsonToArray(source);
    print result.length();
}
EOF

./bin/oc "$tmp_dir/json_test.o" -c config.json -o "$tmp_dir/json_test"
./bin/oc "$tmp_dir/invalid_json.o" -c config.json -o "$tmp_dir/invalid_json"
./bin/oc "$tmp_dir/json_array.o" -c config.json -o "$tmp_dir/json_array"
./bin/oc "$tmp_dir/json_array_values.o" -c config.json -o "$tmp_dir/json_array_values"
./bin/oc "$tmp_dir/json_array_invalid.o" -c config.json -o "$tmp_dir/json_array_invalid"
./bin/oc "$tmp_dir/json_array_values.o" -c config.json --emit-cpp -o "$tmp_dir/json_array_values.cpp"
"${CXX:-c++}" -std=c++17 "$tmp_dir/json_array_values.cpp" -o "$tmp_dir/emitted_array"
./bin/oc "$tmp_dir/json_test.o" -c config.json --emit-cpp -o "$tmp_dir/json_test.cpp"
"${CXX:-c++}" -std=c++17 "$tmp_dir/json_test.cpp" -o "$tmp_dir/emitted_json"
actual="$("$tmp_dir/json_test")"
expected=$'Pikachu\n25\ntrue\ntrue\n-1\n1.25\n\360\237\230\200\ntrue\n-9223372036854775808\nfalse\ntrue\nfirst\n2\nPikachu (25): electric'
if [ "$actual" != "$expected" ]; then
    printf 'FAIL: JSON parsing\nExpected: %s\nActual: %s\n' "$expected" "$actual"
    exit 1
fi
if [ "$("$tmp_dir/emitted_json")" != "$expected" ]; then
    echo "FAIL: emitted JSON C++ output differs"
    exit 1
fi
actual="$("$tmp_dir/json_array_values")"
if [ "$actual" != $'pikachu\nbulbasaur\n25\n2\n2\n0\n0\ncharmander' ]; then
    printf 'FAIL: JSON to array values: %s\n' "$actual"
    exit 1
fi
if [ "$("$tmp_dir/emitted_array")" != "$actual" ]; then
    echo "FAIL: emitted JSON-to-array C++ output differs"
    exit 1
fi

nested="7"
for ((i = 0; i < 52; i++)); do
    nested="[$nested]"
done
if [ "$("$tmp_dir/json_array" "$nested")" != "7" ]; then
    echo "FAIL: level 52 value was not converted"
    exit 1
fi
deep='{ "key" : [1, {"escaped":"a\\\"b"}] }'
nested="$deep"
for ((i = 0; i < 52; i++)); do
    nested="[$nested]"
done
if [ "$("$tmp_dir/json_array" "$nested")" != "$deep" ]; then
    echo "FAIL: level 53 container was not preserved as original JSON"
    exit 1
fi
deep='[1, {"key":"value"}]'
nested="$deep"
for ((i = 0; i < 52; i++)); do
    nested="[$nested]"
done
if [ "$("$tmp_dir/json_array" "$nested")" != "$deep" ]; then
    echo "FAIL: level 53 array was not preserved as original JSON"
    exit 1
fi
deep="0"
for ((i = 0; i < 150; i++)); do
    deep="[$deep]"
done
nested="$deep"
for ((i = 0; i < 52; i++)); do
    nested="[$nested]"
done
if [ "$("$tmp_dir/json_array" "$nested")" != "$deep" ]; then
    echo "FAIL: deeply nested JSON string was not preserved"
    exit 1
fi
for invalid in 'null' '42' '"value"' 'true' '[1,]' '{"x":1,"x":2}'; do
    if "$tmp_dir/json_array_invalid" "$invalid" >"$tmp_dir/invalid.out" 2>&1; then
        printf 'FAIL: invalid JSON-to-array input accepted: %s\n' "$invalid"
        exit 1
    fi
    if ! grep -Eq 'Invalid JSON|top-level object or array' "$tmp_dir/invalid.out"; then
        printf 'FAIL: missing JSON-to-array error: %s\n' "$invalid"
        cat "$tmp_dir/invalid.out"
        exit 1
    fi
done
deep='{"x":1,"x":2}'
for ((i = 0; i < 52; i++)); do
    deep="[$deep]"
done
if "$tmp_dir/json_array_invalid" "$deep" >"$tmp_dir/invalid.out" 2>&1 ||
    ! grep -q 'duplicate object key' "$tmp_dir/invalid.out"; then
    echo "FAIL: malformed JSON beyond level 52 was not rejected"
    exit 1
fi
deep='[1,]'
for ((i = 0; i < 52; i++)); do
    deep="[$deep]"
done
if "$tmp_dir/json_array_invalid" "$deep" >"$tmp_dir/invalid.out" 2>&1 ||
    ! grep -q 'Invalid JSON' "$tmp_dir/invalid.out"; then
    echo "FAIL: malformed array beyond level 52 was not rejected"
    exit 1
fi

for invalid in '{"x":1,}' '[1,]' '01' '1e' '"\q"' '"\uD800"' \
    '{"x":1,"x":2}' '9223372036854775808' '1e309' $'"\xff"' \
    '{"x":1} trailing'; do
    if "$tmp_dir/invalid_json" "$invalid" >"$tmp_dir/invalid.out" 2>&1; then
        printf 'FAIL: invalid JSON was accepted: %s\n' "$invalid"
        exit 1
    fi
    if ! grep -q 'Invalid JSON at byte' "$tmp_dir/invalid.out"; then
        printf 'FAIL: JSON error was not reported for: %s\n' "$invalid"
        cat "$tmp_dir/invalid.out"
        exit 1
    fi
done
nested="0"
for ((i = 0; i < 128; i++)); do
    nested="[$nested]"
done
"$tmp_dir/invalid_json" "$nested" >"$tmp_dir/valid.out"
if "$tmp_dir/invalid_json" "[$nested]" >"$tmp_dir/invalid.out" 2>&1; then
    echo "FAIL: JSON nesting limit was not enforced"
    exit 1
fi
if ! grep -q 'nesting limit exceeded' "$tmp_dir/invalid.out"; then
    echo "FAIL: expected a JSON nesting limit diagnostic"
    cat "$tmp_dir/invalid.out"
    exit 1
fi
echo "PASS: JSON parsing and invalid input"

cat > "$tmp_dir/associated_json.o" <<'EOF'
use Lib.Json;

function main() {
    string source = '[{"slot":1,"ability":{"url":"https://pokeapi.co/api/v2/ability/36/","name":"trace"},"is_hidden":false},{"slot":2,"ability":{"url":"https://pokeapi.co/api/v2/ability/88/","name":"download"},"is_hidden":false},{"slot":3,"ability":{"url":"https://pokeapi.co/api/v2/ability/148/","name":"analytic"},"is_hidden":true}]';
    array byName = jsonToAssociatedArray(source, "ability.name");
    print string(byName["trace"]["ability"]["name"]);
    print integer(byName["download"]["slot"]);
    print byName["analytic"]["is_hidden"];

    array bySlot = associateArray(jsonToArray(source), "slot");
    print string(bySlot["1"]["ability"]["name"]);
    print count(bySlot);
}
EOF

./bin/oc "$tmp_dir/associated_json.o" -c config.json -o "$tmp_dir/associated_json"
associated_actual="$("$tmp_dir/associated_json")"
associated_expected=$'trace\n2\ntrue\ntrace\n3'
if [ "$associated_actual" != "$associated_expected" ]; then
    echo "FAIL [associated JSON]:"
    diff -u <(printf '%s\n' "$associated_expected") <(printf '%s\n' "$associated_actual") || true
    exit 1
fi
echo "PASS: associated JSON arrays"

cat > "$tmp_dir/associated_invalid.o" <<'EOF'
use Lib.Json;

function main(string mode) {
    if (mode == "missing") {
        print associateArray(jsonToArray('[{"name":"trace"}]'), "ability.name");
    } else {
        print associateArray(jsonToArray('[{"name":"a"},{"name":"a"}]'), "name");
    }
}
EOF

./bin/oc "$tmp_dir/associated_invalid.o" -c config.json -o "$tmp_dir/associated_invalid"
for case in missing duplicate; do
    if "$tmp_dir/associated_invalid" "$case" >"$tmp_dir/associated_invalid.out" 2>&1; then
        echo "FAIL [associated JSON invalid]: expected runtime error"
        exit 1
    fi
    if [ "$case" == "missing" ]; then
        message="Associative array key 'ability.name' is missing or null"
    else
        message="Duplicate associative array key 'a'"
    fi
    if ! grep -Fq "$message" "$tmp_dir/associated_invalid.out"; then
        echo "FAIL [associated JSON invalid]: missing diagnostic"
        cat "$tmp_dir/associated_invalid.out"
        exit 1
    fi
done
echo "PASS: associated JSON key validation"

cat > "$tmp_dir/php_json.o" <<'EOF'
use Lib.Json;

function main() {
    set decoded = jsonDecode('{"name":"Pikachu","types":["electric","psychic"],"id":25}');
    print string(decoded["name"]);
    print integer(decoded["id"]);
    print string(decoded["types"][1]);

    array data = jsonDecode('[{"slot":1,"ability":{"name":"trace"}},{"slot":2,"ability":{"name":"download"}}]');
    print jsonEncode(data);
    print jsonEncode(jsonDecode('{"name":"O","nested":[true,null,1.25]}'));
    print Lib.Json.jsonEncode(Lib.Json.jsonDecode('{"name":"Lib"}'));
}
EOF

./bin/oc "$tmp_dir/php_json.o" -c config.json -o "$tmp_dir/php_json"
php_actual="$("$tmp_dir/php_json")"
php_expected=$'Pikachu\n25\npsychic\n[{"slot":1,"ability":{"name":"trace"}},{"slot":2,"ability":{"name":"download"}}]\n{"name":"O","nested":[true,null,1.25]}\n{"name":"Lib"}'
if [ "$php_actual" != "$php_expected" ]; then
    echo "FAIL [PHP-style JSON]:"
    diff -u <(printf '%s\n' "$php_expected") <(printf '%s\n' "$php_actual") || true
    exit 1
fi
echo "PASS: PHP-style JSON decode and encode"

cat > "$tmp_dir/json_associative_display.o" <<'EOF'
use Lib.Json;

function main() {
    array ability = jsonDecode('{"name":"trace","effect":{"short":"copies ability"},"types":["electric",null],"hidden":false}', true);
    print ability["name"];
    print ability["effect"]["short"];
    foreach (ability as key => value) {
        print key;
    }
    print ability;
    print `@ability`;
    set dynamic = jsonDecode('{"nested":{"name":"trace"}}', true);
    print dynamic;
    print `@dynamic`;
    array entries = jsonDecode('[{"name":"trace"},{"name":"download"}]', true);
    print `@entries`;
    array emptyObject = jsonDecode("{}", true);
    print `@emptyObject`;
    array numbers = [1, 2];
    print `@numbers`;
}
EOF

./bin/oc "$tmp_dir/json_associative_display.o" -c config.json -o "$tmp_dir/json_associative_display"
display_actual="$("$tmp_dir/json_associative_display")"
display_expected=$'trace\ncopies ability\nname\neffect\ntypes\nhidden\n{"name":"trace","effect":{"short":"copies ability"},"types":["electric",null],"hidden":false}\n{"name":"trace","effect":{"short":"copies ability"},"types":["electric",null],"hidden":false}\n{"nested":{"name":"trace"}}\n{"nested":{"name":"trace"}}\n[{"name":"trace"},{"name":"download"}]\n{}\n[1,2]'
if [ "$display_actual" != "$display_expected" ]; then
    echo "FAIL [JSON associative display]:"
    diff -u <(printf '%s\n' "$display_expected") <(printf '%s\n' "$display_actual") || true
    exit 1
fi
echo "PASS: JSON associative keys and display"
