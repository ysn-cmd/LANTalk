// main_cli.cpp - LAN Sesli Sohbet, konsol versiyonu
// Ayni cekirdegi (voice_engine.h) kullanir; GUI istemeyenler ya da hizli test icin.
//
// Derleme: build_cli.bat
// Kullanim: voicechat_cli.exe [peers.txt]
//   peers.txt icinde her satirda bir arkadas IP'si olur (bkz. peers.example.txt)

#include "voice_engine.h"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    std::string peersFile = (argc > 1) ? argv[1] : "peers.txt";

    if (!VoiceEngine::Init()) {
        std::cerr << "Ses/ag baslatilamadi (baska bir kopya calisiyor olabilir, port "
                  << VoiceEngine::LISTEN_PORT << ")\n";
        return 1;
    }

    std::cout << "Senin LAN IP'n: " << VoiceEngine::GetLocalIp() << "\n";

    VoiceEngine::LoadPeersFromFile(peersFile);
    auto peers = VoiceEngine::GetPeers();
    if (peers.empty()) {
        std::cerr << peersFile << " icinde gecerli bir IP bulunamadi.\n";
        VoiceEngine::Shutdown();
        return 1;
    }
    std::cout << peers.size() << " peer yuklendi:\n";
    for (auto& p : peers) std::cout << "  - " << p.ip << "\n";

    std::cout << "\nBaglanti hazir. Cikmak icin Enter'a bas.\n";
    std::cin.get();

    VoiceEngine::Shutdown();
    return 0;
}
