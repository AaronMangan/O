#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

cat > "$TMP_DIR/arrays.o" <<'EOF'
use Lib.Json;

function containsNumber() {
    return inArray(2.0, [1, 2]);
}

function itemCount(array items) {
    return count(items);
}

function main() {
    array nested = [7];
    array values = [1, "two", null, nested];
    boolean found = containsNumber();
    print found;
    print inArray("two", values);
    print inArray(null, values);
    print inArray(nested, values);
    print inArray([7], values);
    print inArray(true, [1]);
    print inArray("none", []);
    print inArray(values[1], values);
    print count([]);
    print itemCount(values);
    print count([nested][0]);
    print count(jsonToArray('{"name":"O","nested":[1,2]}'));
    array noItems = [];
    print noItems !== null && count(noItems) === 0;
    set missing = null;
    print missing !== null && count(missing) > 0;

    array left = jsonToArray('{"name":"old","keep":1}');
    array right = jsonToArray('{"name":"new","other":2}');
    array merged = mergeArrays(left, right);
    print toJson(merged);
    print toJson(left);
    print toJson(mergeArrays([1, 2], [3]));
    print toJson(mergeArrays([1], right));
    print toJson(mergeArrays([nested][0], [8]));

    array parts = splitArray(merged, 1);
    print toJson(parts[0]);
    print toJson(parts[1]);
    print toJson(splitArray([1, 2, 3], 0));
    print toJson(splitArray([1, 2, 3], 3));
    print toJson(splitArray([], 0));
    print toJson(jsonToArray('{}'));
    print toJson(mergeArrays([], jsonToArray('{}')));
    print toJson(splitArray(jsonToArray('{}'), 0));
    print toJson(jsonToArray('{"nested":[true,null,{"text":"a\\nb"}]}'));
    print toJson(1.25);
    print toJson(2.0);
    integer? maybe = null;
    print toJson(maybe);
    print inArray(maybe, [null]);
}
EOF

./bin/oc "$TMP_DIR/arrays.o" -c config.json -o "$TMP_DIR/arrays"
actual="$("$TMP_DIR/arrays")"
expected=$'true\ntrue\ntrue\ntrue\nfalse\nfalse\nfalse\ntrue\n0\n4\n1\n2\ntrue\nfalse\n{"name":"new","keep":1,"other":2}\n{"name":"old","keep":1}\n[1,2,3]\n{"0":1,"name":"new","other":2}\n[7,8]\n{"name":"new"}\n{"keep":1,"other":2}\n[[],[1,2,3]]\n[[1,2,3],[]]\n[[],[]]\n{}\n{}\n[{},{}]\n{"nested":[true,null,{"text":"a\\nb"}]}\n1.25\n2.0\nnull\ntrue'
if [ "$actual" != "$expected" ]; then
    echo "FAIL [array built-ins]:"
    diff -u <(printf '%s\n' "$expected") <(printf '%s\n' "$actual") || true
    exit 1
fi
echo "PASS: array built-ins"

cat > "$TMP_DIR/shadow.o" <<'EOF'
function inArray() : string {
    return "user function";
}

function count() : string {
    return "user count";
}

function main() {
    string result = inArray();
    print result;
    print toJson([1]);
    print count();
}
EOF

./bin/oc "$TMP_DIR/shadow.o" -c config.json -o "$TMP_DIR/shadow"
if [ "$("$TMP_DIR/shadow")" != $'user function\n[1]\nuser count' ]; then
    echo "FAIL [user-defined function shadows built-in]"
    exit 1
fi
echo "PASS: user-defined function shadows built-in"

cat > "$TMP_DIR/invalid.o" <<'EOF'
function main(string mode) {
    if (mode == "negative") {
        print toJson(splitArray([1], -1));
    } else if (mode == "large") {
        print toJson(splitArray([1], 2));
    } else if (mode == "type") {
        print inArray(1, ["not an array"][0]);
    } else if (mode == "count-type") {
        print count(["not an array"][0]);
    } else if (mode == "count-null") {
        print count(null);
    } else if (mode == "collision") {
        array value = [1];
        value["0"] = 2;
        print toJson(value);
    } else {
        array cycle = [];
        cycle.push(cycle);
        print toJson(cycle);
    }
}
EOF

./bin/oc "$TMP_DIR/invalid.o" -c config.json -o "$TMP_DIR/invalid"
for case in negative large type count-type count-null collision cycle; do
    case "$case" in
        negative|large) message="splitArray index out of bounds" ;;
        type|count-type|count-null) message="Value is not an array" ;;
        collision) message="Duplicate JSON object key" ;;
        cycle) message="Cannot encode cyclic array as JSON" ;;
    esac
    if "$TMP_DIR/invalid" "$case" >"$TMP_DIR/error" 2>&1; then
        echo "FAIL [$case]: expected runtime error"
        exit 1
    fi
    if ! grep -Fq "$message" "$TMP_DIR/error"; then
        echo "FAIL [$case]: missing diagnostic"
        cat "$TMP_DIR/error"
        exit 1
    fi
done
echo "PASS: array built-in errors"
