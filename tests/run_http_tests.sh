#!/usr/bin/env bash
set -euo pipefail

tmp_dir="$(mktemp -d)"
server_pid=""
cleanup() {
    if [ -n "$server_pid" ]; then
        kill "$server_pid" 2>/dev/null || true
        wait "$server_pid" 2>/dev/null || true
    fi
    rm -rf "$tmp_dir"
}
trap cleanup EXIT

cat > "$tmp_dir/server.o" <<'EOF'
use Lib.Http;
use Lib.File;

function main(string portFile) {
    HttpServer server = new HttpServer(0);
    try {
        File port = new File(portFile);
        port.write(string(server.port()));
    } catch (string error) {
        print "Could not write port file: " + error;
        return;
    }
    HttpRequest first = server.accept();
    if (first.verb == "GET" && first.target == "/hello?name=O") {
        first.respond(200, "text/plain", "Hello");
    } else {
        first.respond(404, "text/plain", "Not found");
    }
    HttpRequest second = server.accept();
    if (second.verb == "POST" && second.target == "/echo") {
        second.respond(201, "text/plain", second.body);
    } else {
        second.respond(404, "text/plain", "Not found");
    }
    HttpRequest third = server.accept();
    third.respond(200, "text/plain", "Head body");
    HttpRequest fourth = server.accept();
    fourth.respond(404, "text/plain", "Missing");
    HttpRequest fifth = server.accept();
    fifth.respond(204, "text/plain", "");
    HttpRequest sixth = server.accept();
    sixth.respond(200, "application/json", '{"name":"pikachu","id":25}');
    server.close();
}
EOF

cat > "$tmp_dir/client.o" <<'EOF'
use Lib.Http;
use Lib.Json;

class Pokemon {
    public string url = "";
    public string name = "";
    public integer id = 0;
    function constructor(string url) {
        this.url = url;
    }
    function fetchPokemonData() : HttpResponse {
        return httpGet(this.url);
    }
}

function main(string base) {
    HttpResponse first = httpGet(base + "/hello?name=O");
    print first.status;
    print first.body;
    print first.error == "";
    HttpResponse second = httpPost(base + "/echo", "text/plain", "hello post");
    print second.status;
    print second.body;
    print second.error == "";
    HttpResponse third = httpRequest("HEAD", base + "/head", "", "");
    print third.status;
    print third.body == "";
    print third.error == "";
    HttpResponse missing = httpGet(base + "/missing");
    print missing.status;
    print missing.body;
    print missing.error == "";
    HttpResponse noContent = httpGet(base + "/empty");
    print noContent.status;
    print noContent.body == "";
    print noContent.error == "";
    Pokemon pokemon = new Pokemon(base + "/pokemon/25");
    HttpResponse jsonResponse = pokemon.fetchPokemonData();
    set data = parseJson(jsonResponse.body);
    pokemon.name = string(data["name"]);
    pokemon.id = integer(data["id"]);
    print pokemon.name;
    print pokemon.id;
}
EOF

cat > "$tmp_dir/failure.o" <<'EOF'
use Lib.Http;

function main(string url) {
    HttpResponse response = httpGet(url);
    print response.status;
    print response.error != "";
}
EOF
cat > "$tmp_dir/plain.o" <<'EOF'
function main() {
    print "No HTTP";
}
EOF

./bin/oc "$tmp_dir/server.o" -c config.json -o "$tmp_dir/server"
./bin/oc "$tmp_dir/client.o" -c config.json -o "$tmp_dir/client"
./bin/oc "$tmp_dir/failure.o" -c config.json -o "$tmp_dir/failure"
./bin/oc examples/http_server.o -o "$tmp_dir/example_server"
./bin/oc examples/http_client.o -o "$tmp_dir/example_client"
./bin/oc examples/http_client.o --emit-cpp -o "$tmp_dir/client.cpp"
"${CXX:-c++}" -std=c++17 "$tmp_dir/client.cpp" -lcurl -o "$tmp_dir/emitted_client"
./bin/oc "$tmp_dir/plain.o" -c config.json --emit-cpp -o "$tmp_dir/plain.cpp"
if grep -q 'curl/curl.h' "$tmp_dir/plain.cpp"; then
    echo "FAIL: non-HTTP program unexpectedly requires libcurl"
    exit 1
fi

"$tmp_dir/server" "$tmp_dir/port" >"$tmp_dir/server.log" 2>&1 &
server_pid=$!
for _ in {1..100}; do
    [ -s "$tmp_dir/port" ] && break
    if ! kill -0 "$server_pid" 2>/dev/null; then
        cat "$tmp_dir/server.log"
        echo "FAIL: HTTP server exited during startup"
        exit 1
    fi
    sleep 0.1
done
if [ ! -s "$tmp_dir/port" ]; then
    echo "FAIL: HTTP server did not start"
    exit 1
fi
port="$(cat "$tmp_dir/port")"
url="http://127.0.0.1:$port"

status="$(curl --noproxy '*' --max-time 5 -s -o /dev/null -w '%{http_code}' \
    -H 'Transfer-Encoding: chunked' --data 'bad' "$url/invalid")"
if [ "$status" != "501" ]; then
    echo "FAIL: HTTP server did not reject chunked requests: $status"
    exit 1
fi
status="$(curl --noproxy '*' --max-time 5 -s -o /dev/null -w '%{http_code}' \
    -H 'Content-Length: 1' -H 'Content-Length: 1' --data 'a' "$url/invalid")"
if [ "$status" != "400" ]; then
    echo "FAIL: HTTP server did not reject duplicate content lengths: $status"
    exit 1
fi
status="$(curl --noproxy '*' --max-time 5 -s -o /dev/null -w '%{http_code}' \
    -X POST -H 'Content-Length: 10485761' "$url/invalid")"
if [ "$status" != "413" ]; then
    echo "FAIL: HTTP server did not reject an oversized request: $status"
    exit 1
fi

actual="$(NO_PROXY=127.0.0.1 no_proxy=127.0.0.1 "$tmp_dir/client" "$url")"
expected=$'200\nHello\ntrue\n201\nhello post\ntrue\n200\ntrue\ntrue\n404\nMissing\ntrue\n204\ntrue\ntrue\npikachu\n25'
if [ "$actual" != "$expected" ]; then
    printf 'FAIL: HTTP exchange\nExpected: %s\nActual: %s\n' "$expected" "$actual"
    exit 1
fi
wait "$server_pid"
server_pid=""
actual="$(NO_PROXY=127.0.0.1 no_proxy=127.0.0.1 "$tmp_dir/failure" "$url")"
if [ "$actual" != $'0\ntrue' ]; then
    printf 'FAIL: HTTP connection failure: %s\n' "$actual"
    exit 1
fi
actual="$("$tmp_dir/failure" "file://$tmp_dir/port")"
if [ "$actual" != $'0\ntrue' ]; then
    printf 'FAIL: HTTP client accepted a non-HTTP URL: %s\n' "$actual"
    exit 1
fi
echo "PASS: HTTP client and localhost server"
