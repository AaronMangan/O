#pragma once

// Embedded in generated programs that import Lib.Http.
static constexpr const char* HTTP_HEADERS = R"OHTTP(
#include <curl/curl.h>
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
)OHTTP";

static constexpr const char* HTTP_RUNTIME = R"OHTTP(
constexpr size_t o_http_max_headers = 16384;
constexpr size_t o_http_max_body = 10 * 1024 * 1024;

struct OHttpSocket {
    int fd;
    explicit OHttpSocket(int value) : fd(value) {}
    ~OHttpSocket() { if (fd >= 0) ::close(fd); }
    OHttpSocket(const OHttpSocket&) = delete;
    OHttpSocket& operator=(const OHttpSocket&) = delete;
    int release() { int value = fd; fd = -1; return value; }
};

inline std::string o_http_error(const std::string& action) {
    return action + ": " + std::strerror(errno);
}

inline void o_http_send_all(int fd, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
#ifdef MSG_NOSIGNAL
        ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
#else
        ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, 0);
#endif
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) throw std::runtime_error(o_http_error("HTTP send failed"));
        sent += static_cast<size_t>(n);
    }
}

inline void o_http_reply(int fd, long long status, const std::string& contentType,
                         const std::string& body, bool head = false) {
    if (status < 200 || status > 599 || contentType.empty() ||
        std::any_of(contentType.begin(), contentType.end(), [](unsigned char c) { return c < 32 || c == 127; }) ||
        ((status == 204 || status == 205 || status == 304) && !body.empty())) {
        throw std::runtime_error("Invalid HTTP status or content type");
    }
    std::string response = "HTTP/1.1 " + std::to_string(status) + " Response\r\n"
        "Content-Type: " + contentType + "\r\n";
    if (status != 204 && status != 304)
        response += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    response += "Connection: close\r\n\r\n" + (head ? "" : body);
    o_http_send_all(fd, response);
}

inline long long o_http_listen(long long port) {
    if (port < 0 || port > 65535) throw std::runtime_error("Invalid HTTP port");
    OHttpSocket socket(::socket(AF_INET, SOCK_STREAM, 0));
    if (socket.fd < 0) throw std::runtime_error(o_http_error("HTTP socket failed"));
    int enabled = 1;
    if (::setsockopt(socket.fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)) < 0)
        throw std::runtime_error(o_http_error("HTTP setsockopt failed"));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(static_cast<uint16_t>(port));
    if (::bind(socket.fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0)
        throw std::runtime_error(o_http_error("HTTP bind failed"));
    if (::listen(socket.fd, 16) < 0) throw std::runtime_error(o_http_error("HTTP listen failed"));
    return socket.release();
}

inline long long o_http_port(long long handle) {
    sockaddr_in address{};
    socklen_t size = sizeof(address);
    if (::getsockname(static_cast<int>(handle), reinterpret_cast<sockaddr*>(&address), &size) < 0)
        throw std::runtime_error(o_http_error("HTTP getsockname failed"));
    return ntohs(address.sin_port);
}

inline void o_http_close(long long handle) {
    if (handle < 0 || ::close(static_cast<int>(handle)) < 0)
        throw std::runtime_error(o_http_error("HTTP close failed"));
}

inline bool o_http_token(const std::string& value) {
    if (value.empty()) return false;
    for (unsigned char c : value) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || (c != 0 && std::strchr("!#$%&'*+-.^_`|~", c)))) return false;
    }
    return true;
}

inline OArrayPtr o_http_accept(long long handle) {
    while (true) {
        int fd;
        do { fd = ::accept(static_cast<int>(handle), nullptr, nullptr); } while (fd < 0 && errno == EINTR);
        if (fd < 0) throw std::runtime_error(o_http_error("HTTP accept failed"));
        OHttpSocket client(fd);
#ifdef SO_NOSIGPIPE
        int enabled = 1;
        if (::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) < 0)
            throw std::runtime_error(o_http_error("HTTP setsockopt failed"));
#endif
        timeval timeout{5, 0};
        if (::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0 ||
            ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0)
            throw std::runtime_error(o_http_error("HTTP setsockopt failed"));
        std::string data;
        char buffer[4096];
        size_t end = std::string::npos;
        while ((end = data.find("\r\n\r\n")) == std::string::npos && data.size() <= o_http_max_headers) {
            ssize_t n = ::recv(fd, buffer, sizeof(buffer), 0);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            data.append(buffer, static_cast<size_t>(n));
        }
        int bad = 0;
        if (end == std::string::npos || end + 4 > o_http_max_headers) bad = 400;
        std::string method, target, version;
        size_t contentLength = 0;
        if (!bad) {
            for (size_t i = 0; i < end + 4; ++i) {
                if ((data[i] == '\r' && (i + 1 >= end + 4 || data[i + 1] != '\n')) ||
                    (data[i] == '\n' && (i == 0 || data[i - 1] != '\r'))) {
                    bad = 400;
                    break;
                }
            }
            std::istringstream headers(data.substr(0, end));
            std::string line;
            std::getline(headers, line);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::istringstream requestLine(line);
            std::string extra;
            if (!(requestLine >> method >> target >> version) || (requestLine >> extra) ||
                !o_http_token(method) || target.empty() || target[0] != '/' ||
                std::any_of(target.begin(), target.end(), [](unsigned char c) { return c < 33 || c == 127; }) ||
                (version != "HTTP/1.1" && version != "HTTP/1.0")) bad = 400;
            bool hasLength = false;
            while (!bad && std::getline(headers, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                size_t colon = line.find(':');
                if (colon == std::string::npos || !o_http_token(line.substr(0, colon))) { bad = 400; break; }
                std::string name = line.substr(0, colon);
                for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                std::string value = line.substr(colon + 1);
                size_t first = value.find_first_not_of(" \t");
                size_t last = value.find_last_not_of(" \t");
                value = first == std::string::npos ? "" : value.substr(first, last - first + 1);
                for (unsigned char c : value) {
                    if ((c < 32 && c != '\t') || c == 127) bad = 400;
                }
                if (name == "transfer-encoding" || name == "expect") { bad = 501; break; }
                if (name == "content-length") {
                    if (hasLength || value.empty()) { bad = 400; break; }
                    hasLength = true;
                    for (char c : value) {
                        if (c < '0' || c > '9') { bad = 400; break; }
                        if (contentLength > (o_http_max_body - static_cast<size_t>(c - '0')) / 10) {
                            bad = 413; break;
                        }
                        contentLength = contentLength * 10 + static_cast<size_t>(c - '0');
                    }
                }
            }
        }
        if (!bad) {
            data.erase(0, end + 4);
            while (data.size() < contentLength) {
                ssize_t n = ::recv(fd, buffer, std::min(sizeof(buffer), contentLength - data.size()), 0);
                if (n < 0 && errno == EINTR) continue;
                if (n <= 0) { bad = 400; break; }
                data.append(buffer, static_cast<size_t>(n));
            }
        }
        if (bad) {
            try { o_http_reply(fd, bad, "text/plain", "Invalid or unsupported HTTP request"); }
            catch (const std::runtime_error& error) { std::cerr << error.what() << '\n'; }
            continue;
        }
        auto result = std::make_shared<OArray>();
        result->items.emplace_back(static_cast<long long>(client.release()));
        result->items.emplace_back(method);
        result->items.emplace_back(target);
        result->items.emplace_back(data.substr(0, contentLength));
        return result;
    }
}

inline void o_http_respond(long long handle, long long status, const std::string& contentType,
                           const std::string& body, bool head) {
    if (handle < 0) throw std::runtime_error("HTTP request already answered");
    OHttpSocket client(static_cast<int>(handle));
    o_http_reply(client.fd, status, contentType, body, head);
}

struct OHttpCurlBody {
    std::string value;
    bool tooLarge = false;
};

inline size_t o_http_write(char* data, size_t size, size_t count, void* context) {
    auto* body = static_cast<OHttpCurlBody*>(context);
    if (size != 0 && count > (o_http_max_body - body->value.size()) / size) {
        body->tooLarge = true;
        return 0;
    }
    size_t bytes = size * count;
    body->value.append(data, bytes);
    return bytes;
}

template <typename T>
inline void o_http_setopt(CURL* curl, CURLoption option, T value) {
    CURLcode code = curl_easy_setopt(curl, option, value);
    if (code != CURLE_OK)
        throw std::runtime_error(std::string("HTTP configuration failed: ") + curl_easy_strerror(code));
}

inline OArrayPtr o_http_request(const std::string& method, const std::string& url,
                               const std::string& contentType, const std::string& body) {
    if (!o_http_token(method) ||
        std::any_of(contentType.begin(), contentType.end(), [](unsigned char c) { return c < 32 || c == 127; }) ||
        (method == "HEAD" && !body.empty()))
        throw std::runtime_error("Invalid HTTP method or content type");
    CURL* raw = curl_easy_init();
    if (!raw) throw std::runtime_error("Could not initialize libcurl");
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(raw, curl_easy_cleanup);
    curl_slist* rawHeaders = nullptr;
    if (!contentType.empty()) {
        rawHeaders = curl_slist_append(nullptr, ("Content-Type: " + contentType).c_str());
        if (!rawHeaders) throw std::runtime_error("Could not allocate HTTP headers");
    }
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(rawHeaders, curl_slist_free_all);
    OHttpCurlBody response;
    char error[CURL_ERROR_SIZE] = {};
    o_http_setopt(raw, CURLOPT_URL, url.c_str());
#if LIBCURL_VERSION_NUM >= 0x075500
    o_http_setopt(raw, CURLOPT_PROTOCOLS_STR, "http,https");
#else
    o_http_setopt(raw, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
    o_http_setopt(raw, CURLOPT_CUSTOMREQUEST, method.c_str());
    o_http_setopt(raw, CURLOPT_FOLLOWLOCATION, 0L);
    o_http_setopt(raw, CURLOPT_NOSIGNAL, 1L);
    o_http_setopt(raw, CURLOPT_CONNECTTIMEOUT, 5L);
    o_http_setopt(raw, CURLOPT_TIMEOUT, 30L);
    o_http_setopt(raw, CURLOPT_WRITEFUNCTION, o_http_write);
    o_http_setopt(raw, CURLOPT_WRITEDATA, &response);
    o_http_setopt(raw, CURLOPT_ERRORBUFFER, error);
    if (method == "HEAD") o_http_setopt(raw, CURLOPT_NOBODY, 1L);
    if (rawHeaders) o_http_setopt(raw, CURLOPT_HTTPHEADER, rawHeaders);
    if (method != "HEAD" && (method != "GET" || !body.empty())) {
        o_http_setopt(raw, CURLOPT_POSTFIELDS, body.data());
        o_http_setopt(raw, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    }
    CURLcode code = curl_easy_perform(raw);
    long status = 0;
    if (code == CURLE_OK) {
        code = curl_easy_getinfo(raw, CURLINFO_RESPONSE_CODE, &status);
    }
    auto result = std::make_shared<OArray>();
    result->items.emplace_back(static_cast<long long>(status));
    result->items.emplace_back(response.value);
    result->items.emplace_back(code == CURLE_OK ? std::string() :
        (response.tooLarge ? "HTTP response exceeds 10 MiB" :
         (error[0] ? std::string(error) : std::string(curl_easy_strerror(code)))));
    return result;
}
)OHTTP";
