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

# 1. Compile and run basic program (matching examples/basic.o main + gameEngine + go)
cat > "$TMP_DIR/basic.o" <<'EOF'
function main (string name)
{
    set greeting = "Hello: ";

    where (name = "Aaron") {
        print "Oh! it's Aaron!";
    } otherwise {
        print greeting + name;
    }

    print '';
    print '[GAME-TIME: @name]';
}

function gameEngine()
{
    define returnCode = 0;

    until (returnCode = 1) {
        returnCode = go();
    }
}

function go ()
{
    return 1;
}
EOF

"$OC" "$TMP_DIR/basic.o" -c config.json -o "$TMP_DIR/basic"
out_aaron="$("$TMP_DIR/basic" Aaron)"
assert_eq $'Oh! it\'s Aaron!\n\n[GAME-TIME: Aaron]' "$out_aaron" "basic.o with Aaron"
out_other="$("$TMP_DIR/basic" Jasper)"
assert_eq $'Hello: Jasper\n\n[GAME-TIME: Jasper]' "$out_other" "basic.o with Jasper"

# 2. Test config.json aliases (multi-word & single-word)
cat > "$TMP_DIR/aliases.o" <<'EOF'
func helper(int x) {
    return x multiple 2;
}

procedure main() {
    define name as "Jasper Jaspington";
    let count = 1 add 2;
    def diff = 10 take 4;
    set q = 20 divide 4;

    where (name is "Jasper Jaspington" && count equals 3) {
        say name;
    } otherwise {
        output "unexpected";
    }

    where (count is not 5 && not false) {
        output diff;
    }

    where (count strictly is 3 && count strinctly is not "3") {
        say q;
    }

    set i = 0;
    until (i < 3) {
        i++;
    }
    output helper(i);
}
EOF

"$OC" "$TMP_DIR/aliases.o" -c config.json -o "$TMP_DIR/aliases"
out_aliases="$("$TMP_DIR/aliases")"
expected_aliases=$'Jasper Jaspington\n6\n5\n6'
assert_eq "$expected_aliases" "$out_aliases" "config.json aliases"

# 3. Test strings (" hard literal vs ' and ` @-interpolation) & ternary / ??
cat > "$TMP_DIR/strings_ops.o" <<'EOF'
function main() {
    set name = "O";
    print "Literal @name";
    print 'Single @name';
    print `Backtick @{name}!`;
    print 'Escaped \@name';
    print "Count: " + 42;

    set x = 10;
    set label = x > 5 ? "big" : "small";
    print label;

    set maybe = null;
    set fallback = maybe ?? "default";
    print fallback;
}
EOF

"$OC" "$TMP_DIR/strings_ops.o" -c config.json -o "$TMP_DIR/strings_ops"
out_strings="$("$TMP_DIR/strings_ops")"
expected_strings=$'Literal @name\nSingle O\nBacktick O!\nEscaped @name\nCount: 42\nbig\ndefault'
assert_eq "$expected_strings" "$out_strings" "strings and ternary/coalesce"

# 4. Test OOP (class, constructor, fields, methods, this, new)
cat > "$TMP_DIR/oop.o" <<'EOF'
class Greeter {
    private string prefix;

    public function Greeter(string p) {
        this.prefix = p;
    }

    private function format(string name) {
        return `@{this.prefix}, @{name}!`;
    }

    public function greet(string name) {
        print format(name);
    }
}

function main() {
    set g = new Greeter("Hello");
    g.greet("World");
}
EOF

"$OC" "$TMP_DIR/oop.o" -c config.json -o "$TMP_DIR/oop"
out_oop="$("$TMP_DIR/oop")"
assert_eq "Hello, World!" "$out_oop" "OOP class/constructor/methods"

# 5. Test custom user config.json with custom keywords and # comments
cat > "$TMP_DIR/custom_config.json" <<'EOF'
{
    "keywords": {
        "set": ["var"],
        "function": ["fn"],
        "print": ["echo"]
    },
    "conditionals": {
        "if": ["when"],
        "else": ["elsewise"]
    },
    "comments": {
        "line": "#"
    }
}
EOF

cat > "$TMP_DIR/custom.o" <<'EOF'
# Custom hash comment
fn main() {
    var x = 7;
    when (x == 7) {
        echo "seven";
    } elsewise {
        echo "other";
    }
}
EOF

"$OC" "$TMP_DIR/custom.o" -c "$TMP_DIR/custom_config.json" -o "$TMP_DIR/custom"
out_custom="$("$TMP_DIR/custom")"
assert_eq "seven" "$out_custom" "custom config.json keywords and comments"

# 6. Test input keyword and aliases (inp, read, ask)
cat > "$TMP_DIR/input_test.o" <<'EOF'
function main() {
    set a = input("Name: ");
    set b = ask "Age: ";
    set c = read();
    set d = inp;
    print `a=@a b=@b c=@c d=@d`;
}
EOF

"$OC" "$TMP_DIR/input_test.o" -c config.json -o "$TMP_DIR/input_test"
out_input="$(printf 'Alice\n30\nblue\nyes\n' | "$TMP_DIR/input_test")"
assert_eq "Name: Age: a=Alice b=30 c=blue d=yes" "$out_input" "input keyword and aliases"

# 7. Test wait keyword (milliseconds)
cat > "$TMP_DIR/wait_test.o" <<'EOF'
function main() {
    print "start";
    wait 25;
    wait(25);
    print "done";
}
EOF

"$OC" "$TMP_DIR/wait_test.o" -c config.json -o "$TMP_DIR/wait_test"
out_wait="$("$TMP_DIR/wait_test")"
assert_eq $'start\ndone' "$out_wait" "wait keyword"

# 8. Test function return values (inferred, explicit, forward-referenced, recursion)
cat > "$TMP_DIR/returns.o" <<'EOF'
function forwardCaller() {
    return makeGreeting("O");
}

function makeGreeting(string target) {
    return `Hello, @target!`;
}

function sumNums(int a, int b) : int {
    return a + b;
}

function factorial(int n) {
    if (n <= 1) return 1;
    return n * factorial(n - 1);
}

function main() {
    print forwardCaller();
    print sumNums(3, 4);
    print factorial(5);
}
EOF

"$OC" "$TMP_DIR/returns.o" -c config.json -o "$TMP_DIR/returns"
out_returns="$("$TMP_DIR/returns")"
assert_eq $'Hello, O!\n7\n120' "$out_returns" "function return values"

# 9. Test strictly typed variables, type aliases, heterogeneous array, object, and comparison aliases
cat > "$TMP_DIR/types_test.o" <<'EOF'
class Item {
    private string label;

    public function Item(string l) {
        this.label = l;
    }

    public function getLabel() : string {
        return this.label;
    }
}

function main() {
    integer a = 10;
    set number b = 20;
    float c = 3.5;
    decimal d = 2.5;
    string s = "ok";
    text t = "yes";
    boolean ok = true;
    flag f = false;

    array mixed = [1, "two", 3.5, true];
    mixed.push("five");
    mixed[1] = "TWO";

    object item = new Item("Widget");

    where (a less than b && b greater than or equal 20 && c greater than 3.0) {
        a increment;
        b decrement;
        print `@a @b @c @d @s @t @ok @f`;
        print mixed;
        print mixed[1];
        print mixed.length();
        print item.getLabel();
    }
}
EOF

"$OC" "$TMP_DIR/types_test.o" -c config.json -o "$TMP_DIR/types_test"
out_types="$("$TMP_DIR/types_test")"
expected_types=$'11 19 3.5 2.5 ok yes true false\n[1, TWO, 3.5, true, five]\nTWO\n5\nWidget'
assert_eq "$expected_types" "$out_types" "strict types, arrays, object, and comparison aliases"

# 10. Test compile-time strict type checking rejects mismatches
cat > "$TMP_DIR/bad_type1.o" <<'EOF'
function main() {
    integer x = "not an integer";
}
EOF
if "$OC" "$TMP_DIR/bad_type1.o" -c config.json -o "$TMP_DIR/bad_type1" 2>/dev/null; then
    echo "FAIL [strict type error 1]: expected compilation failure"
    exit 1
fi
echo "PASS: strict type error on initialization"

cat > "$TMP_DIR/bad_type2.o" <<'EOF'
function main() {
    integer x = 5;
    x = "oops";
}
EOF
if "$OC" "$TMP_DIR/bad_type2.o" -c config.json -o "$TMP_DIR/bad_type2" 2>/dev/null; then
    echo "FAIL [strict type error 2]: expected compilation failure"
    exit 1
fi
echo "PASS: strict type error on reassignment"

# 11. Test file inclusion (include "...") including duplicate include guard
cat > "$TMP_DIR/helper.o" <<'EOF'
function doubleIt(integer n) : integer {
    return n * 2;
}
EOF

cat > "$TMP_DIR/mid.o" <<'EOF'
include "helper.o";

function quadIt(integer n) : integer {
    return doubleIt(doubleIt(n));
}
EOF

cat > "$TMP_DIR/app.o" <<'EOF'
include "helper.o";
include "mid.o";

function main() {
    print doubleIt(3);
    print quadIt(3);
}
EOF

"$OC" "$TMP_DIR/app.o" -c config.json -o "$TMP_DIR/app"
out_inc="$("$TMP_DIR/app")"
assert_eq $'6\n12' "$out_inc" "include files with duplicate guard"

# 12. Test '.' operator alias '->' from config.json
cat > "$TMP_DIR/arrow_dot.o" <<'EOF'
class Box {
    public string label;

    public function Box(string l) {
        this->label = l;
    }

    public function getLabel() : string {
        return this->label;
    }
}

function main() {
    object b = new Box("Crate");
    print b->label;
    print b->getLabel();
    print `Box: @{b->label}`;
}
EOF

"$OC" "$TMP_DIR/arrow_dot.o" -c config.json -o "$TMP_DIR/arrow_dot"
out_arrow="$("$TMP_DIR/arrow_dot")"
assert_eq $'Crate\nCrate\nBox: Crate' "$out_arrow" "dot operator alias ->"

echo "All tests passed!"
