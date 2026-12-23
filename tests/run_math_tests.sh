#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

cat > "$TMP_DIR/random.o" <<'EOF'
use Lib.Math as M;

function main() {
    print random(100000);
    print M.random(0, 0);
    print Lib.Math.random(-2, -2);
    integer i = 0;
    boolean withinBounds = true;
    while (i < 1000) {
        integer value = M.random(-2, 3);
        integer defaultValue = random(90000);
        if (value < -2 || value > 3 || defaultValue < 90000 || defaultValue > 100000) {
            withinBounds = false;
        }
        i++;
    }
    print withinBounds;
    integer lowest = -9223372036854775807 - 1;
    integer highest = 9223372036854775807;
    print random(lowest, lowest) == lowest;
    print random(highest, highest) == highest;
    integer wide = random(lowest, highest);
    print wide >= lowest && wide <= highest;
}
EOF

./bin/oc "$TMP_DIR/random.o" -c config.json -o "$TMP_DIR/random"
if [ "$("$TMP_DIR/random")" != $'100000\n0\n-2\ntrue\ntrue\ntrue\ntrue' ]; then
    echo "FAIL: random integer bounds"
    exit 1
fi
echo "PASS: random integer bounds and default maximum"

cat > "$TMP_DIR/invalid_random.o" <<'EOF'
use Lib.Math;

function main(string which) {
    if (which == "default") {
        print random(100001);
    } else {
        print random(2, 1);
    }
}
EOF
./bin/oc "$TMP_DIR/invalid_random.o" -c config.json -o "$TMP_DIR/invalid_random"
for case in default explicit; do
    if "$TMP_DIR/invalid_random" "$case" >"$TMP_DIR/error" 2>&1; then
        echo "FAIL: invalid random bounds accepted"
        exit 1
    fi
    if ! grep -Fq "random: min must not exceed max" "$TMP_DIR/error"; then
        echo "FAIL: invalid random bounds diagnostic"
        cat "$TMP_DIR/error"
        exit 1
    fi
done
echo "PASS: invalid random bounds rejected"

cat > "$TMP_DIR/defaults.o" <<'EOF'
function describe(integer count, string label = "items", boolean active = true) : string {
    return label + count + active;
}

function maybe(integer? value = null) : boolean {
    return value is null;
}

class Settings {
    integer value = 0;
    function constructor(integer initial = -3) {
        this.value = initial;
    }
    function increase(integer amount = 5) : integer {
        return this.value + amount;
    }
}

function main() {
    print describe(2);
    print describe(3, "things", false);
    print maybe();
    print maybe(1);
    Settings setting = new Settings();
    print setting.increase();
    print setting.increase(1);
    Settings other = new Settings(7);
    print other.increase();
}
EOF
./bin/oc "$TMP_DIR/defaults.o" -c config.json -o "$TMP_DIR/defaults"
if [ "$("$TMP_DIR/defaults")" != $'items2true\nthings3false\ntrue\nfalse\n2\n-2\n12' ]; then
    echo "FAIL: default parameters"
    exit 1
fi
echo "PASS: function, method, and constructor default parameters"

cat > "$TMP_DIR/invalid_default.o" <<'EOF'
function invalid(integer x = 1, integer y) {}
function main() {}
EOF
cat > "$TMP_DIR/nonliteral_default.o" <<'EOF'
function invalid(integer x = 1 + 1) {}
function main() {}
EOF
cat > "$TMP_DIR/wrong_default.o" <<'EOF'
function invalid(integer x = "no") {}
function main() {}
EOF
cat > "$TMP_DIR/null_default.o" <<'EOF'
function invalid(integer x = null) {}
function main() {}
EOF
for case in invalid_default nonliteral_default wrong_default null_default; do
    case "$case" in
        invalid_default) message="Required parameter cannot follow a default parameter" ;;
        nonliteral_default) message="Default parameter value must be a literal" ;;
        wrong_default) message="cannot assign value of type 'string' to 'integer'" ;;
        null_default) message="Null default requires a nullable parameter" ;;
    esac
    if ./bin/oc "$TMP_DIR/$case.o" -c config.json -o "$TMP_DIR/$case" >"$TMP_DIR/error" 2>&1; then
        echo "FAIL: $case accepted"
        exit 1
    fi
    if ! grep -Fq "$message" "$TMP_DIR/error"; then
        echo "FAIL: $case diagnostic"
        cat "$TMP_DIR/error"
        exit 1
    fi
done
echo "PASS: invalid default parameters rejected"
