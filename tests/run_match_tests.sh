#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

cat > "$TMP_DIR/match.o" <<'EOF'
class Counter {
    integer calls = 0;
    function next() : integer {
        this.calls++;
        return this.calls;
    }
}

function greet() {
    print "hello";
}

function label(integer value) : string {
    return match (value) {
        1, 2 => "small",
        default => {
            string description = "other";
            return description;
        },
    };
}

function main() {
    Counter counter = new Counter();
    boolean running = true;
    match (counter.next()) {
        1 => running = false,
        default => greet(),
    }
    print counter.calls;
    print running;
    match ("go") {
        default => { print "wrong"; },
        "start", "go" => greet(),
    };
    match ("missing") { "found" => greet() }
    print label(2);
    print label(5);
    string result = match (2.0) {
        2 => { return "equal"; },
        default => "different",
    };
    print result;
    set numericResult = match (true) { true => 1, default => 2.5 };
    print numericResult;
    set mixed = match (false) { true => 1, default => "word" };
    print mixed;
    print match ([2][0]) { 2.0 => "dynamic", default => "wrong" };
    print match (true) { 1 => "wrong", default => "distinct" };
    set varied = match (true) {
        true => { if (true) { return 9; } else { return "no"; } },
        default => 0,
    };
    print varied;
    match (2) {
        counter.next() => { print "first"; },
        counter.next() => { print "wrong"; },
    }
    print counter.calls;
    match (1) {
        1 => { print "early"; return 7; print "wrong"; },
    }
    match (1) {
        1 => {
            match (1) { 1 => { print "nested"; return 9; } }
            print "continued";
        },
    }
    array items = ["a"];
    items["named"] = "b";
    foreach (items as key => value) { print key + ":" + value; }
}
EOF

./bin/oc "$TMP_DIR/match.o" -c config.json -o "$TMP_DIR/match"
actual="$("$TMP_DIR/match")"
expected=$'1\nfalse\nhello\nsmall\nother\nequal\n1\nword\ndynamic\ndistinct\n9\nfirst\n2\nearly\nnested\ncontinued\n0:a\nnamed:b'
if [ "$actual" != "$expected" ]; then
    echo "FAIL [match]:"
    diff -u <(printf '%s\n' "$expected") <(printf '%s\n' "$actual") || true
    exit 1
fi
echo "PASS: match statements and expressions"

cat > "$TMP_DIR/aliases.json" <<'EOF'
{"keywords":{"match":["choose"],"default":["otherwise"]},"operators":{"=>":["yields"]}}
EOF
cat > "$TMP_DIR/aliases.o" <<'EOF'
function main() {
    print choose (1) { 1 yields "yes", otherwise yields "no" };
}
EOF
./bin/oc "$TMP_DIR/aliases.o" -c "$TMP_DIR/aliases.json" -o "$TMP_DIR/aliases"
if [ "$("$TMP_DIR/aliases")" != "yes" ]; then
    echo "FAIL [match aliases]"
    exit 1
fi
echo "PASS: match aliases"

cat > "$TMP_DIR/missing_default.o" <<'EOF'
function main() {
    string result = match (1) { 1 => "one" };
}
EOF
cat > "$TMP_DIR/duplicate_default.o" <<'EOF'
function main() {
    match (1) { default => 1, default => 2 }
}
EOF
cat > "$TMP_DIR/missing_return.o" <<'EOF'
function main() {
    string result = match (1) { 1 => { print "no result"; }, default => "other" };
}
EOF
for case in missing_default duplicate_default missing_return; do
    case "$case" in
        missing_default) message="Match expression requires a default arm" ;;
        duplicate_default) message="Duplicate default match arm" ;;
        missing_return) message="Match expression arm must return a value" ;;
    esac
    if ./bin/oc "$TMP_DIR/$case.o" -c config.json -o "$TMP_DIR/$case" >"$TMP_DIR/error" 2>&1; then
        echo "FAIL [$case]: expected compilation error"
        exit 1
    fi
    if ! grep -Fq "$message" "$TMP_DIR/error"; then
        echo "FAIL [$case]: missing diagnostic"
        cat "$TMP_DIR/error"
        exit 1
    fi
done
echo "PASS: invalid match diagnostics"

cat > "$TMP_DIR/fallthrough.o" <<'EOF'
function main() {
    integer result = match (1) {
        1 => { if (false) { return 1; } },
        default => 0,
    };
    print result;
}
EOF
./bin/oc "$TMP_DIR/fallthrough.o" -c config.json -o "$TMP_DIR/fallthrough"
if "$TMP_DIR/fallthrough" >"$TMP_DIR/error" 2>&1; then
    echo "FAIL [fallthrough]: expected runtime error"
    exit 1
fi
if ! grep -Fq "Match arm did not return a value" "$TMP_DIR/error"; then
    echo "FAIL [fallthrough]: missing diagnostic"
    cat "$TMP_DIR/error"
    exit 1
fi
echo "PASS: match arm fallthrough reported"
