#!/usr/bin/env bash
set -euo pipefail

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

cat > "$TMP_DIR/exception.o" <<'EOF'
function main() {
    try {
        throw "Something went wrong";
        print "unreachable";
    } catch (string error) {
        print error;
    } finally {
        print "cleanup";
    }

    try {
        integer value = integer("12abc");
        print value;
    } rescue (error) {
        print "rescued";
        print error;
    } ensure {
        print "done";
    }
}
EOF

./bin/oc "$TMP_DIR/exception.o" -c config.json -o "$TMP_DIR/exception"
actual="$("$TMP_DIR/exception")"
expected=$(cat <<'EOF'
Something went wrong
cleanup
rescued
Cannot cast string '12abc' to integer: invalid numeric format
done
EOF
)
if [ "$actual" != "$expected" ]; then
    echo "FAIL [exceptions]:"
    diff -u <(printf '%s\n' "$expected") <(printf '%s\n' "$actual") || true
    exit 1
fi
echo "PASS: try/catch/finally and throw"

cat > "$TMP_DIR/no_catch.o" <<'EOF'
function main() {
    try {
        throw "original";
    } finally {
        print "finally";
    }
}
EOF
./bin/oc "$TMP_DIR/no_catch.o" -c config.json -o "$TMP_DIR/no_catch"
if "$TMP_DIR/no_catch" >"$TMP_DIR/error" 2>&1; then
    echo "FAIL [try/finally]: expected uncaught exception"
    exit 1
fi
grep -Fq "original" "$TMP_DIR/error"
grep -Fq "finally" "$TMP_DIR/error"
echo "PASS: finally runs before uncaught exception"
