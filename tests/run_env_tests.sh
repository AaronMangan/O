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

cat > "$TMP_DIR/sample.env" <<'EOF'
# Database settings
export DB_HOST = localhost
DB_PORT=3306
DB_NAME="o demo # database" # quoted inline comment
DB_USER='app-user'
DB_PASSWORD=pa#ss
INLINE=alpha # comment
HASH=alpha#literal
EMPTY=
QUOTED="line1\nline2"
DUP=first
DUP=second
NO_EXPAND=${DB_NAME}
O_ENV_ONLY_IN_FILE=from-file
O_ENV_FILE_SHADOW=file-value
EOF

cat > "$TMP_DIR/env.o" <<'EOF'
use Lib.Env;

function main(string path) {
    array config = loadEnv(path);
    print config["DB_HOST"];
    print config["DB_PORT"];
    print config["DB_NAME"];
    print config["DB_USER"];
    print config["DB_PASSWORD"];
    print config["INLINE"];
    print config["HASH"];
    print string(config["EMPTY"]) == "";
    print config["QUOTED"];
    print config["DUP"];
    print config["NO_EXPAND"];
    print config["MISSING"] is null;
}
EOF

"$OC" "$TMP_DIR/env.o" -c config.json -o "$TMP_DIR/env"
out_env="$("$TMP_DIR/env" "$TMP_DIR/sample.env")"
expected_env=$'localhost\n3306\no demo # database\napp-user\npa#ss\nalpha\nalpha#literal\ntrue\nline1\nline2\nsecond\n${DB_NAME}\ntrue'
assert_eq "$expected_env" "$out_env" ".env parsing"

cat > "$TMP_DIR/env_get.o" <<'EOF'
use Lib.Env as Environment;

function main(string path) {
    array config = Environment.loadEnv(path);
    print Environment.get("O_ENV_TEST_VALUE");
    print Environment.get("O_ENV_TEST_EMPTY") == "";
    print config["O_ENV_ONLY_IN_FILE"];
    print Environment.get("O_ENV_FILE_SHADOW");
    try {
        print Environment.get("O_ENV_ONLY_IN_FILE");
    } catch (string error) {
        print error;
    }
    try {
        print Environment.get("O_ENV_TEST_MISSING");
    } catch (string error) {
        print error;
    }
    try {
        print Environment.get("INVALID=NAME");
    } catch (string error) {
        print error;
    }
    try {
        print Environment.get("");
    } catch (string error) {
        print error;
    }
}
EOF
"$OC" "$TMP_DIR/env_get.o" -c config.json -o "$TMP_DIR/env_get"
out_get="$(env -u O_ENV_ONLY_IN_FILE -u O_ENV_TEST_MISSING \
    O_ENV_TEST_VALUE='process value' O_ENV_TEST_EMPTY='' O_ENV_FILE_SHADOW='process-value' \
    "$TMP_DIR/env_get" "$TMP_DIR/sample.env")"
expected_get=$'process value\ntrue\nfrom-file\nprocess-value\nEnvironment variable not found: O_ENV_ONLY_IN_FILE\nEnvironment variable not found: O_ENV_TEST_MISSING\nInvalid environment variable name\nInvalid environment variable name'
assert_eq "$expected_get" "$out_get" "process environment lookup"

cat > "$TMP_DIR/env_update.o" <<'EOF'
use Lib.Env as Environment;

function main() {
    print Environment.has("O_ENV_UPDATE_VALUE");
    print Environment.has("O_ENV_UPDATE_EMPTY");
    print Environment.has("O_ENV_UPDATE_MISSING");
    Environment.overwrite("O_ENV_UPDATE_VALUE", "updated=value");
    print Environment.get("O_ENV_UPDATE_VALUE");
    Environment.overwrite("O_ENV_UPDATE_EMPTY", "now set");
    print Environment.get("O_ENV_UPDATE_EMPTY");
    Environment.overwrite("O_ENV_UPDATE_VALUE", "");
    print Environment.has("O_ENV_UPDATE_VALUE");
    print Environment.get("O_ENV_UPDATE_VALUE") == "";
    try {
        Environment.overwrite("O_ENV_UPDATE_MISSING", "new");
    } catch (string error) {
        print error;
    }
    print Environment.has("O_ENV_UPDATE_MISSING");
    try {
        print Environment.has("INVALID=NAME");
    } catch (string error) {
        print error;
    }
    try {
        Environment.overwrite("", "new");
    } catch (string error) {
        print error;
    }
}
EOF
"$OC" "$TMP_DIR/env_update.o" -c config.json -o "$TMP_DIR/env_update"
out_update="$(env -u O_ENV_UPDATE_MISSING O_ENV_UPDATE_VALUE=original O_ENV_UPDATE_EMPTY='' \
    "$TMP_DIR/env_update")"
expected_update=$'true\ntrue\nfalse\nupdated=value\nnow set\ntrue\ntrue\nEnvironment variable not found: O_ENV_UPDATE_MISSING\nfalse\nInvalid environment variable name\nInvalid environment variable name'
assert_eq "$expected_update" "$out_update" "process environment presence and overwrite"

cat > "$TMP_DIR/invalid.env" <<'EOF'
VALID=value
INVALID-KEY=value
EOF
if "$TMP_DIR/env" "$TMP_DIR/invalid.env" >/dev/null 2>&1; then
    echo "FAIL [invalid .env]: expected runtime error"
    exit 1
fi
echo "PASS: invalid .env key rejected"

if "$TMP_DIR/env" "$TMP_DIR/missing.env" >/dev/null 2>&1; then
    echo "FAIL [missing .env]: expected runtime error"
    exit 1
fi
echo "PASS: missing .env file reported"
