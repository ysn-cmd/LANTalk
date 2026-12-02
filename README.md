# LANTalk

LAN Sesli Sohbet. Yurtta/LAN'da 5-8 kisilik oyun gruplari icin, **sunucu olmadan** calisan,
minimum gecikmeli P2P mesh sesli sohbet uygulamasi. Discord/TeamSpeak gibi
internet uzerinden gitmiyor, disaridan hic hop yok - ses direkt LAN'daki
arkadasinin bilgisayarina gidiyor.

## Neden bu kadar dusuk gecikme?

- **Sunucu yok, full mesh**: Her istemci sesini dogrudan her arkadasina UDP ile yolluyor. Discord gibi bir sunucuya gidip donme (relay) hop'u yok.
- **Codec yok, ham PCM**: 48kHz/mono/16-bit ses hic sikistirilmadan gonderiliyor. LAN'da bant genisligi zaten bol; encode/decode'un getirdigi birkac ms'lik gecikmeden kacinmak, bant genisligi tasarrufundan daha degerli.
- **Kucuk jitter tavani**: Peer basina ~120ms'lik bir tampon var, bunu asan eski ornekler atiliyor - gecikme zamanla birikmiyor.

## Iki versiyon

| | GUI (`voicechat_gui.exe`) | CLI (`voicechat_cli.exe`) |
|---|---|---|
| Kullanim | Pencereden IP yaz, "Ekle"ye bas | `peers.txt` dosyasini elle doldur |
| Onerilen | Arkadaslarin icin (kolay) | Hizli test / scriptleme |

Ikisi de ayni cekirdegi (`voice_engine.h`) kullanir.

## Kurulum ve derleme

Gereksinim: **MinGW-w64 (g++)**, PATH'te olmali. Windows only.

```
git clone https://github.com/ysn-cmd/LANTalk
cd LANTalk
build_gui.bat
```

Bu, `voicechat_gui.exe` uretir. CLI icin `build_cli.bat` calistir.

## Kullanim (GUI)

1. `voicechat_gui.exe`'yi calistir.
2. Pencerede kendi LAN IP'ni gorursun - bunu arkadaslarina soyle.
3. Arkadasinin IP'sini yaz, "Ekle"ye bas. O da seni kendi penceresine eklesin.
4. Karsilikli eklendiginizde ses akmaya baslar (liste "aktif" gosterir).
5. Mikrofonu "Mikrofon ACIK/KAPALI" butonuyla kontrol edersin.

Eklenen peer'lar otomatik olarak `peers_saved.txt`'e kaydedilir (dosyayi
elle acmana gerek yok, sadece bir sonraki acilista listeyi hatirlamak icin).

## Kullanim (CLI)

```
copy peers.example.txt peers.txt
REM peers.txt'i ac, arkadaslarinin IP'lerini yaz (kendi IP'ni ekleme)
build_cli.bat
voicechat_cli.exe
```

## Proje yapisi

```
voice_engine.h        - ses (miniaudio/WASAPI) + ag (UDP mesh) cekirdegi
main_gui.cpp           - Dear ImGui tabanli GUI
main_cli.cpp           - konsol versiyonu
miniaudio.h            - ses kutuphanesi (public domain / MIT-0)
imgui/                 - Dear ImGui core + Win32/DirectX11 backend (MIT)
build_gui.bat          - GUI derleme
build_cli.bat          - CLI derleme
peers.example.txt      - CLI icin ornek peer listesi
```

## Guvenlik notu

Protokolde kimlik dogrulama ve sifreleme **yok** (duz UDP, duz PCM). Sadece
guvendigin kapali bir LAN'da (yurt agi gibi) kullan; herkese acik veya
guvenilmeyen bir aga maruz birakma.

## Gelistirme fikirleri (katkida bulunmak istersen)

- UDP broadcast ile otomatik peer kesfi (elle IP yazma derdini kaldirir)
- Push-to-talk (VAD'a ek/yerine tus kontrolu)
- WASAPI exclusive mode ile birkac ms daha dusuk gecikme
- Opus codec (LAN'da bant genisligi sorun degil ama paket boyutu onemliyse)

## Lisans

MIT - bkz. [LICENSE](LICENSE). Bu proje [miniaudio](https://github.com/mackron/miniaudio)
ve [Dear ImGui](https://github.com/ocornut/imgui) kutuphanelerini kendi
lisanslari altinda kullanir.
