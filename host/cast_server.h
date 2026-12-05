// PopkaTV — локальный HTTP-сервер прямого каста видео (Step 4):
//   - 127.0.0.1:47205: REST API для Chrome-расширения (YouTube) и Electron UI (`POST /cast`, `POST /timeline`, `POST /stop`),
//   - 0.0.0.0:47206: HTTP Range-сервер локальных видеофайлов (MP4/MKV/WebM) напрямую на планшет без перекодировки!
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace popkalink {

struct CastRequest {
    std::string url;
    int64_t mediaUs = 0;
    int32_t rateMilli = 1000;
    bool localAudio = false;
};

class CastServer {
public:
    struct Callbacks {
        std::function<void(const CastRequest &req)> onOpen;
        std::function<void(int64_t mediaUs, int32_t rateMilli)> onTimeline;
        std::function<void()> onStop;
    };

    CastServer() = default;
    ~CastServer();

    bool start(const std::string &lanIp, Callbacks cb);
    void stop();

    // Регистрирует локальный файл и возвращает URL http://<lanIp>:47206/media/<token> для MovieOpen
    std::string serveLocalFile(const std::string &filePath);

private:
    void apiLoop();
    void mediaLoop();
    void handleApiClient(uintptr_t sock);
    void handleMediaClient(uintptr_t sock);

    std::string m_lanIp;
    Callbacks m_cb;
    std::atomic<bool> m_running{false};
    std::atomic<uintptr_t> m_apiListen{~uintptr_t(0)};
    std::atomic<uintptr_t> m_mediaListen{~uintptr_t(0)};
    std::thread m_apiThread;
    std::thread m_mediaThread;

    struct MediaWorker {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;
    };

    std::mutex m_workersMutex;
    std::vector<MediaWorker> m_mediaWorkers;
    std::set<uintptr_t> m_activeMediaSocks;

    std::mutex m_fileMutex;
    std::string m_currentFilePath;
    std::string m_currentToken;
};

} // namespace popkalink
