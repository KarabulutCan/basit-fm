# FMEngine

FMEngine, Windows x64 için C++20 ile yazılmış bir 2D motor. Basit FM, bu motoru kullanan futbol uygulamasıdır.

## Çalıştırma

Proje kökündeki `Build/Basit FM/Basit FM.exe` yerel bir maç açar. **Boşluk** duraklatır, devam ettirir ve devre arasında ikinci yarıyı başlatır. **H** 1× ve 8× hızları arasında geçiş yapar. **F** geçerli devreyi aynı simülasyon adımlarıyla sonuna kadar oynatır. **M** sesi açar veya kapatır. **F3** tanılama bilgilerini gösterir. **Esc** pencereyi kapatır.

Proje kökünde PowerShell üzerinden `.\derle.ps1` çalıştırın. Motorun derleme betiği Visual Studio C++ ve CMake ile `BasitFM` hedefini derler, testleri çalıştırır ve oyunu başlangıç kadrosuyla birlikte `Build/Basit FM/` klasörüne paketler. `FMEngine/build/` geliştirici araçlarının ve ara çıktıların klasörüdür.

## Çekirdek

`FMEngine::Core` hedefi yalnızca `core/` ve üçüncü taraf başlıklarını kullanır. Futbol kabuğunun derlemesini kapatmak için CMake yapılandırmasına `-DFMENGINE_BUILD_GAME=OFF` verin. Çekirdek, kendi ECS, GPU, ses ve ağ testleriyle ayrı derlenebilir.

| Alt sistem | Sunduğu işlev |
| --- | --- |
| ECS ve zaman | Her çalışma oturumuna ait EnTT dünyası, sıralı sistemler, 60 Hz sabit adım, duraklatma, devam ve kapanış |
| 2D çizim ve kamera | OpenGL 4.6 Core üçgen grupları, GLSL 4.60, en-boy oranını koruyan kamera, dünya ve ekran koordinatları arasında dönüşüm |
| Ses | XAudio2 üzerinden mono PCM yükleme, oynatma ve sessize alma |
| Ağ | WinSock TCP/IPv4 dinleyici ve istemci, mesaj sınırları, kısmi okuma/yazma, kuyruk sınırı, bağlantı durumu ve gidiş-dönüş süresi |
| Fizik | Hareket integrasyonu, dinamik/sabit daireler, temas çözümü, sekme ve doğru parçasına uzaklık sorgusu |
| Girdi | Klavye ve farede basma, tutma, bırakma, işaretçi konumu, tekerlek ve odak kaybı. XInput kontrolcülerinde düğmeler, analog çubuklar, tetikler ve bağlantı değişimi |
| Asset yönetimi | Anahtara göre bir kez yükleme, ortak yaşam süresi, önbellekten çıkarma ve dosyadan ikili veri okuma |
| Mesaj ve serileştirme | Tür güvenli olay günlüğü, FIFO komut kuyruğu, sabit bayt sıralı ikili okuyucu ve yazıcı |
| Tanılama | Simülasyon adımı, güncelleme ve kare süresi, TCP trafik sayaçları ve RTT |

`Runtime::update()` geçen süreyi tam sayı nanosaniyelerden simülasyon adımlarına dönüştürür. `advance()` aynı sistemleri verilen adım sayısı kadar çağırır. Bir sistem duraklatma istediğinde o adımın kalan sistemleri tamamlanır. Sonraki adım yeniden başlatmaya kadar bekler. Duraklama boyunca biriken duvar saati simülasyona eklenmez.

## Futbol kabuğu

`game/` oyuncuların bileşenlerini, top sahipliğini, taktik konumları, pas ve şut seçimini, skor kurallarını ve maç olaylarını içerir. Gol, kurtarış, ofsayt, kale vuruşu ve korner kararlarını kabuk verir. İki devre 45'er dakikadır. Uygulama kapsamı ve sezon referansları [maç kurallarında](game/MAC_KURALLARI.md) açıklanmıştır.

Maç merkezindeki **Analiz** sekmesi iki takımın canlı sayılarını karşılaştırır. **Kadro** sekmesinde iki on birin herhangi bir oyuncusuna tıklayarak özelliklerini açabilirsiniz. **Olaylar** son sekiz önemli anı sıralar. Zaman çizgisindeki takım renkli noktalar gol dakikalarını gösterir. Ev sahibinin oyun anlayışı panelin altından değiştirilir. İzleyici uyumlu yayıncıdan aynı analizi ve olayları alır.

`game/match_audio.cpp` pas ve şutu vuruş sesine, santra ve devre sınırlarını düdüğe eşler. `game/pitch_renderer.cpp` saha ve oyuncu geometrisini üretir. `game/broadcast.cpp` izleyicinin gördüğü saha durumunun sürümlü ağ biçimini tanımlar. Maç kurallarına ait olaylar ve ağ şeması bu katmandadır.

## Oyuncu özellikleri ve yerel Qwen

Sahadaki bir oyuncuya sol tıklayın. Açılan kart takımını, kadro sırasını, mevkisini, 20 özellik puanını ve canlı enerjisini gösterir. Kadro sekmesinde iki takımın oyuncularının enerjisi karşılaştırılabilir. Başlangıç dizilişinde kaleci, bek, stoper, kanat, merkez orta saha ve santrfor için ayrı profiller vardır.

| Grup | Özellikler |
| --- | --- |
| Teknik | Pas, uzun pas, ilk kontrol, top sürme, bitiricilik, uzaktan şut, orta, top kapma, markaj, kalecilik |
| Karakteristik | Soğukkanlılık, kararlılık, disiplin, takım oyunu, cesaret |
| Fiziksel | Hız, hızlanma, dayanıklılık, çeviklik, güç |

Başlangıç enerjisi beş fiziksel puanın eşit ağırlıklı ortalamasıdır. Hareket mesafesi enerji tüketir. Dayanıklılık arttıkça metre başına tüketim azalır. Oyuncu yoruldukça koşu hızı ve ivmesi düşer. Çeviklik dönüşlerde hızı korumaya, güç top kapma ve top saklamaya katkı verir.

Oyunla gelen `game/data/starting_roster.csv` dosyasındaki teknik ve karakteristik puanlar Qwen3.5-0.8B ile 35 numaralı mevki şablonu tohumundan üretildi. Fiziksel puanlar 20 özellikli şemaya geçişte oyuncunun önceki puanları, kadro sırası ve mevki şablonundan türetildi. Eski 15 özellikli CSV dosyaları açıldığında aynı geçiş uygulanır. Kadro kaydında playerId futbolcuyu, slot formayı, role taktik görevi belirtir. Eski 15 veya 20 özellikli dosyalar açılırken kimlikler ilk içe aktarmada türetilir ve sonraki kayıtta korunur. CMake başlangıç kadrosunu oyunun yanındaki `assets/starting_roster.csv` konumuna yerleştirir. Dosya bulunmazsa oyun kadroyu maç tohumundan üretir. Açıkça verilen geçersiz bir dosyada başlatma hatası gösterilir.

Yeni bir kadro hazırlamak için Ollama'da `qwen3.5:0.8b` kurulu olmalıdır. FMEngine klasöründe PowerShell 7 ile aşağıdaki komutları çalıştırın. Model her oyuncunun 20 puanını C++ kabuğunun sunduğu mevki seçeneklerinden belirler. Kadro aracı 22 oyuncunun tamamını doğruladıktan sonra dosyayı kaydeder. Kaydedilmiş kadroyla oynamak için Ollama çalışması gerekmez.

```powershell
ollama pull qwen3.5:0.8b
.\llm\Generate-Roster.ps1 -Seed 72 -OutputPath .\kadro.csv
& '..\Build\Basit FM\Basit FM.exe' --roster .\kadro.csv
```

## Bireysel oyuncu kararları

Savunmacı topa müdahale mesafesine geldiğinde top kapma, markaj ve cesaret puanları hücumcunun top sürme, ilk kontrol ve soğukkanlılığıyla karşılaştırılır. Sonucu savunmacının rastgele sayı dizisi belirler. Kaçan müdahaleden sonra savunmacının toparlanması gerekir. Bir pasın yoluna giren oyuncu o pası kesmek için bir deneme yapabilir.

Her futbolcunun ayrı bir ECS karar bileşeni vardır. Oyuncunun 20 puanı, güncel enerjisi, mevkisi, sahadaki konumu, baskı mesafesi, önceki planı ve dahil olduğu son üç olay kendi model isteğine girer. Yerel Qwen, oyuncu için top kendisindeyken, takımı hücumdayken ve takımı savunmadayken üç tercih üretir. Örneğin kanat oyuncusu geniş alana açılabilir, stoper rakibini marke edebilir. Şut mesafesi, boş alan, top sahipliği ve rakip müdahalesi maç kurallarına göre değerlendirilir.

Yerel maçta ve yayıncıda topa yakın oyuncular yaklaşık 5, uzaktakiler 12 oyun saniyesinde bir yeni gözlem hazırlar. Top sahipliği veya yakınlık değişince ilgili oyuncunun gözlemi yenilenir. İki model isteği eşzamanlı çalışabilir. Sırada her oyuncunun en güncel gözlemi tutulur. Top sahibi ve yakındaki oyuncular öncelik alır, her üç istekten biri en uzun bekleyen oyuncuya ayrılır. Devreyi tamamlama 64× hızla aynı karar döngüsünü kullanır. Oyun kabuğu önceki oyun kesintisine ait, sırası geçmiş veya 90 oyun saniyesinden eski önerileri reddeder. Güncel model yanıtı bulunmayan oyuncu kendi özelliklerinden türetilen planla oynar. İzleyici yayıncıdaki maçı takip eder.

Yerel maçta oyuncuya tıklayınca kartın altında o andaki üç tercih ve kararın kaynağı görünür. F3 başlığındaki Qwen sayacı kabul edilen önerileri gösterir. Model yanıtlarının geliş zamanı canlı maçlar arasında değişebilir. Aynı tohum, kadro ve uygulama adımlarıyla karar günlüğünü oynatmak aynı simülasyonu üretir.

## Ağ üzerinden izleme

Aynı bilgisayarda iki PowerShell penceresi açın ve FMEngine klasöründe şu komutları ayrı ayrı çalıştırın.

```powershell
& '..\Build\Basit FM\Basit FM.exe' --host 127.0.0.1 37050
```

```powershell
& '..\Build\Basit FM\Basit FM.exe' --join 127.0.0.1 37050
```

Yerel ağda yayın için iki komutta da yayıncının LAN IPv4 adresini kullanın. Maç yayıncıda çalışır. İzleyici topu, oyuncuları, skoru ve maç saatini yayıncıdan alır. Duraklatma ve hız kontrolleri yayıncıdadır. Yerel başlatmada ağ dinleyicisi açılmaz. Ağ kipinin ilk sürümü aynı bilgisayar ve güvenilen yerel ağda canlı izleme içindir.

## Bağımlılıklar

Maç merkezi Dear ImGui'nin Win32 ve OpenGL arka uçlarını kullanır. Barlow'un üç ağırlığı ve lisansı oyunla birlikte paketlenir. [Dear ImGui kaynak sürümü](https://github.com/ocornut/imgui/tree/f5befd2d29e66809cd1110a152e375a7f1981f06) · [Barlow yazı tipi ve OFL](https://github.com/google/fonts/tree/6d63f9ffb47704699f74fed2aa77f378bd908081/ofl/barlow)

EnTT 4.0.0 ve MIT lisansı `vendor/EnTT` altındadır. OpenGL başlıkları `vendor/Khronos` içindedir. Windows SDK, WGL, XAudio2 ve WinSock bağlantılarını sağlar. [EnTT kaynak sürümü](https://github.com/skypjack/entt/tree/85c6bba014049b5de8fad49d25424df2f1f6a8c1) · [Khronos OpenGL başlıkları](https://github.com/KhronosGroup/OpenGL-Registry/tree/6af574a14089ccfee87efe230ebcdd8742859813/api/GL) · [Khronos platform başlığı](https://github.com/KhronosGroup/EGL-Registry/blob/aa39a34729e6d20b0b982e279c351976a5c91075/api/KHR/khrplatform.h)
