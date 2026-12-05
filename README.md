# Basit FM

Basit FM, Başkent FK ile Kartal SK arasındaki bir maçı teknik direktör koltuğundan izleyebileceğiniz, Windows için bir **2D futbol menajerliği prototipi**. Takımınızın oyun anlayışını değiştirin, bir oyuncuya tıklayıp özelliklerini inceleyin ve kararlarının sahaya nasıl yansıdığını takip edin.

**[Windows x64 için güncel oyunu indir (.zip)](https://github.com/KarabulutCan/basit-fm/releases/latest/download/Basit-FM-Windows-x64.zip)** · [GitHub sürüm sayfası](https://github.com/KarabulutCan/basit-fm/releases/latest)

ZIP’i bir klasöre çıkarıp içindeki **Basit FM.exe** dosyasını çalıştırın. Kadro ve yazı tipleri yanındaki `assets` klasöründedir. Oynamak için Windows x64 ve OpenGL 4.6 destekleyen bir grafik sürücüsü gerekir. Paket, yerel oyuncu kararlarıyla doğrudan oynanabilir.

![Başkent FK ile Kartal SK maçının ikinci yarısında canlı saha, skor ve takım istatistikleri](docs/mac-merkezi.png)

## Maç merkezinde

- **Canlı saha.** İki takım 4-4-2 ile başlar. Oyuncular topa yönelir, kramponlarıyla kontrol eder, baskı altında pas arar ve kanattan gelen ortalara koşu yapar.
- **Oyuncu kartı.** Sahadan veya kadro listesinden bir oyuncu seçin. Kartta 10 teknik, 5 karakteristik ve 5 fiziksel puan, güncel enerji ve yerel maçtaki karar tercihleri görünür. Enerji azaldıkça hız ve hızlanma düşer.
- **Maça müdahale.** Ev sahibi için temkinli, dengeli veya hücum anlayışını seçin. Analiz panelinden iki takımın şutlarını, isabetli şutlarını, paslarını ve top kapmalarını karşılaştırın.

| Tuş | İşlev |
| --- | --- |
| Boşluk | Duraklat, devam et veya ikinci yarıyı başlat |
| H | 1× ve 8× hızları arasında geçiş yap |
| F | Devreyi 64× hızla sonuna kadar oynat |
| M | Maç sesini aç veya kapat |
| F3 | Tanılama bilgilerini göster |
| Esc | Oyundan çık |

## Oyuncular nasıl karar veriyor?

Her oyuncunun kendi profili, karar zamanı ve son maç olaylarına dair hafızası vardır. İsteğe bağlı yerel Qwen modeli, oyuncunun topla ne yapacağı, hücumda takıma nasıl destek olacağı ve savunmada nasıl pozisyon alacağı konusunda öneri verir. Güncel bir öneri kabul edildiğinde oyuncu kartında **Yapay Zeka (QWEN) Kararı** başlığı görünür. Model yanıt verene kadar oyuncu kendi profilinden üretilen planla oynar.

Ollama kullanıyorsanız yerel hizmet çalışırken şu komutla oyunun beklediği modeli indirebilirsiniz.

```powershell
ollama pull qwen3.5:0.8b
```

## Kaynaktan derleme

Oyun ve FMEngine, C++20 ile yazıldı. Windows’ta Visual Studio’nun **C++ ile masaüstü geliştirme** iş yükünü, Windows SDK’yı ve CMake araçlarını kurduktan sonra proje kökünde çalıştırın.

```powershell
.\derle.ps1
```

Betik x64 Release sürümünü derler, CTest kontrollerini çalıştırır ve oyunu `Build/Basit FM/Basit FM.exe` konumuna kurar.

| Dizin | Sorumluluk |
| --- | --- |
| `FMEngine/core/` | EnTT/ECS, sabit zaman adımı, OpenGL, fizik, ses, girdi ve TCP |
| `FMEngine/game/` | Maç kuralları, oyuncular, top, taktik kararlar ve seyirci yayını |
| `FMEngine/llm/` | Ollama bağlantısı, bireysel model önerileri ve kadro üretimi |
| `FMEngine/app/` | Windows uygulaması, maç merkezi ve oyuncu kartları |

TCP üzerinden maç izleme, özel kadro kullanımı ve üçüncü taraf kütüphaneler için [FMEngine rehberine](FMEngine/README.md) bakın. Uygulanan futbol kuralları ve prototipin kapsamı [maç kurallarında](FMEngine/game/MAC_KURALLARI.md) açıklanmıştır. Kod üzerinde çalışmaya [ajan rehberiyle](AGENTS.md) başlayabilirsiniz.
