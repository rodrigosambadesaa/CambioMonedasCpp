#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <unistd.h>
#endif
#include "server_http.h"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/select.h>
#endif

namespace {

bool numeric(const std::string &s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c){return std::isdigit(c) != 0;});
}

std::string lowercase(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){return static_cast<char>(std::tolower(c));});
    return s;
}

std::string trim(std::string input) {
    const auto start = input.find_first_not_of(" \r\n\t");
    if (start == std::string::npos) return "";
    const auto end = input.find_last_not_of(" \r\n\t");
    return input.substr(start, end - start + 1);
}

bool nonnegative_size(const std::string &s, size_t &value) {
    if (!numeric(s)) return false;
    try {
        size_t used = 0;
        unsigned long long n = std::stoull(s, &used);
        if (used != s.size() || n > std::numeric_limits<size_t>::max()) return false;
        value = static_cast<size_t>(n);
        return true;
    } catch (...) { return false; }
}

#ifdef _WIN32
using HttpSocket = SOCKET;
const HttpSocket InvalidHttpSocket = INVALID_SOCKET;
void close_http(HttpSocket s) { closesocket(s); }
#else
using HttpSocket = int;
const HttpSocket InvalidHttpSocket = -1;
void close_http(HttpSocket s) { close(s); }
#endif

/* Resource ownership stays correct if an error response throws. */
struct HttpSocketGuard {
    HttpSocket handle;
    explicit HttpSocketGuard(HttpSocket h) : handle(h) {}
    ~HttpSocketGuard() { if (handle != InvalidHttpSocket) close_http(handle); }
    HttpSocketGuard(const HttpSocketGuard &) = delete;
    HttpSocketGuard &operator=(const HttpSocketGuard &) = delete;
};

void send_http(HttpSocket client, int code, const std::string &reason,
               const std::string &mime, const std::string &content) {
    std::string header = "HTTP/1.1 " + std::to_string(code) + " " + reason + "\r\n"
        "Content-Type: " + mime + "\r\n"
        "Content-Length: " + std::to_string(content.size()) + "\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n\r\n";
    std::string response = header + content;
    std::size_t sent = 0;
    while (sent < response.size()) {
        auto size = static_cast<int>(std::min<std::size_t>(response.size() - sent, 8192));
        /* A peer can abort between recv and send. MSG_NOSIGNAL prevents
           a SIGPIPE from terminating the entire Unix server. */
#ifdef MSG_NOSIGNAL
        int n = send(client, response.data() + sent, size, MSG_NOSIGNAL);
#else
        int n = send(client, response.data() + sent, size, 0);
#endif
        if (n <= 0) break;
        sent += static_cast<std::size_t>(n);
    }
}

// A total, monotonic request deadline prevents a client sending one byte
// periodically from keeping this single-thread HTTP server busy forever.
int recv_http_deadline(HttpSocket client, char *buffer, int capacity,
                       std::chrono::steady_clock::time_point deadline,
                       std::size_t idle_timeout_ms) {
    for (;;) {
        auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (remaining <= 0) return -1;
        // SO_RCVTIMEO alone does not bound the preceding select() call.
        // Reset this per-read idle interval after each successful chunk,
        // while preserving the independent 8-second total request deadline.
        auto wait_ms = std::min(remaining,
            static_cast<decltype(remaining)>(idle_timeout_ms));
        timeval timeout{};
        timeout.tv_sec = static_cast<long>(wait_ms / 1000);
        timeout.tv_usec = static_cast<long>((wait_ms % 1000) * 1000);
#ifndef _WIN32
        if (client >= FD_SETSIZE) return -1;
#endif
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(client, &readable);
#ifdef _WIN32
        int ready = select(0, &readable, nullptr, nullptr, &timeout);
#else
        int ready = select(client + 1, &readable, nullptr, nullptr, &timeout);
        if (ready < 0 && errno == EINTR) continue;
#endif
        if (ready <= 0) return -1;
        return recv(client, buffer, capacity, 0);
    }
}

void handle_http(HttpSocket client, std::size_t io_timeout_ms,
                 const HttpBatchHandler &batch, const HttpStockHandler &stock) {
    // Total request deadline = 8 seconds; each individual recv has its own
    // configurable idle deadline (e.g. 750 ms in integration tests).
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(8);
    constexpr std::size_t kMaxBody = 1024 * 1024;
    constexpr std::size_t kMaxHeaders = 32768;
    std::string request;
    char buffer[4096];
    std::size_t header_end = std::string::npos;
    while ((header_end = request.find("\r\n\r\n")) == std::string::npos) {
        if (request.size() > kMaxHeaders) {
            send_http(client, 431, "Request Header Fields Too Large", "text/plain", "Headers Too Large");
            return;
        }
        int n = recv_http_deadline(client, buffer,
                                   static_cast<int>(sizeof(buffer)), deadline, io_timeout_ms);
        if (n <= 0) return;
        request.append(buffer, static_cast<std::size_t>(n));
    }
    if (header_end + 4 > kMaxHeaders) {
        send_http(client, 431, "Request Header Fields Too Large", "text/plain", "Headers Too Large");
        return;
    }
    std::istringstream input(request.substr(0, header_end + 2));
    std::string method, path, protocol, first_line;
    if (!std::getline(input, first_line)) return;
    {
        std::istringstream first(first_line);
        first >> method >> path >> protocol;
    }
    std::string line;
    std::optional<std::size_t> content_length;
    while (std::getline(input, line)) {
        auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string name = lowercase(trim(line.substr(0, colon)));
        // Match the C reference: reject ambiguous framing, even identical lengths.
        if (name == "transfer-encoding") {
            send_http(client, 400, "Bad Request", "text/plain", "Unsupported Transfer-Encoding");
            return;
        }
        if (name == "content-length") {
            std::size_t parsed = 0;
            if (content_length.has_value() || !nonnegative_size(trim(line.substr(colon + 1)), parsed)) {
                send_http(client, 400, "Bad Request", "text/plain", "Invalid Content-Length");
                return;
            }
            content_length = parsed;
        }
    }
    if (method == "POST" && path == "/batch") {
        if (!content_length) {
            send_http(client, 411, "Length Required", "text/plain", "Length Required"); return;
        }
        if (*content_length > kMaxBody) {
            send_http(client, 413, "Payload Too Large", "text/plain", "Payload Too Large"); return;
        }
        std::size_t start = header_end + 4;
        while (request.size() < start + *content_length) {
            int n = recv_http_deadline(client, buffer,
                                   static_cast<int>(sizeof(buffer)), deadline, io_timeout_ms);
            if (n <= 0) return;
            request.append(buffer, static_cast<std::size_t>(n));
        }
        send_http(client, 200, "OK", "text/csv; charset=utf-8",
                  batch(request.substr(start, *content_length)));
        return;
    }
    if (method == "GET" && path == "/health") {
        send_http(client, 200, "OK", "text/plain; charset=utf-8", "OK"); return;
    }
    if (method == "GET" && path == "/export_stock_json") {
        send_http(client, 200, "OK", "application/json; charset=utf-8", stock());
        return;
    }
    send_http(client, 404, "Not Found", "text/plain", "Not Found");
}

} // namespace

int serve_local_http(int port, const HttpBatchHandler &batch,
                     const HttpStockHandler &stock) {
    if (port < 1 || port > 65535) throw std::invalid_argument("Puerto HTTP invalido");
    /* A finite lifetime enables accurate leak/FD checks under Valgrind.
       Production remains unlimited when the variable is not set. */
    std::size_t max_requests = 0;
    if (const char *limit = std::getenv("PROGVORAZ_HTTP_MAX_REQUESTS")) {
        if (!nonnegative_size(limit, max_requests) || max_requests == 0)
            throw std::invalid_argument("Limite HTTP de pruebas invalido");
    }
#ifdef _WIN32
    WSADATA winsock{};
    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0)
        throw std::runtime_error("Winsock no disponible");
    struct WinsockGuard { ~WinsockGuard() { WSACleanup(); } } winsock_guard;
#endif
    HttpSocket listening = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listening == InvalidHttpSocket)
        throw std::runtime_error("No se puede abrir socket HTTP");
    HttpSocketGuard listening_guard(listening);
#ifndef _WIN32
    int reuse = 1;
    setsockopt(listening, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
    sockaddr_in bind_address{};
    bind_address.sin_family = AF_INET;
    bind_address.sin_port = htons(static_cast<unsigned short>(port));
    bind_address.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // 127.0.0.1 ONLY
    if (bind(listening, reinterpret_cast<sockaddr*>(&bind_address), sizeof(bind_address)) != 0 ||
        listen(listening, 16) != 0)
        throw std::runtime_error("No se pudo escuchar en 127.0.0.1");
    std::cout << "Servidor HTTP local 127.0.0.1:" << port << std::endl;
    std::size_t served = 0;
    for (;;) {
        if (max_requests && served >= max_requests) break;
        HttpSocket client = accept(listening, nullptr, nullptr);
        if (client == InvalidHttpSocket) continue;
        HttpSocketGuard client_guard(client);
        // A client sending one header byte or an incomplete POST must not
        // monopolize this sequential listener indefinitely. Time out both
        // reads and writes; dropped requests still release the RAII socket.
        const std::size_t timeout_ms = [] {
            const char *raw = std::getenv("PROGVORAZ_HTTP_IO_TIMEOUT_MS");
            std::size_t parsed = 0;
            return raw && nonnegative_size(raw, parsed) && parsed >= 100 &&
                   parsed <= 60000 ? parsed : static_cast<std::size_t>(15000);
        }();
#ifdef _WIN32
        DWORD io_timeout = static_cast<DWORD>(timeout_ms);
        int recv_timeout = setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
            reinterpret_cast<const char *>(&io_timeout), sizeof(io_timeout));
        int send_timeout = setsockopt(client, SOL_SOCKET, SO_SNDTIMEO,
            reinterpret_cast<const char *>(&io_timeout), sizeof(io_timeout));
#else
        timeval io_timeout{};
        io_timeout.tv_sec = static_cast<decltype(io_timeout.tv_sec)>(timeout_ms / 1000);
        io_timeout.tv_usec = static_cast<decltype(io_timeout.tv_usec)>((timeout_ms % 1000) * 1000);
        int recv_timeout = setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
            &io_timeout, sizeof(io_timeout));
        int send_timeout = setsockopt(client, SOL_SOCKET, SO_SNDTIMEO,
            &io_timeout, sizeof(io_timeout));
#endif
        if (recv_timeout != 0 || send_timeout != 0) {
            std::cerr << "HTTP: no se pudo establecer timeout de cliente\n";
            continue;
        }
#ifdef SO_NOSIGPIPE
        int no_sigpipe = 1;
        (void)setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, &no_sigpipe, sizeof(no_sigpipe));
#endif
        try { handle_http(client, timeout_ms, batch, stock); }
        catch (const std::exception &ex) {
            std::cerr << "HTTP: " << ex.what() << '\n';
            try { send_http(client, 500, "Internal Server Error", "text/plain", "Internal Error"); }
            catch (const std::exception &) { /* Client dropped while replying. */ }
        }
        ++served;
    }
    return 0;
}

