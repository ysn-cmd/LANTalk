// voice_engine.h - LAN Sesli Sohbet: ses + ag cekirdegi (GUI'den bagimsiz)
//
// Windows only (WASAPI uzerinden miniaudio + Winsock UDP).
// main_gui.cpp ve main_cli.cpp bu modulu kullanir; yeni bir arayuz eklemek
// istersen sadece bu API'yi cagirman yeterli.
//
// Mimari:
//  - Full mesh P2P: her istemci sesini DOGRUDAN her peer'a UDP ile yollar (sunucu yok)
//  - Codec YOK: ham PCM (48kHz, mono, 16-bit). LAN'da bant genisligi sorun degil,
//    encode/decode gecikmesinden kacinmak MS'i minimuma indirmek icin daha degerli.
//  - Peer basina ~120ms jitter tavani; asan ornekler en eskiden atilir (gecikme birikmez).
//  - Basit RMS esikli sessizlik kapisi: bos mikrofonda paket gonderilmez.
//
// GUVENLIK NOTU: Protokolde kimlik dogrulama / sifreleme YOK. Sadece guvendigin
// kapali bir LAN'da (yurt agi gibi) kullan.

#pragma once

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

namespace VoiceEngine {

// ---------------- Ayarlar ----------------
inline constexpr int       SAMPLE_RATE        = 48000;
inline constexpr int       CHANNELS           = 1;
inline constexpr uint16_t  LISTEN_PORT        = 5005;                        // Tum arkadaslarda AYNI olmali
inline constexpr int16_t   SILENCE_RMS        = 250;                         // Bu esigin altinda paket gonderilmez
inline constexpr size_t    MAX_JITTER_SAMPLES = (SAMPLE_RATE / 1000) * 120;  // ~120ms peer basina tavan
inline constexpr ma_uint32 MAX_FRAMES_PER_CB  = 4096;                        // audio thread'de heap alloc olmasin
inline constexpr int       ACTIVE_TIMEOUT_MS  = 500;                         // bu sureden uzun paket yoksa "pasif"

struct Peer {
    std::string           ip;
    sockaddr_in           addr{};
    std::mutex            mtx;
    std::deque<int16_t>   buf;
    std::atomic<int64_t>  lastRecvMs{0};
};

struct PeerInfo {
    std::string ip;
    bool        active = false;
};

namespace detail {
    inline std::vector<std::unique_ptr<Peer>> g_peers;
    inline std::shared_mutex        g_peersMutex;
    inline SOCKET                   g_sock = INVALID_SOCKET;
    inline std::atomic<bool>        g_running{false};
    inline std::atomic<bool>        g_muted{false};
    inline std::thread              g_recvThread;
    inline ma_device                g_device;
    inline bool                     g_deviceInited = false;
    inline thread_local int32_t     s_mixBuf[MAX_FRAMES_PER_CB];

    inline int64_t nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    inline Peer* findPeerByIpLocked(const in_addr& a) {
        for (auto& p : g_peers)
            if (p->addr.sin_addr.s_addr == a.s_addr) return p.get();
        return nullptr;
    }

    inline void recvLoop() {
        std::vector<char> buffer(4096);
        sockaddr_in from{};
        int fromLen = sizeof(from);
        while (g_running.load()) {
            int n = recvfrom(g_sock, buffer.data(), (int)buffer.size(), 0, (sockaddr*)&from, &fromLen);
            if (n <= 0) {
                if (!g_running.load()) break;
                continue;
            }
            std::shared_lock<std::shared_mutex> lock(g_peersMutex);
            Peer* p = findPeerByIpLocked(from.sin_addr);
            if (!p) continue; // listede olmayan gonderici -> yok say
            p->lastRecvMs.store(nowMs());

            const int16_t* samples = reinterpret_cast<const int16_t*>(buffer.data());
            size_t count = n / sizeof(int16_t);
            std::lock_guard<std::mutex> plock(p->mtx);
            p->buf.insert(p->buf.end(), samples, samples + count);
            while (p->buf.size() > MAX_JITTER_SAMPLES) p->buf.pop_front();
        }
    }

    inline void dataCallback(ma_device*, void* pOutput, const void* pInput, ma_uint32 frameCount) {
        ma_uint32 fc = std::min(frameCount, MAX_FRAMES_PER_CB);

        std::shared_lock<std::shared_mutex> lock(g_peersMutex);

        // --- Mikrofonu tum peer'lara gonder (susturulmamissa ve RMS esigi gecerse) ---
        if (pInput && !g_muted.load()) {
            const int16_t* in = reinterpret_cast<const int16_t*>(pInput);
            int64_t sumSq = 0;
            for (ma_uint32 i = 0; i < fc; ++i) sumSq += (int64_t)in[i] * in[i];
            double rms = fc ? std::sqrt((double)sumSq / fc) : 0.0;
            if (rms >= SILENCE_RMS) {
                for (auto& p : g_peers) {
                    sendto(g_sock, reinterpret_cast<const char*>(in),
                           (int)(fc * sizeof(int16_t)), 0,
                           (sockaddr*)&p->addr, sizeof(p->addr));
                }
            }
        }

        // --- Gelen peer seslerini karistir ---
        std::memset(s_mixBuf, 0, fc * sizeof(int32_t));
        for (auto& p : g_peers) {
            std::lock_guard<std::mutex> plock(p->mtx);
            ma_uint32 take = (ma_uint32)std::min((size_t)fc, p->buf.size());
            for (ma_uint32 i = 0; i < take; ++i) s_mixBuf[i] += p->buf[i];
            p->buf.erase(p->buf.begin(), p->buf.begin() + take);
        }

        int16_t* out = reinterpret_cast<int16_t*>(pOutput);
        for (ma_uint32 i = 0; i < fc; ++i) {
            int32_t v = s_mixBuf[i];
            v = std::max(-32768, std::min(32767, v));
            out[i] = (int16_t)v;
        }
        for (ma_uint32 i = fc; i < frameCount; ++i) out[i] = 0; // guvenlik payi
    }
} // namespace detail

// ---------------- Public API ----------------

// UDP connect "hilesi": paket gitmez, sadece isletim sistemi hangi yerel
// arayuzu kullanacagini secer -> LAN IP'ni ogrenmenin en pratik yolu.
inline std::string GetLocalIp() {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET) return "";
    sockaddr_in target{};
    target.sin_family = AF_INET;
    target.sin_port = htons(80);
    inet_pton(AF_INET, "8.8.8.8", &target.sin_addr);
    if (connect(s, (sockaddr*)&target, sizeof(target)) != 0) { closesocket(s); return ""; }
    sockaddr_in local{};
    int len = sizeof(local);
    std::string result;
    if (getsockname(s, (sockaddr*)&local, &len) == 0) {
        char buf[64] = {0};
        inet_ntop(AF_INET, &local.sin_addr, buf, sizeof(buf));
        result = buf;
    }
    closesocket(s);
    return result;
}

inline bool Init() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;

    detail::g_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (detail::g_sock == INVALID_SOCKET) return false;

    sockaddr_in local{};
    local.sin_family      = AF_INET;
    local.sin_addr.s_addr = INADDR_ANY;
    local.sin_port        = htons(LISTEN_PORT);
    if (bind(detail::g_sock, (sockaddr*)&local, sizeof(local)) == SOCKET_ERROR) return false;

    detail::g_running.store(true);
    detail::g_recvThread = std::thread(detail::recvLoop);

    ma_device_config cfg   = ma_device_config_init(ma_device_type_duplex);
    cfg.capture.pDeviceID  = nullptr;
    cfg.capture.format     = ma_format_s16;
    cfg.capture.channels   = CHANNELS;
    cfg.playback.pDeviceID = nullptr;
    cfg.playback.format    = ma_format_s16;
    cfg.playback.channels  = CHANNELS;
    cfg.sampleRate         = SAMPLE_RATE;
    cfg.dataCallback       = detail::dataCallback;
    cfg.periodSizeInFrames = SAMPLE_RATE / 50; // ~20ms

    if (ma_device_init(nullptr, &cfg, &detail::g_device) != MA_SUCCESS) return false;
    detail::g_deviceInited = true;
    if (ma_device_start(&detail::g_device) != MA_SUCCESS) return false;

    return true;
}

inline void Shutdown() {
    detail::g_running.store(false);
    if (detail::g_deviceInited) {
        ma_device_uninit(&detail::g_device);
        detail::g_deviceInited = false;
    }
    if (detail::g_sock != INVALID_SOCKET) {
        closesocket(detail::g_sock); // recvfrom'u kirar -> thread cikar
        detail::g_sock = INVALID_SOCKET;
    }
    if (detail::g_recvThread.joinable()) detail::g_recvThread.join();
    WSACleanup();
}

inline bool AddPeer(const std::string& ip) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(LISTEN_PORT);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) return false;

    std::unique_lock<std::shared_mutex> lock(detail::g_peersMutex);
    for (auto& p : detail::g_peers)
        if (p->addr.sin_addr.s_addr == addr.sin_addr.s_addr) return false; // zaten listede

    auto peer = std::make_unique<Peer>();
    peer->ip   = ip;
    peer->addr = addr;
    detail::g_peers.push_back(std::move(peer));
    return true;
}

inline void RemovePeer(const std::string& ip) {
    std::unique_lock<std::shared_mutex> lock(detail::g_peersMutex);
    detail::g_peers.erase(
        std::remove_if(detail::g_peers.begin(), detail::g_peers.end(),
            [&](const std::unique_ptr<Peer>& p) { return p->ip == ip; }),
        detail::g_peers.end());
}

inline std::vector<PeerInfo> GetPeers() {
    std::shared_lock<std::shared_mutex> lock(detail::g_peersMutex);
    std::vector<PeerInfo> result;
    int64_t now = detail::nowMs();
    for (auto& p : detail::g_peers) {
        PeerInfo info;
        info.ip     = p->ip;
        info.active = (now - p->lastRecvMs.load()) < ACTIVE_TIMEOUT_MS;
        result.push_back(info);
    }
    return result;
}

inline void SetMuted(bool muted) { detail::g_muted.store(muted); }
inline bool IsMuted() { return detail::g_muted.load(); }

// ---------------- Basit kalicilik ----------------
// GUI, kullanici "Ekle"ye bastikca burayi otomatik gunceller; kullanicinin
// dosyayi eline surmesi gerekmez. CLI versiyonu icin klasik peers.txt formati.
inline void SavePeersToFile(const std::string& path) {
    std::shared_lock<std::shared_mutex> lock(detail::g_peersMutex);
    std::ofstream f(path, std::ios::trunc);
    for (auto& p : detail::g_peers) f << p->ip << "\n";
}

inline void LoadPeersFromFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        size_t a = line.find_first_not_of(" \t\r\n");
        if (a == std::string::npos || line[a] == '#') continue;
        size_t b = line.find_last_not_of(" \t\r\n");
        AddPeer(line.substr(a, b - a + 1));
    }
}

} // namespace VoiceEngine
