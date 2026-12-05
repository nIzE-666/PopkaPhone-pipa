// PopkaLink Windows Host (popkalink-host.exe) — единый нативный демон для Windows 11:
//   - Parsec Virtual Display Adapter + DXGI Desktop Duplication + отдельный 1000 Гц слой курсора,
//   - Аппаратный кодер Media Foundation HEVC/H.264 Low-Latency (NVENC / AMF),
//   - USB (adb forward, без CDC-NCM) + Wi-Fi UDP/NACK (X25519 + AES-256-GCM, 6-значный пейринг),
//   - WASAPI Loopback 48 кГц стерео на 4 динамика pipa,
//   - Тач/жесты pipa -> Windows + общая мышь/клавиатура за край экрана + хоткей Win+Alt+P,
//   - PopkaTV прямой каст видео (HTTP 127.0.0.1:47205 + Range-сервер :47206),
//   - Управление по JSON-строкам через stdin/stdout (для Electron win-mirror трея и CLI).
#include "transport.h"
#include "audio.h"
#include "capture.h"
#include "cast_server.h"
#include "encoder.h"
#include "input.h"
#include "proto.h"
#include "vdd.h"

#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

using namespace popkalink;

namespace {

uint64_t nowNs() {
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch())
                        .count());
}

std::atomic<bool> *g_quitSignal = nullptr;

BOOL WINAPI consoleCtrlHandler(DWORD ctrlType) {
    if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_BREAK_EVENT
        || ctrlType == CTRL_CLOSE_EVENT || ctrlType == CTRL_LOGOFF_EVENT
        || ctrlType == CTRL_SHUTDOWN_EVENT) {
        if (g_quitSignal)
            g_quitSignal->store(true, std::memory_order_release);
        return TRUE;
    }
    return FALSE;
}

bool isPrivateIpv4(const std::string &ip) {
    if (ip.rfind("192.168.", 0) == 0 || ip.rfind("10.", 0) == 0)
        return true;
    if (ip.rfind("172.", 0) == 0) {
        size_t dot = ip.find('.', 4);
        if (dot != std::string::npos) {
            try {
                int second = std::stoi(ip.substr(4, dot - 4));
                return second >= 16 && second <= 31;
            } catch (...) {}
        }
    }
    return false;
}

std::string localLanIp(const std::string &peerIp = {}) {
    // 1. Точный выбор интерфейса по таблице маршрутизации Windows до IP планшета (обходит WSL2/Docker/VPN!).
    if (!peerIp.empty()) {
        SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s != INVALID_SOCKET) {
            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_port = htons(kUdpPort);
            if (inet_pton(AF_INET, peerIp.c_str(), &dst.sin_addr) == 1
                && connect(s, reinterpret_cast<sockaddr *>(&dst), sizeof(dst)) == 0) {
                sockaddr_in local{};
                int len = sizeof(local);
                if (getsockname(s, reinterpret_cast<sockaddr *>(&local), &len) == 0) {
                    char buf[64] = {};
                    if (inet_ntop(AF_INET, &local.sin_addr, buf, sizeof(buf))) {
                        closesocket(s);
                        return std::string(buf);
                    }
                }
            }
            closesocket(s);
        }
    }
    // 2. Fallback: перебор локальных адресов (192.168/16, 10/8, 172.16/12).
    char name[256] = {};
    if (gethostname(name, sizeof(name)) != 0) return "127.0.0.1";
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_INET;
    if (getaddrinfo(name, nullptr, &hints, &res) != 0 || !res) return "127.0.0.1";
    std::string best = "127.0.0.1";
    for (addrinfo *p = res; p; p = p->ai_next) {
        auto *sin = reinterpret_cast<sockaddr_in *>(p->ai_addr);
        char buf[64] = {};
        inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf));
        std::string ip(buf);
        if (isPrivateIpv4(ip)) {
            best = ip;
            break;
        }
    }
    freeaddrinfo(res);
    return best;
}

std::mutex g_outMutex;
void emitEvent(const std::string &jsonLine) {
    std::lock_guard<std::mutex> g(g_outMutex);
    std::printf("%s\n", jsonLine.c_str());
    std::fflush(stdout);
}

std::string jsonEscape(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c >= 0x20) out.push_back(char(c));
    }
    return out;
}

int safeStoi(const std::string &s, int defVal) {
    try { return std::stoi(s); } catch (...) { return defVal; }
}

bool isStrictYoutubeUrl(const std::string &url) {
    size_t schemeEnd = url.find("://");
    if (schemeEnd == std::string::npos) return false;
    std::string scheme = url.substr(0, schemeEnd);
    if (scheme != "http" && scheme != "https") return false;
    size_t hostStart = schemeEnd + 3;
    size_t pathStart = url.find_first_of("/?#", hostStart);
    std::string hostPort = (pathStart == std::string::npos) ? url.substr(hostStart) : url.substr(hostStart, pathStart - hostStart);
    if (hostPort.find('@') != std::string::npos) return false; // отклоняем userinfo-подмену хоста
    size_t colon = hostPort.find(':');
    std::string host = (colon == std::string::npos) ? hostPort : hostPort.substr(0, colon);
    for (char &ch : host) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    std::string path = (pathStart == std::string::npos) ? "" : url.substr(pathStart);
    if (host == "youtu.be")
        return path.size() > 1 && path[0] == '/';
    if (host == "youtube.com" || host == "www.youtube.com" || host == "m.youtube.com")
        return path.rfind("/watch", 0) == 0 || path.rfind("/shorts/", 0) == 0 || path.rfind("/live/", 0) == 0;
    return false;
}

// Для YouTube watch/shorts URL (MSE blob:) извлекаем прямой URL потока через yt-dlp (если установлен),
// чтобы не передавать HTML-страницу напрямую в GStreamer playbin на планшете.
std::string resolvePlayableUrl(const std::string &url) {
    if (!isStrictYoutubeUrl(url))
        return url;
    // Базовая защита от инъекции аргументов в командную строку
    if (url.find('"') != std::string::npos || url.find('\n') != std::string::npos || url.find('\r') != std::string::npos)
        return {};
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE rPipe = nullptr, wPipe = nullptr;
    if (!CreatePipe(&rPipe, &wPipe, &sa, 0))
        return {};
    SetHandleInformation(rPipe, HANDLE_FLAG_INHERIT, 0);
    HANDLE nulErr = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wPipe;
    si.hStdError = (nulErr != INVALID_HANDLE_VALUE) ? nulErr : wPipe;
    PROCESS_INFORMATION pi{};
    std::string cmd = "yt-dlp -f \"best[ext=mp4]/best\" -g --no-playlist -- \"" + url + "\"";
    bool ok = CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi) != 0;
    CloseHandle(wPipe);
    if (nulErr != INVALID_HANDLE_VALUE) CloseHandle(nulErr);
    std::string out;
    if (ok) {
        // Читаем stdout параллельно с работой yt-dlp (исключает 4 КБ pipe deadlock!).
        std::thread reader([&] {
            char buf[4096];
            DWORD got = 0;
            while (out.size() < 65536 && ReadFile(rPipe, buf, sizeof(buf), &got, nullptr) && got > 0)
                out.append(buf, got);
        });
        if (WaitForSingleObject(pi.hProcess, 6000) == WAIT_TIMEOUT)
            TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        if (reader.joinable()) reader.join();
    }
    CloseHandle(rPipe);
    // Берём первую строку, начинающуюся с http:// или https://
    size_t pos = 0;
    while (pos < out.size()) {
        size_t eol = out.find_first_of("\r\n", pos);
        std::string line = (eol == std::string::npos) ? out.substr(pos) : out.substr(pos, eol - pos);
        if (line.rfind("https://", 0) == 0 || line.rfind("http://", 0) == 0)
            return line;
        if (eol == std::string::npos) break;
        pos = eol + 1;
    }
    return {};
}

std::string defaultKeysPath() {
    const char *appData = std::getenv("APPDATA");
    if (appData && *appData)
        return std::string(appData) + "\\PopkaLink\\keys.conf";
    return "popkalink_keys.conf";
}

} // namespace

int main(int argc, char **argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    std::string wifiHost = "192.168.1.100";
    std::string adbPath = "C:\\adb\\adb.exe";
    int reqW = 2160, reqH = 1350, reqHz = 60, bitrateMbps = 32;
    bool useVdd = true;
    bool preferHevc = true;
    bool fullRange = false;
    bool audioOn = false;
    bool startSecondDisplay = true;
    bool sharedEdgeOn = false;
    WinInputEngine::Edge sharedEdge = WinInputEngine::Edge::Right;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return (i + 1 < argc) ? std::string(argv[++i]) : ""; };
        if (a == "--wifi") wifiHost = next();
        else if (a == "--adb") adbPath = next();
        else if (a == "--width") reqW = std::clamp(safeStoi(next(), reqW), 640, 3840);
        else if (a == "--height") reqH = std::clamp(safeStoi(next(), reqH), 480, 2160);
        else if (a == "--fps") reqHz = std::clamp(safeStoi(next(), reqHz), 30, 144);
        else if (a == "--bitrate") bitrateMbps = std::clamp(safeStoi(next(), bitrateMbps), 4, 150);
        else if (a == "--no-vdd") useVdd = false;
        else if (a == "--h264") preferHevc = false;
        else if (a == "--full-range") fullRange = true;
        else if (a == "--audio") audioOn = true;
        else if (a == "--shared-only") startSecondDisplay = false;
        else if (a == "--edge") {
            std::string e = next();
            sharedEdgeOn = (e != "none" && !e.empty());
            if (e == "left") sharedEdge = WinInputEngine::Edge::Left;
            else if (e == "top") sharedEdge = WinInputEngine::Edge::Top;
            else if (e == "bottom") sharedEdge = WinInputEngine::Edge::Bottom;
            else sharedEdge = WinInputEngine::Edge::Right;
        }
    }

    std::atomic<bool> quit{false};
    std::atomic<bool> streamingDisplay{startSecondDisplay};
    std::atomic<bool> audioEnabled{audioOn};
    std::atomic<bool> forceKey{true};
    std::atomic<int> pendingPortrait{-1}; // -1=нет, 0=альбом, 1=портрет
    std::atomic<uint32_t> movieSid{1};

    VirtualDisplay vdd;
    DxgiCapture capture;
    WinHwEncoder encoder;
    WasapiLoopback audio;
    WinInputEngine input;
    DualTransport transport;
    CastServer castServer;

    std::mutex shapeMutex;
    std::unordered_map<uint64_t, std::vector<uint8_t>> shapeCache;

    std::mutex helloMutex;
    auto sendHello = [&] {
        std::lock_guard<std::mutex> hg(helloMutex);
        const int cw = capture.width();
        const int ch = capture.height();
        if (cw <= 0 || ch <= 0) return; // не шлём преждевременный Hello с width=0 до инициализации capture+encoder
        char js[256];
        std::snprintf(js, sizeof(js),
                      "{\"role\":\"host\",\"name\":\"popkalink-win\",\"codec\":\"%s\",\"width\":%d,\"height\":%d,"
                      "\"fps\":%d,\"fullRange\":%s,\"audio\":%s}",
                      encoder.isHevc() ? "hevc" : "h264", cw, ch, reqHz,
                      fullRange ? "true" : "false", audioEnabled.load() ? "true" : "false");
        transport.sendControl(Hello, reinterpret_cast<const uint8_t *>(js), std::strlen(js));
    };

    auto sendSwitchMode = [&](uint8_t mode) {
        transport.sendControl(SwitchMode, &mode, 1);
    };

    // Подключаем виртуальный дисплей (Parsec VDD) если активен режим 2-го монитора
    MonitorInfo mon{};
    if (useVdd && streamingDisplay.load()) {
        vdd.attach(reqW, reqH, reqHz);
        mon = vdd.targetMonitor();
    } else {
        if (!VirtualDisplay::findVirtualOrSecondaryMonitor(mon))
            mon = VirtualDisplay::primaryMonitor();
    }
    input.setTargetMonitorRect(mon.rect);

    // Запускаем транспорт USB (adb forward) + Wi-Fi UDP/NACK
    transport.start(
        wifiHost, adbPath, defaultKeysPath(),
        [&](uint8_t type, const uint8_t *body, size_t len) {
            switch (type) {
            case Hello:
                sendHello();
                sendSwitchMode(streamingDisplay.load() ? 1 : 0);
                forceKey.store(true);
                emitEvent("{\"event\":\"connected\",\"route\":\"" + transport.activeRoute() + "\"}");
                break;
            case Recover:
                forceKey.store(true);
                break;
            case ShapeNeed:
                if (len >= 8) {
                    uint64_t sid = rd64(body);
                    std::lock_guard<std::mutex> g(shapeMutex);
                    auto it = shapeCache.find(sid);
                    if (it != shapeCache.end())
                        transport.sendControl(Shape, it->second.data(), it->second.size());
                }
                break;
            case Touch:
                if (len >= 18)
                    input.injectTouch(body[0], rdF32(body + 2), rdF32(body + 6), rdF32(body + 10), rdF32(body + 14));
                break;
            case Key:
                if (len >= 13) {
                    std::string txt(reinterpret_cast<const char *>(body + 13), len - 13);
                    input.injectKeyFromQt(body[0] != 0, rd32(body + 1), rd32(body + 9), txt);
                }
                break;
            case Rotation:
                if (len >= 6) {
                    const uint16_t rot = rd16(body + 0);
                    const uint16_t lw = rd16(body + 2);
                    const uint16_t lh = rd16(body + 4);
                    const bool wantPort = (lw > 0 && lh > 0) ? (lw < lh) : ((rot % 180) != 0);
                    pendingPortrait.store(wantPort ? 1 : 0);
                } else if (len >= 2) {
                    const uint16_t rot = rd16(body + 0);
                    pendingPortrait.store((rot % 180) != 0 ? 1 : 0);
                }
                break;
            case SwitchMode:
                if (len >= 1) {
                    const bool on = body[0] != 0;
                    streamingDisplay.store(on);
                    if (on) forceKey.store(true);
                    emitEvent(std::string("{\"event\":\"mode\",\"secondDisplay\":") + (on ? "true}" : "false}"));
                }
                break;
            case Telemetry: {
                std::string raw(reinterpret_cast<const char *>(body), len);
                emitEvent("{\"event\":\"telemetry\",\"data\":" + raw + "}");
                break;
            }
            case Clipboard:
                if (len > 1) {
                    std::string txt(reinterpret_cast<const char *>(body + 1), len - 1);
                    WinInputEngine::setClipboardUtf8(txt);
                    emitEvent("{\"event\":\"clipboard\",\"source\":\"tablet\"}");
                }
                break;
            case Ping:
                if (len >= 8) {
                    uint8_t out[16];
                    std::memcpy(out, body, 8);
                    wr64(out + 8, nowNs());
                    transport.sendControl(Pong, out, sizeof(out));
                }
                break;
            case MovieState:
                if (len >= 13) {
                    std::string st(reinterpret_cast<const char *>(body + 13), len - 13);
                    emitEvent("{\"event\":\"movie_state\",\"state\":" + std::to_string(int(body[4]))
                              + ",\"text\":\"" + jsonEscape(st) + "\"}");
                }
                break;
            default:
                break;
            }
        },
        [&](const std::string &code) {
            emitEvent("{\"event\":\"pair_code\",\"code\":\"" + jsonEscape(code) + "\"}");
        },
        [&](bool isConn, const std::string &route) {
            if (isConn) {
                sendHello();
                forceKey.store(true);
                emitEvent("{\"event\":\"connected\",\"route\":\"" + jsonEscape(route) + "\"}");
            } else {
                input.onDisconnected();
                emitEvent("{\"event\":\"disconnected\",\"route\":\"disconnected\"}");
            }
        });

    // Глобальный хоткей Win+Alt+P и edge-crossing для общей мыши/клавиатуры
    WinInputEngine::Callbacks icb;
    icb.onToggleModeHotkey = [&] {
        bool next = !streamingDisplay.load();
        streamingDisplay.store(next);
        sendSwitchMode(next ? 1 : 0);
        if (next) forceKey.store(true);
        emitEvent(std::string("{\"event\":\"mode\",\"secondDisplay\":") + (next ? "true}" : "false}"));
    };
    icb.onSharedMouse = [&](int kind, int buttons, float x, float y, int wx, int wy) {
        uint8_t b[14];
        b[0] = uint8_t(kind);
        b[1] = uint8_t(buttons);
        wrF32(b + 2, x);
        wrF32(b + 6, y);
        wr16(b + 10, uint16_t(int16_t(wx)));
        wr16(b + 12, uint16_t(int16_t(wy)));
        transport.sendControl(Mouse, b, sizeof(b));
    };
    icb.onSharedKey = [&](bool down, uint32_t qtKey, uint32_t mods, const std::string &txt) {
        std::vector<uint8_t> b(13 + txt.size());
        b[0] = down ? 1 : 0;
        wr32(b.data() + 1, qtKey);
        wr32(b.data() + 5, 0);
        wr32(b.data() + 9, mods);
        if (!txt.empty()) std::memcpy(b.data() + 13, txt.data(), txt.size());
        transport.sendControl(Key, b.data(), b.size());
    };
    icb.onSharedFocusChanged = [&](bool active) {
        if (active) {
            std::string clip = WinInputEngine::getClipboardUtf8();
            const size_t maxClip = transport.isUsbConnected() ? 65535 : 1180;
            if (clip.size() > maxClip) {
                size_t cut = maxClip;
                while (cut > 0 && (uint8_t(clip[cut]) & 0xC0) == 0x80)
                    --cut;
                clip.resize(cut);
            }
            if (!clip.empty()) {
                std::vector<uint8_t> b(1 + clip.size());
                b[0] = 0;
                std::memcpy(b.data() + 1, clip.data(), clip.size());
                transport.sendControl(Clipboard, b.data(), b.size());
            }
        }
        emitEvent(std::string("{\"event\":\"shared_input\",\"active\":") + (active ? "true}" : "false}"));
    };
    input.setEdgeCrossing(sharedEdge, sharedEdgeOn);
    input.startHooks(std::move(icb));

    // Локальный сервер PopkaTV (YouTube Chrome extension + локальные файлы)
    // Асинхронная очередь resolvePlayableUrl, чтобы yt-dlp не блокировал apiLoop (/timeline, /stop).
    std::atomic<uint32_t> castReqSeq{0};
    CastServer::Callbacks ccb;
    ccb.onOpen = [&](const CastRequest &cr) {
        const uint32_t seq = ++castReqSeq;
        std::thread([&, cr, seq] {
            std::string playUrl = resolvePlayableUrl(cr.url);
            if (quit.load() || castReqSeq.load() != seq)
                return;
            if (playUrl.empty()) {
                emitEvent("{\"event\":\"cast_error\",\"reason\":\"yt-dlp unavailable or stream not extractable\"}");
                return;
            }
            uint32_t sid = ++movieSid;
            std::vector<uint8_t> b(25 + playUrl.size());
            wr32(b.data() + 0, sid);
            wr64(b.data() + 4, uint64_t(cr.mediaUs));
            wr32(b.data() + 12, uint32_t(cr.rateMilli));
            wr64(b.data() + 16, nowNs());
            b[24] = cr.localAudio ? 1 : 0;
            std::memcpy(b.data() + 25, playUrl.data(), playUrl.size());
            transport.sendControl(MovieOpen, b.data(), b.size());
            emitEvent("{\"event\":\"cast_open\",\"url\":\"" + jsonEscape(playUrl) + "\"}");
        }).detach();
    };
    ccb.onTimeline = [&](int64_t mediaUs, int32_t rateMilli) {
        uint8_t b[24];
        wr32(b + 0, movieSid.load());
        wr64(b + 4, uint64_t(mediaUs));
        wr32(b + 12, uint32_t(rateMilli));
        wr64(b + 16, nowNs());
        transport.sendControl(MovieTime, b, sizeof(b));
    };
    ccb.onStop = [&] {
        uint8_t b[4];
        wr32(b, movieSid.load());
        transport.sendControl(MovieStop, b, sizeof(b));
        forceKey.store(true);
    };
    castServer.start(localLanIp(wifiHost), std::move(ccb));

    // Аудио WASAPI Loopback -> pipa (режем на <=240 кадров = 960 Б, чтобы укладываться в 1500 Б MTU на Wi-Fi UDP!)
    std::atomic<uint32_t> audioSeq{0};
    auto startAudioIfNeeded = [&] {
        if (audioEnabled.load() && !audio.running()) {
            audio.start([&](const int16_t *pcm, size_t frames, uint32_t rate, uint8_t ch) {
                if (!transport.isConnected() || !audioEnabled.load()) return;
                constexpr size_t kMaxFramesPerPkt = 240; // ~5 мс @ 48 кГц -> 960 Б PCM (< MTU!)
                size_t offset = 0;
                while (offset < frames) {
                    const size_t nFrames = std::min(kMaxFramesPerPkt, frames - offset);
                    const size_t pcmBytes = nFrames * ch * sizeof(int16_t);
                    std::vector<uint8_t> b(18 + pcmBytes);
                    wr32(b.data() + 0, ++audioSeq);
                    wr64(b.data() + 4, nowNs() / 1000);
                    wr32(b.data() + 12, rate);
                    b[16] = ch;
                    b[17] = 1; // S16LE
                    std::memcpy(b.data() + 18, pcm + offset * ch, pcmBytes);
                    transport.sendControl(Audio, b.data(), b.size());
                    offset += nFrames;
                }
            });
        } else if (!audioEnabled.load() && audio.running()) {
            audio.stop();
        }
    };
    startAudioIfNeeded();

    // Поток команд управления из stdin (от Electron win-mirror или CLI)
    std::atomic<HANDLE> stdinHandle{nullptr};
    std::thread stdinThread([&] {
        HANDLE h = nullptr;
        if (DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS))
            stdinHandle.store(h, std::memory_order_release);
        std::string line;
        while (!quit.load() && std::getline(std::cin, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line == "quit" || line == "stop") {
                quit.store(true);
                break;
            } else if (line == "pair") {
                transport.triggerPairing();
            } else if (line == "mode:display") {
                streamingDisplay.store(true);
                sendSwitchMode(1);
                forceKey.store(true);
            } else if (line == "mode:tablet") {
                streamingDisplay.store(false);
                sendSwitchMode(0);
            } else if (line == "audio:on") {
                audioEnabled.store(true);
                startAudioIfNeeded();
            } else if (line == "audio:off") {
                audioEnabled.store(false);
                startAudioIfNeeded();
            } else if (line.rfind("edge:", 0) == 0) {
                std::string e = line.substr(5);
                if (e == "off" || e == "none") input.setEdgeCrossing(WinInputEngine::Edge::None, false);
                else if (e == "left") input.setEdgeCrossing(WinInputEngine::Edge::Left, true);
                else if (e == "top") input.setEdgeCrossing(WinInputEngine::Edge::Top, true);
                else if (e == "bottom") input.setEdgeCrossing(WinInputEngine::Edge::Bottom, true);
                else input.setEdgeCrossing(WinInputEngine::Edge::Right, true);
            } else if (line.rfind("brightness:", 0) == 0) {
                int pct = safeStoi(line.substr(11), 50);
                uint8_t b[2] = {uint8_t(std::clamp(pct, 1, 100)), 0};
                transport.sendControl(Brightness, b, 2);
            } else if (line.rfind("castfile:", 0) == 0) {
                std::string url = castServer.serveLocalFile(line.substr(9));
                if (!url.empty()) {
                    uint32_t sid = ++movieSid;
                    std::vector<uint8_t> b(25 + url.size());
                    wr32(b.data() + 0, sid);
                    wr64(b.data() + 4, 0);
                    wr32(b.data() + 12, 1000);
                    wr64(b.data() + 16, nowNs());
                    b[24] = 1; // звук на динамики планшета
                    std::memcpy(b.data() + 25, url.data(), url.size());
                    transport.sendControl(MovieOpen, b.data(), b.size());
                }
            } else if (line == "caststop") {
                uint8_t b[4];
                wr32(b, movieSid.load());
                transport.sendControl(MovieStop, b, 4);
                forceKey.store(true);
            }
        }
        // EOF на stdin (закрылся родительский Electron/CLI) -> чисто выходим и отключаем Parsec VDD!
        quit.store(true);
    });

    emitEvent("{\"event\":\"ready\",\"virtualDisplay\":" + std::string(vdd.isVirtualActive() ? "true" : "false")
              + ",\"width\":" + std::to_string(mon.width) + ",\"height\":" + std::to_string(mon.height)
              + ",\"hz\":" + std::to_string(mon.hz) + ",\"castPort\":47205}");

    // Главный цикл захвата DXGI -> аппаратный кодер -> USB/Wi-Fi
    g_quitSignal = &quit;
    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);

    uint32_t frameId = 0;
    bool captureReady = false;
    bool encoderReady = false;
    int capFailStreak = 0;
    CapturedFrame capFrame;
    EncodedPacket encPkt;

    while (!quit.load(std::memory_order_relaxed)) {
        // Если хост стартовал в режиме --shared-only, а затем пользователь переключил режим в 2-й монитор,
        // динамически подключаем виртуальный Parsec VDD.
        if (streamingDisplay.load() && useVdd && !vdd.isVirtualActive()) {
            if (vdd.attach(reqW, reqH, reqHz)) {
                mon = vdd.targetMonitor();
                input.setTargetMonitorRect(mon.rect);
                capture.shutdown();
                encoder.close();
                captureReady = encoderReady = false;
                capFailStreak = 0;
            }
        }

        // Динамический поворот виртуального монитора вслед за поворотом pipa (unrotated portrait/landscape mode -> DXGI 100% валиден)
        int wantPort = pendingPortrait.exchange(-1);
        if (wantPort >= 0 && vdd.isVirtualActive()) {
            const int tw = wantPort ? std::min(reqW, reqH) : std::max(reqW, reqH);
            const int th = wantPort ? std::max(reqW, reqH) : std::min(reqW, reqH);
            vdd.setMode(tw, th, reqHz, 0);
            mon = vdd.targetMonitor();
            input.setTargetMonitorRect(mon.rect);
            capture.shutdown();
            encoder.close();
            captureReady = encoderReady = false;
        }

        if (!streamingDisplay.load() || !transport.isConnected()) {
            Sleep(25);
            continue;
        }

        if (!captureReady) {
            captureReady = capture.init(mon.deviceName);
            if (!captureReady) {
                ++capFailStreak;
                std::fprintf(stderr, "capture.init failed for target monitor (%d), retrying...\n", capFailStreak);
                if (capFailStreak >= 3) {
                    capFailStreak = 0;
                    // После сна ПК или смены топологии мониторов пересканируем/переподключаем VDD.
                    if (useVdd) {
                        vdd.detach();
                        vdd.attach(reqW, reqH, reqHz);
                        mon = vdd.targetMonitor();
                    } else if (!VirtualDisplay::findVirtualOrSecondaryMonitor(mon)) {
                        mon = VirtualDisplay::primaryMonitor();
                    }
                    input.setTargetMonitorRect(mon.rect);
                }
                Sleep(300);
                continue;
            }
            capFailStreak = 0;
            input.setTargetMonitorRect(capture.desktopRect());
        }

        if (!encoderReady) {
            encoderReady = encoder.open(capture.width(), capture.height(), reqHz, bitrateMbps * 1000000, preferHevc, fullRange);
            if (!encoderReady) {
                std::fprintf(stderr, "encoder.open failed (%dx%d @ %d), retrying...\n", capture.width(), capture.height(), reqHz);
                Sleep(500);
                continue;
            }
            sendHello();
            emitEvent("{\"event\":\"encoder\",\"name\":\"" + jsonEscape(encoder.name()) + "\",\"codec\":\""
                      + std::string(encoder.isHevc() ? "hevc" : "h264") + "\"}");
        }

        if (!capture.acquire(uint32_t(std::max(4, 1000 / std::max(30, reqHz))), capFrame, fullRange)) {
            capture.shutdown();
            encoder.close();
            captureReady = encoderReady = false;
            continue;
        }

        // 1. Отправляем курсор немедленно (мимо очереди видеокадров!)
        if (capFrame.cursor.updated) {
            uint64_t sentShapeId = capFrame.cursor.shapeId;
            if (capFrame.cursor.shapeChanged && !capFrame.cursor.shapeBgra.empty()) {
                uint16_t sw = capFrame.cursor.shapeW;
                uint16_t sh = capFrame.cursor.shapeH;
                int16_t hx = capFrame.cursor.hotX;
                int16_t hy = capFrame.cursor.hotY;
                std::vector<uint8_t> bgra = capFrame.cursor.shapeBgra;
                // По Wi-Fi UDP уменьшаем HiDPI-курсоры (>64x64) в 2x, чтобы уложиться в 16 КБ без потери формы.
                while (!transport.isUsbConnected() && bgra.size() > 16384 && sw >= 2 && sh >= 2) {
                    const uint16_t nw = sw / 2;
                    const uint16_t nh = sh / 2;
                    std::vector<uint8_t> small(size_t(nw) * size_t(nh) * 4);
                    for (uint16_t y = 0; y < nh; ++y) {
                        for (uint16_t x = 0; x < nw; ++x) {
                            const size_t si = (size_t(y * 2) * sw + size_t(x * 2)) * 4;
                            const size_t di = (size_t(y) * nw + size_t(x)) * 4;
                            std::memcpy(&small[di], &bgra[si], 4);
                        }
                    }
                    sw = nw; sh = nh; hx /= 2; hy /= 2;
                    bgra = std::move(small);
                }
                const bool fitsTransport = transport.isUsbConnected() || bgra.size() <= 16384;
                if (fitsTransport) {
                    std::vector<uint8_t> sb(17 + bgra.size());
                    wr64(sb.data() + 0, sentShapeId);
                    wr16(sb.data() + 8, sw);
                    wr16(sb.data() + 10, sh);
                    wr16(sb.data() + 12, uint16_t(hx));
                    wr16(sb.data() + 14, uint16_t(hy));
                    sb[16] = 0; // BGRA
                    std::memcpy(sb.data() + 17, bgra.data(), bgra.size());
                    transport.sendControl(Shape, sb.data(), sb.size());
                    std::lock_guard<std::mutex> g(shapeMutex);
                    if (shapeCache.size() > 64) shapeCache.clear();
                    shapeCache[sentShapeId] = std::move(sb);
                } else {
                    sentShapeId = 0;
                }
            }
            uint8_t cb[18];
            wrF32(cb + 0, capFrame.cursor.normX);
            wrF32(cb + 4, capFrame.cursor.normY);
            wr64(cb + 8, sentShapeId);
            cb[16] = capFrame.cursor.visible ? 1 : 0;
            cb[17] = 0;
            transport.sendControl(Cursor, cb, sizeof(cb));
        }

        // 2. Кодируем и отправляем видеокадр
        if (capFrame.hasVideo) {
            if (forceKey.exchange(false))
                encoder.requestKeyFrame();
            if (encoder.encodeNv12(capFrame.nv12.data(), capFrame.nv12.size(), capFrame.captureUs, encPkt)
                && !encPkt.data.empty()) {
                uint8_t flags = (encPkt.keyFrame ? VideoKeyFrame : 0)
                              | (encPkt.isHevc ? VideoCodecHevc : 0)
                              | (fullRange ? VideoFullRange : 0);
                transport.sendVideoFrame(++frameId, encPkt.ptsUs, flags, encPkt.data.data(), encPkt.data.size());
            }
        }
    }

    audio.stop();
    castServer.stop();
    input.stopHooks();
    capture.shutdown();
    encoder.close();
    transport.stop();
    vdd.detach();
    if (stdinThread.joinable()) {
        HANDLE h = stdinHandle.exchange(nullptr, std::memory_order_acq_rel);
        if (h) {
            CancelSynchronousIo(h);
            CloseHandle(h);
        }
        stdinThread.join();
    }
    CoUninitialize();
    return 0;
}
