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

    where (count strictly is 3 && count strictly is not "3") {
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
function unexpectedBranch() : string {
    throw "unexpected ternary branch";
}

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
    print (x strictly is 10) ? "EQUAL" : "UNEQUAL";
    print (x strictly is "10") ? "EQUAL" : "UNEQUAL";
    print x === 10 ? "equal" : "unequal";
    print (x strictly is 10) ? "selected" : unexpectedBranch();
    print (x strictly is 9) ? unexpectedBranch() : "fallback";
    print (x strictly is 9) ? "wrong" : (x strictly is 10) ? "nested" : "wrong";

    set maybe = null;
    set fallback = maybe ?? "default";
    print fallback;
}
EOF

"$OC" "$TMP_DIR/strings_ops.o" -c config.json -o "$TMP_DIR/strings_ops"
out_strings="$("$TMP_DIR/strings_ops")"
expected_strings=$'Literal @name\nSingle O\nBacktick O!\nEscaped @name\nCount: 42\nbig\nEQUAL\nUNEQUAL\nequal\nselected\nfallback\nnested\ndefault'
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

# Numeric compound assignments, aliases, and indexed targets.
cat > "$TMP_DIR/compound.o" <<'EOF'
class Counter {
    integer calls = 0;
    integer amount = 5;
    string label = "a";
    function index() : integer { this.calls++; return 0; }
    function self get() { this.calls++; return this; }
}

function main() {
    integer n = 10;
    n += 3;
    n -= 2;
    n increase by 4;
    n decrease by 1;
    print n;
    float f = 2.5;
    f += 2;
    f -= 1.25;
    print f;
    Counter c = new Counter();
    c.get().amount += 2;
    c.label += "b";
    print c.amount;
    print c.label;
    array values = [10, 2.5, [3]];
    values[c.index()] += 5;
    values[1] -= 1;
    values[2][0] += 4;
    print values;
    print c.calls;
    match (1) { 1 => n += 2, default => n -= 1 }
    print n;
    print match (true) { true => values[0] += 2, default => 0 };
    print values[0];
    set dynamicValue = match (true) { true => 4, default => "other" };
    dynamicValue += 2;
    print dynamicValue;
}
EOF
"$OC" "$TMP_DIR/compound.o" -c config.json -o "$TMP_DIR/compound"
assert_eq $'14\n3.25\n7\nab\n[15, 1.5, [7]]\n2\n16\n17\n17\n6' "$("$TMP_DIR/compound")" "numeric compound assignment"

cat > "$TMP_DIR/compound_aliases.json" <<'EOF'
{"operators":{"+=":["grow by"],"-=":["shrink by"]}}
EOF
cat > "$TMP_DIR/compound_aliases.o" <<'EOF'
function main() {
    integer n = 5;
    n grow by 3;
    n shrink by 2;
    n increase by 1;
    print n;
}
EOF
"$OC" "$TMP_DIR/compound_aliases.o" -c "$TMP_DIR/compound_aliases.json" -o "$TMP_DIR/compound_aliases"
assert_eq "7" "$("$TMP_DIR/compound_aliases")" "compound assignment aliases"

for statement in 'integer n = 1; n += 0.5;' 'integer n = 1; n -= true;' 'boolean n = true; n += 1;'; do
    printf 'function main() { %s }\n' "$statement" > "$TMP_DIR/bad_compound.o"
    if "$OC" "$TMP_DIR/bad_compound.o" -c config.json -o "$TMP_DIR/bad_compound" 2>"$TMP_DIR/compound_error"; then
        echo "FAIL [compound assignment]: expected type error for $statement"
        exit 1
    fi
    if ! grep -Fq 'Type error' "$TMP_DIR/compound_error"; then
        echo "FAIL [compound assignment]: missing type diagnostic"
        cat "$TMP_DIR/compound_error"
        exit 1
    fi
done
echo "PASS: invalid compound assignment types"

cat > "$TMP_DIR/compound_dynamic.o" <<'EOF'
function main(string mode) {
    array values = ["word", 2.5];
    if (mode == "index") {
        values[0] += 1;
    } else {
        integer value = 2;
        value -= values[1];
    }
}
EOF
"$OC" "$TMP_DIR/compound_dynamic.o" -c config.json -o "$TMP_DIR/compound_dynamic"
for case in index float; do
    if "$TMP_DIR/compound_dynamic" "$case" >"$TMP_DIR/compound_error" 2>&1; then
        echo "FAIL [compound assignment]: expected runtime error for $case"
        exit 1
    fi
    if ! grep -Eq 'Compound assignment requires numeric operands|Cannot assign float to integer' "$TMP_DIR/compound_error"; then
        echo "FAIL [compound assignment]: missing runtime diagnostic"
        cat "$TMP_DIR/compound_error"
        exit 1
    fi
done
echo "PASS: invalid dynamic compound assignments"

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

# 13. Test null check / predicate operators (is null, is not null, not null, == null, != null, === null, !== null)
cat > "$TMP_DIR/null_ops.o" <<'EOF'
class Node {
    public string label;
    public function Node(string l) {
        this.label = l;
    }
}

function main() {
    set maybe = null;
    boolean wasNull = maybe is null;
    print wasNull;
    print maybe == null;
    print maybe === null;
    print null is maybe;
    print not null;

    maybe = "ready";
    print maybe is not null;
    print maybe not null;
    print maybe != null;
    print maybe !== null;

    string s = "";
    integer n = 0;
    print s is null;
    print n is null;
    print s is not null;
    print n not null;

    array items = [1, null, "ok"];
    print items[0] is not null;
    print items[1] is null;
    print items[2] not null;

    object node = new Node("root");
    print node is not null;
    node = null;
    print node is null;
}
EOF

"$OC" "$TMP_DIR/null_ops.o" -c config.json -o "$TMP_DIR/null_ops"
out_null_ops="$("$TMP_DIR/null_ops")"
expected_null_ops=$'true\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\nfalse\nfalse\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue'
assert_eq "$expected_null_ops" "$out_null_ops" "null check / predicate operators"

# 14. Test null check operators with default config (no -c) and custom config.json aliases
"$OC" "$TMP_DIR/null_ops.o" -o "$TMP_DIR/null_ops_default"
out_null_default="$("$TMP_DIR/null_ops_default")"
assert_eq "$expected_null_ops" "$out_null_default" "null check operators with default config"

cat > "$TMP_DIR/null_alias_config.json" <<'EOF'
{
    "comparison": {
        "is null": ["isnull"],
        "is not null": ["exists"]
    }
}
EOF

cat > "$TMP_DIR/null_alias.o" <<'EOF'
function main() {
    set v = null;
    if (v isnull) {
        print "missing";
    }
    v = "present";
    if (v exists) {
        print "present";
    }
}
EOF

"$OC" "$TMP_DIR/null_alias.o" -c "$TMP_DIR/null_alias_config.json" -o "$TMP_DIR/null_alias"
out_null_alias="$("$TMP_DIR/null_alias")"
assert_eq $'missing\npresent' "$out_null_alias" "custom config.json aliases for is null / is not null"

# 15. Test type casting (both (type)expr and type(expr), including aliases and regex validation)
cat > "$TMP_DIR/cast_ok.o" <<'EOF'
function main() {
    integer a = integer("42");
    int b = (int) "-7";
    float c = float("3.5");
    decimal d = (decimal) "-0.25";
    integer e = (integer) 3.9;
    string s = string(123);
    str s2 = (str) true;
    boolean b1 = boolean(1);
    bool b2 = (bool) "false";
    flag b3 = flag("true");

    array mixed = ["99", 4.5];
    integer fromArr = (integer) mixed[0];

    print a + b;
    print c + d;
    print e;
    print s + ":" + s2;
    print b1;
    print b2;
    print b3;
    print fromArr + 1;
}
EOF

"$OC" "$TMP_DIR/cast_ok.o" -c config.json -o "$TMP_DIR/cast_ok"
out_cast_ok="$("$TMP_DIR/cast_ok")"
expected_cast_ok=$'35\n3.25\n3\n123:true\ntrue\nfalse\ntrue\n100'
assert_eq "$expected_cast_ok" "$out_cast_ok" "valid type casts"

# 16. Test invalid string-to-integer cast fails regex check at runtime
cat > "$TMP_DIR/cast_bad_int.o" <<'EOF'
function main() {
    integer x = integer("12abc");
    print x;
}
EOF

"$OC" "$TMP_DIR/cast_bad_int.o" -c config.json -o "$TMP_DIR/cast_bad_int"
if "$TMP_DIR/cast_bad_int" >/dev/null 2>&1; then
    echo "FAIL [cast_bad_int]: expected runtime failure for non-numeric string"
    exit 1
fi
echo "PASS: invalid string-to-integer cast rejected by regex"

# 17. Test invalid string-to-float cast fails regex check at runtime
cat > "$TMP_DIR/cast_bad_float.o" <<'EOF'
function main() {
    float x = (float) "12.3.4";
    print x;
}
EOF

"$OC" "$TMP_DIR/cast_bad_float.o" -c config.json -o "$TMP_DIR/cast_bad_float"
if "$TMP_DIR/cast_bad_float" >/dev/null 2>&1; then
    echo "FAIL [cast_bad_float]: expected runtime failure for invalid float string"
    exit 1
fi
echo "PASS: invalid string-to-float cast rejected by regex"

# 18. Test variable substitution casts primitives to string and arrays/objects to JSON
cat > "$TMP_DIR/interp_json.o" <<'EOF'
class Meta {
    public string tag;
    public integer version;
    public function Meta(string t, integer v) {
        this.tag = t;
        this.version = v;
    }
}

class Profile {
    public string name;
    private integer level;
    public array tags;
    public Meta meta;

    public function Profile(string n, integer l, array t, Meta m) {
        this.name = n;
        this.level = l;
        this.tags = t;
        this.meta = m;
    }
}

function main() {
    integer count = 7;
    boolean ok = true;
    set missing = null;
    array items = ["sword", 42, false, null, [1, "a\"b"]];
    object meta = new Meta("alpha", 2);
    object prof = new Profile("Aaron", 10, items, meta);

    print `count=@count ok=@ok missing=@missing`;
    print `items=@items`;
    print `prof=@prof`;
}
EOF

"$OC" "$TMP_DIR/interp_json.o" -c config.json -o "$TMP_DIR/interp_json"
out_interp_json="$("$TMP_DIR/interp_json")"
expected_interp_json=$'count=7 ok=true missing=null\nitems=["sword",42,false,null,[1,"a\\"b"]]\nprof={"name":"Aaron","level":10,"tags":["sword",42,false,null,[1,"a\\"b"]],"meta":{"tag":"alpha","version":2}}'
assert_eq "$expected_interp_json" "$out_interp_json" "variable substitution string cast and JSON for array/object"

# 19. Test array index assignment auto-grows array (including sparse indices)
cat > "$TMP_DIR/array_grow.o" <<'EOF'
function main() {
    set array fruits = [];
    fruits[0] = "apple";
    fruits[1] = "banana";
    fruits[3] = "date";
    print `fruits=@fruits`;
    print fruits.length();
}
EOF

"$OC" "$TMP_DIR/array_grow.o" -c config.json -o "$TMP_DIR/array_grow"
out_array_grow="$("$TMP_DIR/array_grow")"
assert_eq $'fruits=["apple","banana",null,"date"]\n4' "$out_array_grow" "array index assignment auto-grow"

# Array count is an integer and reflects top-level items, including nulls.
cat > "$TMP_DIR/array_count.o" <<'EOF'
use Lib.Json;

function itemCount(array items) {
    return items.count();
}

class Counter {
    public function count() : string {
        return "class method";
    }
}

function main() {
    array values = [];
    print values.count();
    values.push([1, 2]);
    values[3] = "last";
    integer size = values.count();
    print size;
    print values.length();
    print itemCount(values) + 1;
    print [true, null].count();
    print jsonToArray('{"name":"O","nested":[1,2]}').count();
    Counter counter = new Counter();
    string label = counter.count();
    print label;
}
EOF

"$OC" "$TMP_DIR/array_count.o" -c config.json -o "$TMP_DIR/array_count"
out_array_count="$("$TMP_DIR/array_count")"
assert_eq $'0\n4\n4\n5\n2\n2\nclass method' "$out_array_count" "array count"

# 20. Test for / foreach / loop array iteration
cat > "$TMP_DIR/for_loop.o" <<'EOF'
function main() {
    array fruits = ["apple", "banana", "cherry"];
    foreach (fruits as fruit) {
        if (fruit is "banana") {
            print `found: @fruit`;
        } else {
            print fruit;
        }
    }

    for ([10, 20] as n) {
        print n;
    }

    array nums = ["1", "2"];
    integer total = 0;
    loop (nums as integer v) {
        total = total + v;
    }
    print total;
}
EOF

"$OC" "$TMP_DIR/for_loop.o" -c config.json -o "$TMP_DIR/for_loop"
out_for_loop="$("$TMP_DIR/for_loop")"
assert_eq $'apple\nfound: banana\ncherry\n10\n20\n3' "$out_for_loop" "for / foreach / loop array iteration"

# 20b. Test key/value iteration over keyed arrays
cat > "$TMP_DIR/environment.env" <<'EOF'
FIRST=one
SECOND=two
EOF

cat > "$TMP_DIR/key_value_loop.o" <<EOF
use Lib.Env.Environment;

function main() {
    Environment env = new Environment();
    array environment = env.loadEnv("$TMP_DIR/environment.env");
    foreach (environment as key => value) {
        print key + " = " + value;
    }
}
EOF

"$OC" "$TMP_DIR/key_value_loop.o" -c config.json -o "$TMP_DIR/key_value_loop"
out_key_value_loop="$("$TMP_DIR/key_value_loop")"
assert_eq $'FIRST = one\nSECOND = two' "$out_key_value_loop" "key/value iteration over keyed arrays"

# 21. Test booleans (set boolean, aliases, expressions, negation, function params/returns)
cat > "$TMP_DIR/booleans.o" <<'EOF'
function negate(boolean val) : boolean {
    return not val;
}

function main() {
    set boolean isIncluded = false;
    boolean isReady = true;
    set bool hasAccess equals false;
    flag isAdmin = true;

    print isIncluded;
    print isReady;
    print negate(isIncluded);

    isIncluded = (1 < 2) && (hasAccess is false);
    print isIncluded;

    where (isIncluded && isAdmin && !hasAccess) {
        print "allowed";
    }
}
EOF

"$OC" "$TMP_DIR/booleans.o" -c config.json -o "$TMP_DIR/booleans"
out_bools="$("$TMP_DIR/booleans")"
assert_eq $'false\ntrue\ntrue\ntrue\nallowed' "$out_bools" "booleans and boolean operations"

# 22. Test chainable class methods (return this, method self / ClassName / inferred, +=)
cat > "$TMP_DIR/chaining.o" <<'EOF'
class Builder {
    set string customerName = null;
    set float amount = null;
    set string notes = null;
    set string status = null;

    function constructor(string customerName, float amount) {
        this.customerName = customerName;
        this.amount = amount;
    }

    method self addNotes(string notes) {
        this.notes += notes;
        return this;
    }

    method Builder setStatus(string status) {
        this.status = status;
        return this;
    }

    method getSummary() {
        return `@{this.customerName}:@{this.amount}:@{this.notes}:@{this.status}`;
    }
}

function main() {
    set invoice as new Builder('Aaron', 56.35).addNotes("discount already provided").setStatus('Sent');
    print invoice.getSummary();
}
EOF

"$OC" "$TMP_DIR/chaining.o" -c config.json -o "$TMP_DIR/chaining"
out_chain="$("$TMP_DIR/chaining")"
assert_eq "Aaron:56.35:discount already provided:Sent" "$out_chain" "chainable class methods"

# 23. Test user-defined types (class types, type aliases, @obj.method() interpolation, unknown type error)
cat > "$TMP_DIR/user_invoice.o" <<'EOF'
class Invoice {
    set string customerName = null;
    set float amount = null;
    set string notes = null;
    set string status = null;

    function constructor(string customerName, float amount) {
        this.customerName = customerName;
        this.amount = amount;
    }
    method self addNotes(string notes) { this.notes += notes; return this; }
    method self setStatus(string status) { this.status = status; return this; }
    method string getCustomerName() { return this.customerName; }
    method string getStatus() { return this.status; }
}
EOF

cat > "$TMP_DIR/user_types.o" <<EOF
include "$TMP_DIR/user_invoice.o";

type UserId = integer;
type CustomerInvoice = Invoice;

function generateUserInvoice() : Invoice {
    return new Invoice('Aaron', 56.35).addNotes("discount already provided").setStatus('Sent');
}

function printInvoiceSummary(CustomerInvoice inv, UserId uid) {
    print \`UID=@uid Name=@inv.getCustomerName() Status=@inv.getStatus()\`;
}

function main() {
    set Invoice userInvoice equals generateUserInvoice();
    Invoice secondInvoice = new Invoice('Jasper', 10.0);
    UserId id = 42;
    printInvoiceSummary(userInvoice, id);
    print secondInvoice.getCustomerName();
}
EOF

"$OC" "$TMP_DIR/user_types.o" -c config.json -o "$TMP_DIR/user_types"
out_utypes="$("$TMP_DIR/user_types")"
assert_eq $'UID=42 Name=Aaron Status=Sent\nJasper' "$out_utypes" "user-defined class types and type aliases"

cat > "$TMP_DIR/unknown_type.o" <<'EOF'
function main() {
    set MissingType x = 1;
}
EOF
if "$OC" "$TMP_DIR/unknown_type.o" -c config.json -o "$TMP_DIR/unknown_type" 2>/dev/null; then
    echo "FAIL [unknown type error]: expected compilation failure"
    exit 1
fi
echo "PASS: unknown type rejected at compile time"

# 24. Test the environment-configured Database singleton.
cat > "$TMP_DIR/db_test.o" <<EOF
include "$(pwd)/lib/database.o";

function main() {
    Database db = new Database();
    print db.isConnected();

    db.execute("CREATE TABLE users (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT, age INTEGER)");
    db.beginTransaction();
    db.executeParams("INSERT INTO users (name, age) VALUES (?, ?)", ["Aaron", 28]);
    db.executeParams("INSERT INTO users (name, age) VALUES (?, ?)", ["Jasper's", 31]);
    db.commit();

    Database shared = new Database();
    shared.connect();
    print shared.query("SELECT COUNT(*) AS total FROM users")[0]["total"];
    print db.lastInsertId();

    array rows = db.queryParams("SELECT id, name, age FROM users WHERE age >= ? ORDER BY id", [28]);
    print rows.length();
    print \`rows=@rows\`;

    db.close();
    print shared.isConnected();
    shared.connect();
    print db.isConnected();
    db.close();
}
EOF

"$OC" "$TMP_DIR/db_test.o" -c config.json -v -o "$TMP_DIR/db_test" >"$TMP_DIR/db_build.log"
if command -v otool >/dev/null 2>&1; then
    sql_dependencies="$(otool -L "$TMP_DIR/db_test")"
    if ! grep -q 'libsqlite3.*\.dylib' <<<"$sql_dependencies"; then
        echo "FAIL: missing dynamic SQLite dependency"
        exit 1
    fi
    if grep -q -- '-DO_HAS_MYSQL' "$TMP_DIR/db_build.log" &&
        ! grep -q 'libmysqlclient.*\.dylib' <<<"$sql_dependencies"; then
        echo "FAIL: missing dynamic MySQL dependency"
        exit 1
    fi
    if grep -q -- '-DO_HAS_POSTGRES' "$TMP_DIR/db_build.log" &&
        ! grep -q 'libpq.*\.dylib' <<<"$sql_dependencies"; then
        echo "FAIL: missing dynamic PostgreSQL dependency"
        exit 1
    fi
elif command -v ldd >/dev/null 2>&1; then
    sql_dependencies="$(ldd "$TMP_DIR/db_test")"
    if ! grep -q 'libsqlite3\.so' <<<"$sql_dependencies"; then
        echo "FAIL: missing dynamic SQLite dependency"
        exit 1
    fi
    if grep -q -- '-DO_HAS_MYSQL' "$TMP_DIR/db_build.log" &&
        ! grep -Eq 'lib(mysqlclient|mariadb)\.so' <<<"$sql_dependencies"; then
        echo "FAIL: missing dynamic MySQL dependency"
        exit 1
    fi
    if grep -q -- '-DO_HAS_POSTGRES' "$TMP_DIR/db_build.log" &&
        ! grep -q 'libpq\.so' <<<"$sql_dependencies"; then
        echo "FAIL: missing dynamic PostgreSQL dependency"
        exit 1
    fi
fi
echo "PASS: SQL client libraries linked dynamically"
out_db="$(env -u DB_HOST -u DB_PORT -u DB_USER -u DB_PASSWORD \
    DB_DRIVER=sqlite DB_NAME=:memory: "$TMP_DIR/db_test")"
expected_db=$'true\n2\n2\n2\nrows=[{"id":1,"name":"Aaron","age":28},{"id":2,"name":"Jasper\'s","age":31}]\nfalse\ntrue'
assert_eq "$expected_db" "$out_db" "database singleton sharing, SQLite, and reconnect"
out_db_file="$(env -u DB_HOST -u DB_PORT -u DB_USER -u DB_PASSWORD \
    DB_DRIVER=sqlite3 DB_NAME="$TMP_DIR/test.sqlite" "$TMP_DIR/db_test")"
assert_eq "$expected_db" "$out_db_file" "sqlite3 file-backed database"
if [ ! -f "$TMP_DIR/test.sqlite" ]; then
    echo "FAIL: SQLite database file was not created"
    exit 1
fi

cat > "$TMP_DIR/db_config_test.o" <<'EOF'
use Lib.Database;

function main() {
    try {
        Database db = new Database();
        print db.isConnected();
        if (!db.isConnected()) {
            print db.getLastError();
        }
    } catch (string error) {
        print error;
    }
}
EOF
"$OC" "$TMP_DIR/db_config_test.o" -c config.json -o "$TMP_DIR/db_config_test"
out_db_missing="$(env -u DB_DRIVER "$TMP_DIR/db_config_test")"
assert_eq "Environment variable not found: DB_DRIVER" "$out_db_missing" "missing database configuration"
out_db_port="$(DB_DRIVER=mysql DB_NAME=app DB_HOST=localhost DB_PORT=65536 "$TMP_DIR/db_config_test")"
assert_eq "DB_PORT must be between 1 and 65535" "$out_db_port" "invalid database port"
out_db_invalid="$(DB_DRIVER=invalid DB_NAME=app "$TMP_DIR/db_config_test")"
assert_eq "Unsupported DB_DRIVER: invalid" "$out_db_invalid" "unsupported database driver"

cat > "$TMP_DIR/db_retry_test.o" <<'EOF'
use Lib.Database;

function main() {
    try {
        new Database();
    } catch (string error) {
        print error;
    }
    Environment environment = new Environment();
    environment.overwrite("DB_DRIVER", "sqlite");
    environment.overwrite("DB_NAME", ":memory:");
    Database db = new Database();
    print db.isConnected();
    db.close();
}
EOF
"$OC" "$TMP_DIR/db_retry_test.o" -c config.json -o "$TMP_DIR/db_retry_test"
out_db_retry="$(DB_DRIVER=mysql DB_NAME=app DB_HOST=localhost DB_PORT=65536 "$TMP_DIR/db_retry_test")"
assert_eq $'DB_PORT must be between 1 and 65535\ntrue' "$out_db_retry" "database configuration retry"

# 25. Test Math Standard Library (lib/math.o)
cat > "$TMP_DIR/math_test.o" <<EOF
include "$(pwd)/lib/math.o";

function main() {
    print abs(-4.5);
    print absInt(-9);
    print min(3.5, 1.2);
    print max(3.5, 1.2);
    print clamp(15.0, 0.0, 10.0);
    print mod(17, 5);
    print sqrt(16.0);
    print pow(2.0, 8.0);
    print floor(3.9);
    print ceil(3.1);
    print round(3.6);
    print isEven(4);
    print isOdd(5);
    print gcd(48, 18);
    print lcm(12, 18);
    print factorial(5);
}
EOF

"$OC" "$TMP_DIR/math_test.o" -c config.json -o "$TMP_DIR/math_test"
out_math="$("$TMP_DIR/math_test")"
expected_math=$'4.5\n9\n1.2\n3.5\n10\n2\n4\n256\n3\n4\n4\ntrue\ntrue\n6\n36\n120'
assert_eq "$expected_math" "$out_math" "math standard library (lib/math.o)"
bash ./tests/run_math_tests.sh

# 26. Test File Handling Standard Library (lib/file.o)
cat > "$TMP_DIR/file_test.o" <<EOF
include "$(pwd)/lib/file.o";

function main() {
    string p = "$TMP_DIR/sample.txt";
    File sample = new File(p);
    print sample.getPath() == p;
    print sample.exists();
    sample.write("Hello").append(" World");
    print sample.exists();
    print sample.size();
    print sample.readAll();

    File f = new File("$TMP_DIR/lines.txt").writeLines(["one", "two", "three"]);
    array lines = f.readLines();
    print \`lines=@lines\`;
    print f.readAll();
    print f.remove();
    print sample.remove();
    print sample.exists();

    File bad = new File("$TMP_DIR/missing/output.txt");
    try {
        bad.write("x");
    } catch (string error) {
        print error == "Could not write file: $TMP_DIR/missing/output.txt";
    }
    try {
        bad.append("x");
    } catch (string error) {
        print error == "Could not append file: $TMP_DIR/missing/output.txt";
    }
    try {
        bad.writeLines(["x"]);
    } catch (string error) {
        print error == "Could not write file: $TMP_DIR/missing/output.txt";
    }
}
EOF

"$OC" "$TMP_DIR/file_test.o" -c config.json -o "$TMP_DIR/file_test"
out_file="$("$TMP_DIR/file_test")"
expected_file=$'true\nfalse\ntrue\n11\nHello World\nlines=["one","two","three"]\none\ntwo\nthree\n\ntrue\ntrue\nfalse\ntrue\ntrue\ntrue'
assert_eq "$expected_file" "$out_file" "file handling standard library (lib/file.o)"

if [ -c /dev/full ]; then
    cat > "$TMP_DIR/file_full.o" <<'EOF'
use Lib.File;

function main() {
    File full = new File("/dev/full");
    try {
        full.write("x");
    } catch (string error) {
        print error == "Could not write file: /dev/full";
    }
    try {
        full.append("x");
    } catch (string error) {
        print error == "Could not append file: /dev/full";
    }
    try {
        full.writeLines(["x"]);
    } catch (string error) {
        print error == "Could not write file: /dev/full";
    }
}
EOF
    "$OC" "$TMP_DIR/file_full.o" -c config.json -o "$TMP_DIR/file_full"
    assert_eq $'true\ntrue\ntrue' "$("$TMP_DIR/file_full")" "file write failures on close"
fi

# 27. Test namespaces and 'use' imports (qualified, aliased, and collision-free)
mkdir -p "$TMP_DIR/NsPkg"
cat > "$TMP_DIR/NsPkg/alpha.o" <<'EOF'
namespace NsPkg.Alpha;

function greet() : string {
    return "Hello from Alpha";
}

class Widget {
    public string label;
    function constructor(string l) {
        this.label = l;
    }
}
EOF

cat > "$TMP_DIR/NsPkg/beta.o" <<'EOF'
namespace NsPkg.Beta;

function greet() : string {
    return "Hello from Beta";
}
EOF

cat > "$TMP_DIR/ns_main.o" <<EOF
use Lib.Math as M;
use NsPkg.Alpha;
use NsPkg.Beta;

function main() {
    print M.sqrt(25.0);
    print Lib.Math.pow(2.0, 4.0);
    print NsPkg.Alpha.greet();
    print NsPkg.Beta.greet();

    NsPkg.Alpha.Widget w = new NsPkg.Alpha.Widget("Gear");
    print w.label;

    Widget w2 = new Widget("Bolt");
    print w2.label;
}
EOF

"$OC" "$TMP_DIR/ns_main.o" -c config.json -o "$TMP_DIR/ns_main"
out_ns="$("$TMP_DIR/ns_main")"
expected_ns=$'5\n16\nHello from Alpha\nHello from Beta\nGear\nBolt'
assert_eq "$expected_ns" "$out_ns" "namespaces and use imports"

cat > "$TMP_DIR/namespaced_main.o" <<'EOF'
namespace Examples.Bingo;
function main(string name) : integer {
    print "Hello " + name;
    return 7;
}
EOF
"$OC" "$TMP_DIR/namespaced_main.o" -c config.json -o "$TMP_DIR/namespaced_main"
exit_code=0
out_namespaced_main="$("$TMP_DIR/namespaced_main" O)" || exit_code=$?
assert_eq "Hello O" "$out_namespaced_main" "namespaced main arguments"
assert_eq "7" "$exit_code" "namespaced main exit status"

cat > "$TMP_DIR/imported_main.o" <<'EOF'
namespace Imported;
function main() {
    print "imported";
}
EOF
cat > "$TMP_DIR/main_with_import.o" <<'EOF'
include "imported_main.o";
function main() : integer {
    return 7;
}
EOF
"$OC" "$TMP_DIR/main_with_import.o" -c config.json -o "$TMP_DIR/main_with_import"
assert_eq "imported" "$("$TMP_DIR/main_with_import")" "selected main uses its own qualified return type"

cat > "$TMP_DIR/block_main.o" <<'EOF'
namespace Block.Main {
    function main() { print "block"; }
}
EOF
"$OC" "$TMP_DIR/block_main.o" -c config.json -o "$TMP_DIR/block_main"
assert_eq "block" "$("$TMP_DIR/block_main")" "block namespace main"

mkdir -p "$TMP_DIR/mixed/areas"
cp config.json "$TMP_DIR/config.json"
cat > "$TMP_DIR/mixed/areas/Widget.o" <<'EOF'
namespace Mixed.Areas;

class Widget {
    public string name;
    function constructor(string name) {
        this.name = name;
    }
}
EOF
cat > "$TMP_DIR/mixed/widget.o" <<'EOF'
use Mixed.Areas.Widget;

function main() {
    Widget item = new Widget("resolved");
    print item.name;
}
EOF
"$OC" "$TMP_DIR/mixed/widget.o" -c "$TMP_DIR/config.json" -o "$TMP_DIR/mixed_widget"
assert_eq "resolved" "$("$TMP_DIR/mixed_widget")" "qualified import before same-name source"

cp "$TMP_DIR/mixed/widget.o" "$TMP_DIR/mixed/start.o"
"$OC" "$TMP_DIR/mixed/start.o" -c "$TMP_DIR/config.json" -o "$TMP_DIR/mixed_start"
assert_eq "resolved" "$("$TMP_DIR/mixed_start")" "qualified import before local basename"

cat > "$TMP_DIR/Types.o" <<'EOF'
namespace Fallback;
class Gadget {
    public string name = "fallback";
}
EOF
cat > "$TMP_DIR/fallback_main.o" <<'EOF'
use Missing.Types;
function main() {
    Gadget item = new Gadget();
    print item.name;
}
EOF
"$OC" "$TMP_DIR/fallback_main.o" -c "$TMP_DIR/config.json" -o "$TMP_DIR/fallback_main"
assert_eq "fallback" "$("$TMP_DIR/fallback_main")" "basename import fallback"

cat > "$TMP_DIR/lonely.o" <<'EOF'
use Missing.Lonely;
function main() {}
EOF
if "$OC" "$TMP_DIR/lonely.o" -c "$TMP_DIR/config.json" -o "$TMP_DIR/lonely" \
    >"$TMP_DIR/lonely.out" 2>&1; then
    echo "FAIL [self import fallback]: expected unresolved import error"
    exit 1
fi
if ! grep -q "Could not resolve 'use Missing/Lonely'" "$TMP_DIR/lonely.out"; then
    echo "FAIL [self import fallback]: expected unresolved import diagnostic"
    cat "$TMP_DIR/lonely.out"
    exit 1
fi
echo "PASS: self import fallback rejected"

cat > "$TMP_DIR/lonely.o" <<'EOF'
use Lonely;
function main() {}
EOF
if "$OC" "$TMP_DIR/lonely.o" -c "$TMP_DIR/config.json" -o "$TMP_DIR/lonely" \
    >"$TMP_DIR/lonely.out" 2>&1; then
    echo "FAIL [direct self import]: expected unresolved import error"
    exit 1
fi
if ! grep -q "Could not resolve 'use Lonely'" "$TMP_DIR/lonely.out"; then
    echo "FAIL [direct self import]: expected unresolved import diagnostic"
    cat "$TMP_DIR/lonely.out"
    exit 1
fi
echo "PASS: direct self import rejected"

# 28. Test built-in Date class (new Date(), new Date("YYYY-MM-DD"), comparisons)
cat > "$TMP_DIR/date_test.o" <<'EOF'
function main() {
    Date now = new Date();
    Date past = new Date("2020-01-01");
    Date future = new Date("2099-12-31");
    print now > past;
    print now < future;
    print past < future;
    print past.toString();
}
EOF

"$OC" "$TMP_DIR/date_test.o" -c config.json -o "$TMP_DIR/date_test"
out_date="$("$TMP_DIR/date_test")"
assert_eq $'true\ntrue\ntrue\n2020-01-01 00:00:00' "$out_date" "built-in Date class"

# 29. Test explicit nullable types (type?, is null, is not null, ??, DB NULLs, compile-time safety)
cat > "$TMP_DIR/nullable_test.o" <<EOF
use Lib.Database;

function findCode(boolean found) : integer? {
    if (found) {
        return 42;
    }
    return null;
}

function main() {
    integer? a = null;
    string? label = null;
    float? ratio = 1.5;
    boolean? active = null;

    print a is null;
    print a ?? 99;
    print label is null;
    print label ?? "none";
    print ratio is not null;
    print active is null;

    a = 7;
    print a is not null;
    print a ?? 99;

    integer? c1 = findCode(true);
    integer? c2 = findCode(false);
    print c1 ?? -1;
    print c2 ?? -1;

    // Database NULL roundtrip into nullable types
    Database db = new Database();
    db.execute("CREATE TABLE t (id INTEGER, note TEXT)");
    db.execute("INSERT INTO t (id, note) VALUES (NULL, NULL)");
    array rows = db.query("SELECT id, note FROM t");
    integer? dbId = rows[0]["id"];
    string? dbNote = rows[0]["note"];
    print dbId is null;
    print dbNote is null;
    print dbNote ?? "empty";
    db.close();
}
EOF

"$OC" "$TMP_DIR/nullable_test.o" -c config.json -o "$TMP_DIR/nullable_test"
out_nullable="$(DB_DRIVER=sqlite DB_NAME=:memory: "$TMP_DIR/nullable_test")"
expected_nullable=$'true\n99\ntrue\nnone\ntrue\ntrue\ntrue\n7\n42\n-1\ntrue\ntrue\nempty'
assert_eq "$expected_nullable" "$out_nullable" "explicit nullable types (type?, ??, is null, DB NULL)"

cat > "$TMP_DIR/bad_nullable.o" <<'EOF'
function main() {
    integer? maybe = null;
    integer strict = maybe;
}
EOF
if "$OC" "$TMP_DIR/bad_nullable.o" -c config.json -o "$TMP_DIR/bad_nullable" 2>/dev/null; then
    echo "FAIL [nullable to non-nullable]: expected compilation failure"
    exit 1
fi
echo "PASS: nullable to non-nullable rejected at compile time"

# 30. Test class inheritance (extends), protected members, method overriding, and polymorphism
cat > "$TMP_DIR/inheritance.o" <<'EOF'
class Animal {
    protected string name = "Unknown";
    private integer secretId = 99;

    public function constructor(string name) {
        this.name = name;
    }

    protected method string tag() : string {
        return `[Animal:@{this.name}]`;
    }

    public method string speak() : string {
        return `@{this.tag()} ...`;
    }
}

class Dog extends Animal {
    public string breed = "Mixed";

    public function constructor(string name, string breed) {
        this.name = name;
        this.breed = breed;
    }

    public method self rename(string newName) {
        this.name = newName;
        return this;
    }

    public method string speak() : string {
        return `@{this.tag()} Woof! (@{this.breed})`;
    }
}

function main() {
    Dog d = new Dog("Rex", "Labrador").rename("Buddy");
    print d.speak();

    // Polymorphic assignment: Dog -> Animal
    Animal a = d;
    print a.speak();
}
EOF

"$OC" "$TMP_DIR/inheritance.o" -c config.json -o "$TMP_DIR/inheritance"
out_inh="$("$TMP_DIR/inheritance")"
expected_inh=$'[Animal:Buddy] Woof! (Labrador)\n[Animal:Buddy] Woof! (Labrador)'
assert_eq "$expected_inh" "$out_inh" "class inheritance, protected members, and polymorphism"

cat > "$TMP_DIR/bad_protected.o" <<'EOF'
class Base {
    protected integer secret = 42;
}

function main() {
    Base b = new Base();
    print b.secret;
}
EOF
if "$OC" "$TMP_DIR/bad_protected.o" -c config.json -o "$TMP_DIR/bad_protected" 2>/dev/null; then
    echo "FAIL [protected access]: expected compilation failure"
    exit 1
fi
echo "PASS: protected member inaccessible from outside class"

# 31. Singleton classes share state across imports and retry failed initialization.
cat > "$TMP_DIR/singleton.env" <<'EOF'
NAME=from-file
EOF
mkdir -p "$TMP_DIR/Shared"
cat > "$TMP_DIR/Shared/Settings.o" <<'EOF'
use Lib.Env.Environment;

namespace Shared {
    singleton class Settings {
        public array values;
        public integer changes = 0;

        function constructor() {
            print "initializing";
            Environment environment = new Environment();
            this.values = environment.loadEnv(environment.get("O_SINGLETON_ENV_PATH"));
        }
    }
}
EOF
cat > "$TMP_DIR/singleton_worker.o" <<'EOF'
namespace Workers;
use Shared.Settings;

class Worker {
    public Shared.Settings settings;

    function constructor() {
        this.settings = new Shared.Settings();
    }

    function update() {
        this.settings.changes += 1;
        this.settings.values["NAME"] = "updated";
    }
}
EOF
cat > "$TMP_DIR/singleton_test.o" <<EOF
use Lib.Env.Environment;
use Shared.Settings as SharedSettings;
include "$TMP_DIR/singleton_worker.o";

namespace Other {
    singleton class Settings {
        public integer changes = 99;
    }
}

singleton class Recursive {
    function constructor() {
        new Recursive();
    }
}

singleton class Retry {
    function constructor() {
        Environment environment = new Environment();
        if (environment.get("O_SINGLETON_RETRY") == "first") {
            environment.overwrite("O_SINGLETON_RETRY", "second");
            throw "first initialization failed";
        }
        print "retry succeeded";
    }
}

class Ordinary {
    public integer value = 0;
}

class Base {
    public integer value = 4;
}

singleton class Service extends Base {}

function main() {
    print "before";
    Shared.Settings first = new Shared.Settings();
    print first.values["NAME"];
    Worker worker = new Worker();
    worker.update();
    Shared.Settings second = new Shared.Settings();
    print second.changes;
    print second.values["NAME"];
    print first.values["NAME"];
    SharedSettings alias = new SharedSettings();
    print alias.changes;
    Other.Settings other = new Other.Settings();
    print other.changes;
    Ordinary a = new Ordinary();
    Ordinary b = new Ordinary();
    a.value = 7;
    print b.value;
    Service service = new Service();
    service.value = 8;
    Service again = new Service();
    print again.value;
    try {
        new Retry();
    } catch (string error) {
        print error;
    }
    new Retry();
    new Retry();
    try {
        new Recursive();
    } catch (string error) {
        print error;
    }
    try {
        new Recursive();
    } catch (string error) {
        print error;
    }
}
EOF
"$OC" "$TMP_DIR/singleton_test.o" -c config.json -o "$TMP_DIR/singleton_test"
out_singleton="$(O_SINGLETON_ENV_PATH="$TMP_DIR/singleton.env" O_SINGLETON_RETRY=first "$TMP_DIR/singleton_test")"
expected_singleton=$'before\ninitializing\nfrom-file\n1\nupdated\nupdated\n1\n99\n0\n8\nfirst initialization failed\nretry succeeded\nRecursive initialization of singleton Recursive\nRecursive initialization of singleton Recursive'
assert_eq "$expected_singleton" "$out_singleton" "singleton sharing, lazy construction, and retry"

cat > "$TMP_DIR/singleton_bad_ctor.o" <<'EOF'
singleton class Settings {
    function constructor(string path = "file") {}
}
EOF
cat > "$TMP_DIR/singleton_bad_new.o" <<'EOF'
singleton class Settings {}
function main() { Settings s = new Settings("file"); }
EOF
cat > "$TMP_DIR/singleton_bad_extend.o" <<'EOF'
singleton class Settings {}
class Other extends Settings {}
EOF
cat > "$TMP_DIR/singleton_bad_access.o" <<'EOF'
singleton class Settings {
    private function constructor() {}
}
EOF
for case in ctor new extend access; do
    if "$OC" "$TMP_DIR/singleton_bad_$case.o" -c config.json --emit-cpp \
        -o "$TMP_DIR/invalid.cpp" >"$TMP_DIR/singleton_error" 2>&1; then
        echo "FAIL [singleton $case]: expected compilation failure"
        exit 1
    fi
    if ! grep -qi 'singleton' "$TMP_DIR/singleton_error"; then
        echo "FAIL [singleton $case]: missing singleton diagnostic"
        exit 1
    fi
done
echo "PASS: invalid singleton declarations and construction rejected"

cat > "$TMP_DIR/singleton_alias.json" <<'EOF'
{"keywords":{"singleton":["one and only"]}}
EOF
cat > "$TMP_DIR/singleton_alias.o" <<'EOF'
one and only class Counter {
    integer value = 0;
}
function main() {
    Counter first = new Counter();
    first.value = 7;
    Counter second = new Counter();
    print second.value;
}
EOF
"$OC" "$TMP_DIR/singleton_alias.o" -c "$TMP_DIR/singleton_alias.json" -o "$TMP_DIR/singleton_alias"
assert_eq "7" "$("$TMP_DIR/singleton_alias")" "singleton keyword alias"

bash ./tests/run_http_tests.sh
bash ./tests/run_json_tests.sh
bash ./tests/run_array_tests.sh
bash ./tests/run_match_tests.sh
bash ./tests/run_regex_tests.sh
bash ./tests/run_env_tests.sh
bash ./tests/run_dates_tests.sh
echo "All tests passed!"
