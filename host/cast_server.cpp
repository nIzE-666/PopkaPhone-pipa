#include "cast_server.h"
#include "crypto.h"
#include "proto.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace popkalink {

namespace {

bool iequalsPrefix(const std::string &s, size_t pos, const char *lit) {
    size_t n = std::strlen(lit);
    if (pos + n > s.size()) return false;
    for (size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(s[pos + i])) != std::tolower(static_cast<unsigned char>(lit[i])))
            return false;
    return true;
}

std::string findHeaderValue(const std::string &hdrs, const char *name) {
    size_t nameLen = std::strlen(name);
    size_t pos = 0;
    while (pos < hdrs.size()) {
        size_t eol = hdrs.find("\r\n", pos);
        if (eol == std::string::npos) eol = hdrs.size();
        if (eol - pos > nameLen + 1 && iequalsPrefix(hdrs, pos, name) && hdrs[pos + nameLen] == ':') {
            size_t v = pos + nameLen + 1;
            while (v < eol && (hdrs[v] == ' ' || hdrs[v] == '\t')) ++v;
            return hdrs.substr(v, eol - v);
        }
        if (eol == hdrs.size()) break;
        pos = eol + 2;
    }
    return {};
}

bool sendAllSock(SOCKET c, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = send(c, data + sent, int(len - sent), 0);
        if (n <= 0) return false;
        sent += size_t(n);
    }
    return true;
}

std::wstring utf8ToWide(const std::string &s) {
    if (s.empty()) return {};
    int wlen = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (wlen <= 0) return {};
    std::wstring out(size_t(wlen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), wlen);
    return out;
}

std::string jsonStr(const std::string &body, const std::string &key) {
    std::string pat = "\"" + key + "\"";
    size_t pos = body.find(pat);
    if (pos == std::string::npos) return {};
    pos = body.find(':', pos + pat.size());
    if (pos == std::string::npos) return {};
    while (pos + 1 < body.size() && (body[pos + 1] == ' ' || body[pos + 1] == '\t')) ++pos;
    if (pos + 1 >= body.size() || body[pos + 1] != '"') return {};
    std::string out;
    for (size_t i = pos + 2; i < body.size(); ++i) {
        if (body[i] == '\\' && i + 1 < body.size()) {
            char esc = body[++i];
            if (esc == 'u' && i + 4 < body.size()) {
                unsigned code = 0;
                bool ok = true;
                for (int k = 1; k <= 4; ++k) {
                    char c = body[i + k];
                    code <<= 4;
                    if (c >= '0' && c <= '9') code |= unsigned(c - '0');
                    else if (c >= 'a' && c <= 'f') code |= unsigned(c - 'a' + 10);
                    else if (c >= 'A' && c <= 'F') code |= unsigned(c - 'A' + 10);
                    else { ok = false; break; }
                }
                if (ok) {
                    i += 4;
                    if (code < 0x80) out.push_back(char(code));
                    else if (code < 0x800) {
                        out.push_back(char(0xC0 | (code >> 6)));
                        out.push_back(char(0x80 | (code & 0x3F)));
                    } else {
                        out.push_back(char(0xE0 | (code >> 12)));
                        out.push_back(char(0x80 | ((code >> 6) & 0x3F)));
                        out.push_back(char(0x80 | (code & 0x3F)));
                    }
                    continue;
                }
            } else if (esc == 'n') { out.push_back('\n'); continue; }
            else if (esc == 'r') { out.push_back('\r'); continue; }
            else if (esc == 't') { out.push_back('\t'); continue; }
            out.push_back(esc);
        } else if (body[i] == '"') {
            break;
        } else {
            out.push_back(body[i]);
        }
    }
    return out;
}

int64_t jsonInt(const std::string &body, const std::string &key, int64_t defVal) {
    std::string pat = "\"" + key + "\"";
    size_t pos = body.find(pat);
    if (pos == std::string::npos) return defVal;
    pos = body.find(':', pos + pat.size());
    if (pos == std::string::npos) return defVal;
    while (pos + 1 < body.size() && (body[pos + 1] == ' ' || body[pos + 1] == '\t')) ++pos;
    try { return std::stoll(body.substr(pos + 1)); } catch (...) { return defVal; }
}

bool jsonBool(const std::string &body, const std::string &key, bool defVal) {
    std::string pat = "\"" + key + "\"";
    size_t pos = body.find(pat);
    if (pos == std::string::npos) return defVal;
    pos = body.find(':', pos + pat.size());
    if (pos == std::string::npos) return defVal;
    while (pos + 1 < body.size() && (body[pos + 1] == ' ' || body[pos + 1] == '\t')) ++pos;
    if (body.compare(pos + 1, 4, "true") == 0) return true;
    if (body.compare(pos + 1, 5, "false") == 0) return false;
    return defVal;
}

bool isAllowedMediaExt(const std::string &p) {
    static const char *kAllowed[] = {".mp4", ".mkv", ".webm", ".mov", ".m4v", ".avi", ".ts", ".mp3", ".flac", ".ogg"};
    for (const char *ext : kAllowed) {
        size_t n = std::strlen(ext);
        if (p.size() >= n && iequalsPrefix(p, p.size() - n, ext))
            return true;
    }
    return false;
}

std::string mimeForPath(const std::string &p) {
    auto ends = [&](const char *ext) {
        size_t n = std::strlen(ext);
        return p.size() >= n && iequalsPrefix(p, p.size() - n, ext);
    };
    if (ends(".mkv")) return "video/x-matroska";
    if (ends(".webm")) return "video/webm";
    if (ends(".mov")) return "video/quicktime";
    if (ends(".mp3")) return "audio/mpeg";
    if (ends(".flac")) return "audio/flac";
    if (ends(".ogg")) return "audio/ogg";
    return "video/mp4";
}

bool isAllowedOrigin(const std::string &origin) {
    if (origin.empty()) return true;
    return origin.rfind("chrome-extension://", 0) == 0
        || origin.rfind("moz-extension://", 0) == 0
        || origin == "https://www.youtube.com"
        || origin == "https://m.youtube.com";
}

} // namespace

CastServer::~CastServer() {
    stop();
}

bool CastServer::start(const std::string &lanIp, Callbacks cb) {
    stop();
    m_lanIp = lanIp.empty() ? "127.0.0.1" : lanIp;
    m_cb = std::move(cb);
    m_running.store(true);
    m_apiThread = std::thread([this] { apiLoop(); });
    m_mediaThread = std::thread([this] { mediaLoop(); });
    return true;
}

void CastServer::stop() {
    if (!m_running.exchange(false))
        return;
    uintptr_t apiS = m_apiListen.exchange(~uintptr_t(0));
    if (apiS != ~uintptr_t(0)) closesocket(SOCKET(apiS));
    uintptr_t medS = m_mediaListen.exchange(~uintptr_t(0));
    if (medS != ~uintptr_t(0)) closesocket(SOCKET(medS));
    // Немедленно разрываем все активные клиентские медиа-сокеты ДО join(), чтобы stop() не вешал выход хоста до vdd.detach().
    {
        std::lock_guard<std::mutex> g(m_workersMutex);
        for (uintptr_t sock : m_activeMediaSocks) {
            shutdown(SOCKET(sock), SD_BOTH);
            closesocket(SOCKET(sock));
        }
    }
    if (m_apiThread.joinable()) m_apiThread.join();
    if (m_mediaThread.joinable()) m_mediaThread.join();
    std::vector<MediaWorker> workers;
    {
        std::lock_guard<std::mutex> g(m_workersMutex);
        workers.swap(m_mediaWorkers);
    }
    for (auto &w : workers) {
        if (w.thread.joinable()) w.thread.join();
    }
}

std::string CastServer::serveLocalFile(const std::string &filePath) {
    if (!isAllowedMediaExt(filePath))
        return {};
    uint8_t rnd[16]{};
    WinCryptoSession::randomBytes(rnd, sizeof(rnd));
    static const char *kHex = "0123456789abcdef";
    std::string tok;
    tok.reserve(32);
    for (uint8_t b : rnd) {
        tok.push_back(kHex[b >> 4]);
        tok.push_back(kHex[b & 0xF]);
    }
    std::lock_guard<std::mutex> g(m_fileMutex);
    m_currentFilePath = filePath;
    m_currentToken = tok;
    return "http://" + m_lanIp + ":47206/media/" + m_currentToken;
}

void CastServer::apiLoop() {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&one), sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(kCastHttpPort);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (bind(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0 || listen(s, 8) != 0) {
        closesocket(s);
        return;
    }
    m_apiListen.store(uintptr_t(s));
    if (!m_running.load()) {
        if (m_apiListen.exchange(~uintptr_t(0)) == uintptr_t(s)) closesocket(s);
        return;
    }
    while (m_running.load(std::memory_order_relaxed)) {
        SOCKET c = accept(s, nullptr, nullptr);
        if (c == INVALID_SOCKET) break;
        handleApiClient(uintptr_t(c));
        closesocket(c);
    }
    if (m_apiListen.exchange(~uintptr_t(0)) == uintptr_t(s))
        closesocket(s);
}

void CastServer::handleApiClient(uintptr_t sock) {
    SOCKET c = SOCKET(sock);
    DWORD t = 1500;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&t), sizeof(t));
    std::string req;
    char buf[8192];
    size_t bodyPos = std::string::npos;
    size_t contentLen = 0;
    std::string hdrs;
    while (req.size() < 65536) {
        int n = recv(c, buf, sizeof(buf), 0);
        if (n <= 0) break;
        req.append(buf, size_t(n));
        if (bodyPos == std::string::npos) {
            bodyPos = req.find("\r\n\r\n");
            if (bodyPos != std::string::npos) {
                hdrs = req.substr(0, bodyPos);
                std::string cl = findHeaderValue(hdrs, "Content-Length");
                if (!cl.empty()) {
                    try { contentLen = size_t(std::stoull(cl)); } catch (...) { contentLen = 0; }
                }
            }
        }
        if (bodyPos != std::string::npos && req.size() >= bodyPos + 4 + contentLen)
            break;
    }
    if (req.empty()) return;

    const std::string origin = findHeaderValue(hdrs, "Origin");
    const std::string castSrc = findHeaderValue(hdrs, "X-PopkaCast-Source");
    const bool okOrigin = !origin.empty() ? isAllowedOrigin(origin) : (castSrc == "popkatv" || req.rfind("OPTIONS ", 0) == 0);
    if (!okOrigin) {
        const char *r403 = "HTTP/1.1 403 Forbidden\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
        sendAllSock(c, r403, std::strlen(r403));
        shutdown(c, SD_SEND);
        return;
    }

    std::string cors;
    if (!origin.empty()) {
        cors = "Access-Control-Allow-Origin: " + origin + "\r\nVary: Origin\r\n"
               "Access-Control-Allow-Methods: POST, OPTIONS\r\n"
               "Access-Control-Allow-Headers: Content-Type, X-PopkaCast-Source\r\n"
               "Access-Control-Allow-Private-Network: true\r\n";
    }
    cors += "Connection: close\r\n";

    if (req.rfind("OPTIONS ", 0) == 0) {
        std::string resp = "HTTP/1.1 204 No Content\r\n" + cors + "Content-Length: 0\r\n\r\n";
        sendAllSock(c, resp.data(), resp.size());
        shutdown(c, SD_SEND);
        return;
    }

    std::string body = bodyPos != std::string::npos ? req.substr(bodyPos + 4) : "";

    // Из браузерного HTTP API разрешаем ТОЛЬКО http(s):// URL (локальные файлы — строго через доверенный stdin `castfile:`!).
    if (req.rfind("POST /cast", 0) == 0) {
        CastRequest cr;
        cr.url = jsonStr(body, "url");
        if (cr.url.rfind("http://", 0) != 0 && cr.url.rfind("https://", 0) != 0) {
            std::string resp = "HTTP/1.1 400 Bad Request\r\n" + cors
                             + "Content-Type: application/json\r\nContent-Length: 26\r\n\r\n{\"ok\":false,\"err\":\"url\"}";
            sendAllSock(c, resp.data(), resp.size());
            shutdown(c, SD_SEND);
            return;
        }
        cr.mediaUs = jsonInt(body, "mediaUs", 0);
        cr.rateMilli = int32_t(jsonInt(body, "rateMilli", 1000));
        cr.localAudio = jsonBool(body, "localAudio", false);
        if (m_cb.onOpen) m_cb.onOpen(cr);
    } else if (req.rfind("POST /timeline", 0) == 0) {
        int64_t mediaUs = jsonInt(body, "mediaUs", 0);
        int32_t rate = int32_t(jsonInt(body, "rateMilli", 1000));
        if (m_cb.onTimeline) m_cb.onTimeline(mediaUs, rate);
    } else if (req.rfind("POST /stop", 0) == 0) {
        if (m_cb.onStop) m_cb.onStop();
    }

    std::string resp = "HTTP/1.1 200 OK\r\n" + cors
                     + "Content-Type: application/json\r\nContent-Length: 11\r\n\r\n{\"ok\":true}";
    sendAllSock(c, resp.data(), resp.size());
    shutdown(c, SD_SEND);
}

void CastServer::mediaLoop() {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&one), sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(kCastHttpPort + 1);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0 || listen(s, 8) != 0) {
        closesocket(s);
        return;
    }
    m_mediaListen.store(uintptr_t(s));
    if (!m_running.load()) {
        if (m_mediaListen.exchange(~uintptr_t(0)) == uintptr_t(s)) closesocket(s);
        return;
    }
    while (m_running.load(std::memory_order_relaxed)) {
        SOCKET c = accept(s, nullptr, nullptr);
        if (c == INVALID_SOCKET) break;
        std::vector<std::thread> finished;
        {
            std::lock_guard<std::mutex> g(m_workersMutex);
            // Собираем только уже завершившиеся потоки (без блокировки на живых потоках!).
            for (auto it = m_mediaWorkers.begin(); it != m_mediaWorkers.end();) {
                if (it->done && it->done->load(std::memory_order_acquire)) {
                    finished.push_back(std::move(it->thread));
                    it = m_mediaWorkers.erase(it);
                } else {
                    ++it;
                }
            }
            if (m_mediaWorkers.size() >= 16) {
                closesocket(c);
                continue;
            }
            auto doneFlag = std::make_shared<std::atomic<bool>>(false);
            m_activeMediaSocks.insert(uintptr_t(c));
            MediaWorker w;
            w.done = doneFlag;
            w.thread = std::thread([this, c, doneFlag] {
                handleMediaClient(uintptr_t(c));
                {
                    std::lock_guard<std::mutex> lg(m_workersMutex);
                    m_activeMediaSocks.erase(uintptr_t(c));
                }
                shutdown(c, SD_SEND);
                closesocket(c);
                doneFlag->store(true, std::memory_order_release);
            });
            m_mediaWorkers.push_back(std::move(w));
        }
        for (auto &t : finished)
            if (t.joinable()) t.join();
    }
    if (m_mediaListen.exchange(~uintptr_t(0)) == uintptr_t(s))
        closesocket(s);
}

void CastServer::handleMediaClient(uintptr_t sock) {
    SOCKET c = SOCKET(sock);
    DWORD rcvTo = 3000;
    DWORD sndTo = 5000;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&rcvTo), sizeof(rcvTo));
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char *>(&sndTo), sizeof(sndTo));
    std::string req;
    char buf[4096];
    while (req.size() < 16384 && req.find("\r\n\r\n") == std::string::npos) {
        int n = recv(c, buf, sizeof(buf), 0);
        if (n <= 0) break;
        req.append(buf, size_t(n));
    }
    if (req.empty()) return;

    // Разбираем первую строку строго: "<METHOD> <TARGET> HTTP/..."
    size_t sp1 = req.find(' ');
    size_t sp2 = sp1 != std::string::npos ? req.find(' ', sp1 + 1) : std::string::npos;
    if (sp1 == std::string::npos || sp2 == std::string::npos) return;
    std::string method = req.substr(0, sp1);
    std::string target = req.substr(sp1 + 1, sp2 - sp1 - 1);
    bool isHead = (method == "HEAD");
    if (method != "GET" && !isHead) return;

    std::string path, token;
    {
        std::lock_guard<std::mutex> g(m_fileMutex);
        path = m_currentFilePath;
        token = m_currentToken;
    }
    if (path.empty() || token.empty() || target != ("/media/" + token)) {
        const char *r404 = "HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
        sendAllSock(c, r404, std::strlen(r404));
        return;
    }

    std::ifstream file(std::filesystem::path(utf8ToWide(path)), std::ios::binary | std::ios::ate);
    if (!file) {
        const char *r404 = "HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
        sendAllSock(c, r404, std::strlen(r404));
        return;
    }
    int64_t total = int64_t(file.tellg());
    if (total <= 0) {
        std::string hdr = "HTTP/1.1 200 OK\r\nContent-Type: " + mimeForPath(path)
                        + "\r\nAccept-Ranges: bytes\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        sendAllSock(c, hdr.data(), hdr.size());
        return;
    }

    int64_t start = 0, end = total - 1;
    bool partial = false;

    std::string rangeHdr = findHeaderValue(req, "Range");
    if (iequalsPrefix(rangeHdr, 0, "bytes=")) {
        partial = true;
        std::string rval = rangeHdr.substr(6);
        size_t dash = rval.find('-');
        if (dash != std::string::npos) {
            std::string lhs = rval.substr(0, dash);
            std::string rhs = rval.substr(dash + 1);
            if (lhs.empty() && !rhs.empty()) {
                // Суффиксный диапазон: bytes=-N (последние N байт, нужен для moov-атома MP4 в конце файла!)
                try {
                    int64_t suffix = std::stoll(rhs);
                    if (suffix > 0) {
                        start = std::max<int64_t>(0, total - suffix);
                        end = total - 1;
                    }
                } catch (...) {}
            } else {
                try { start = std::stoll(lhs); } catch (...) { start = 0; }
                if (!rhs.empty()) {
                    try { end = std::stoll(rhs); } catch (...) {}
                }
            }
        }
        if (start >= total || start < 0) {
            char r416[160];
            int rlen = std::snprintf(r416, sizeof(r416),
                                     "HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */%lld\r\n"
                                     "Content-Length: 0\r\nConnection: close\r\n\r\n",
                                     (long long)total);
            sendAllSock(c, r416, size_t(rlen));
            return;
        }
        end = std::clamp<int64_t>(end, start, total - 1);
    }

    int64_t length = end - start + 1;
    char hdr[512];
    int hlen = partial
        ? std::snprintf(hdr, sizeof(hdr),
                        "HTTP/1.1 206 Partial Content\r\nContent-Type: %s\r\nAccept-Ranges: bytes\r\n"
                        "Content-Range: bytes %lld-%lld/%lld\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n",
                        mimeForPath(path).c_str(), (long long)start, (long long)end, (long long)total, (long long)length)
        : std::snprintf(hdr, sizeof(hdr),
                        "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nAccept-Ranges: bytes\r\n"
                        "Content-Length: %lld\r\nConnection: close\r\n\r\n",
                        mimeForPath(path).c_str(), (long long)length);
    if (!sendAllSock(c, hdr, size_t(hlen)) || isHead)
        return;

    file.seekg(start, std::ios::beg);
    std::vector<char> chunk(65536);
    int64_t rem = length;
    while (rem > 0 && m_running.load(std::memory_order_relaxed)) {
        size_t want = size_t(std::min<int64_t>(rem, int64_t(chunk.size())));
        file.read(chunk.data(), std::streamsize(want));
        std::streamsize got = file.gcount();
        if (got <= 0) break;
        if (!sendAllSock(c, chunk.data(), size_t(got))) break;
        rem -= got;
    }
}

} // namespace popkalink
