#!/usr/bin/env bash
set -euo pipefail

OC="./bin/oc"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

assert_eq() {
    local expected="$1"
    local actual="$2"
    local label="$3"
    if [ "$expected" != "$actual" ]; then
        echo "FAIL [$label]:"
        echo "  expected: $(printf '%q' "$expected")"
        echo "  actual:   $(printf '%q' "$actual")"
        exit 1
    fi
    echo "PASS: $label"
}

cat > "$TMP_DIR/regex.o" <<'EOF'
use Lib.Regex;

function main() {
    print regexMatch("[A-Z]{2}-[0-9]{4}", "AB-1234");
    print regexMatch("[0-9]+", "x123");
    print regexMatchWithOptions("abc", "ABC", "i");

    set found = regexSearch("(?<word>[a-z]+)", "123abc!");
    print found["text"];
    print found["start"];
    print found["end"];
    print found["captures"][0];
    print found["captures"]["word"];

    set lookbehind = regexSearch("(?<=x)abc", "xabc");
    print lookbehind[0];

    set all = regexFindAll("[0-9]+", "a12b345");
    print all[0][0];
    print all[1]["text"];

    print regexReplaceWithOptions("(?<n>[0-9]+)", "a12b34", "<${n}>", "");
    print regexReplace("[0-9]+", "order 42", "#$0");
    print regexReplaceFirst("x", "x x", "y");

    set parts = regexSplit("[,;]", "a,b;c");
    print parts[0];
    print parts[1];
    print parts[2];

    print regexMatch(regexEscape("a.b"), "a.b");
    print regexMatch(regexEscape("a.b"), "axb");
    print regexMatch(regexEscape("\\E"), "\\E");

    set multiline = regexSearchWithOptions("^foo", "bar\nfoo", "m");
    print multiline["start"];
    print regexMatchWithOptions("^é$", "é", "u");

    set zeroMatches = regexFindAll("(?=a)", "aa");
    print zeroMatches[0]["start"];
    print zeroMatches[1]["start"];
    print regexSearch("z", "a");
    print regexFindAll("z", "a");
}
EOF

"$OC" "$TMP_DIR/regex.o" -c config.json -o "$TMP_DIR/regex"
if command -v otool >/dev/null 2>&1; then
    if ! otool -L "$TMP_DIR/regex" | grep -q 'libpcre2-8.*\.dylib'; then
        echo "FAIL [dynamic PCRE2]: missing dynamic PCRE2 dependency"
        exit 1
    fi
    mkdir "$TMP_DIR/fake-tools"
    cat > "$TMP_DIR/fake-tools/otool" <<'EOF'
#!/bin/sh
printf 'executable:\n\t/usr/lib/libSystem.B.dylib\n'
EOF
    chmod +x "$TMP_DIR/fake-tools/otool"
    if PATH="$TMP_DIR/fake-tools:$PATH" "$OC" "$TMP_DIR/regex.o" -c config.json \
        -o "$TMP_DIR/unverified_regex" >"$TMP_DIR/link_error" 2>&1; then
        echo "FAIL [dynamic PCRE2]: missing library was accepted"
        exit 1
    fi
    if [ -e "$TMP_DIR/unverified_regex" ] ||
        ! grep -q 'missing required shared library libpcre2-8' "$TMP_DIR/link_error"; then
        echo "FAIL [dynamic PCRE2]: verification error or cleanup missing"
        exit 1
    fi
elif command -v ldd >/dev/null 2>&1; then
    if ! ldd "$TMP_DIR/regex" | grep -q 'libpcre2-8.*\.so'; then
        echo "FAIL [dynamic PCRE2]: missing dynamic PCRE2 dependency"
        exit 1
    fi
fi
echo "PASS: PCRE2 linked dynamically"
out_regex="$("$TMP_DIR/regex")"
expected_regex=$'true\nfalse\ntrue\nabc\n3\n6\nabc\nabc\nabc\n12\n345\na<12>b<34>\norder #42\ny x\na\nb\nc\ntrue\nfalse\ntrue\n4\ntrue\n0\n1\n[]\n[]'
assert_eq "$expected_regex" "$out_regex" "PCRE2 regex library"

cat > "$TMP_DIR/invalid_regex.o" <<'EOF'
use Lib.Regex;

function main() {
    print regexMatch("(", "");
}
EOF
"$OC" "$TMP_DIR/invalid_regex.o" -c config.json -o "$TMP_DIR/invalid_regex"
if "$TMP_DIR/invalid_regex" >/dev/null 2>&1; then
    echo "FAIL [invalid regex]: expected runtime error"
    exit 1
fi
echo "PASS: invalid regex rejected at runtime"
