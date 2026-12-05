# Basit FM ve FMEngine için ajan kuralları

Bu dosya deponun tamamında geçerlidir. Her ajan, görevi analiz etmeden, komut çalıştırmadan veya dosya değiştirmeden önce [FMEngine mimari kurallarını](FMEngine/RULESET.md) baştan sona okumalıdır. `FMEngine/` altında [yerel ajan talimatları](FMEngine/AGENTS.md) da geçerlidir. Futbol davranışına dokunacaksan önce [uygulanan maç kurallarını](FMEngine/game/MAC_KURALLARI.md) oku.

## 1. Çekirdek ve kabuk arasındaki sınır

**FMEngine**, genel amaçlı motor altyapısının adıdır. **Basit FM**, bu altyapıyı kullanan C++20 futbol menajerliği oyunudur. **Canlı maç durumunun tek yazarı oyun kabuğudur.** Bir özellik birkaç katmana dokunuyorsa her parçayı aşağıdaki sahibine yerleştir.

| Katman ve CMake hedefi | Sahip olduğu işler | İzin verilen bağımlılık yönü |
| --- | --- | --- |
| [Çekirdek](FMEngine/core/) · `FMEngine::Core` | EnTT/ECS altyapısı, 60 Hz sabit adım, genel 2D fizik ve kamera, native OpenGL çizimi, ses aygıtı, girdi, varlık yönetimi, ikili serileştirme ve TCP | Platform ve motorun kullandığı üçüncü taraf kütüphaneleri. `game/`, `app/` ve `llm/` bağımlılıkları yasaktır. |
| [Oyun kabuğu](FMEngine/game/) · `fm_game` | Oyuncu ve top bileşenleri, maç saati, futbol fiziği ve kuralları, kararlar, olaylar ve istatistikler. Sahanın çizimi, maç sesleri ve seyirci protokolü de bu katmandadır. | Çekirdeği kullanır. `app/` ve `llm/` bağımlılıkları yasaktır. |
| [Yerel model](FMEngine/llm/) · `fm_player_llm` | Oyuncuya özel gözlemden taktik önerisi üretir. Ollama bağlantısı, istem, zaman aşımı ve yanıt çözümleme burada yaşar. | Oyun kabuğunun gözlem ve öneri türlerini kullanır. Canlı ECS kayıtlarına yazamaz. |
| [Uygulama](FMEngine/app/) · `BasitFM` | Pencere, maç ekranı, oyuncu kartı, girişin komuta çevrilmesi ve katmanların bağlanması | Oyun kabuğunu, isteğe bağlı model hizmetini ve arayüzü birleştirir. Kullanıcı eylemlerini maç API’sine iletir. |

Bir maç hatasını çözmek için çekirdeğe futbol türü ekleme. Örneğin ECS kayıt altyapısı çekirdeğe, `Player`, `Fitness`, `HeldBy` ve `KickIntent` bileşenleri oyun kabuğuna aittir. Ters bağımlılığı CMake bağlantısı, göreli başlık yolu, ileri bildirim veya aynı kuralın başka katmanda kopyasıyla kurma. Yeni bir çekirdek işlevinin girdileri, çıktıları ve testi oyunu kurmadan anlamlı olmalıdır. Katman sınırı testi bir ihlal bulursa kodu sahibine taşı. Testi devre dışı bırakmak veya kuralı gevşetmek ihlali çözmez.

## 2. Bir değişiklik nereye gider?

| İstek | Doğru yer |
| --- | --- |
| Oyuncu topu kaybediyor, ayağını çevirmeden vuruyor veya kanattan orta açmıyor | Karar ve koşu hedefi `game/football.cpp`. Ayak geometrisi `game/footwork.hpp`, hareket ve temas `game/systems.cpp`. Komutun vuruşa ve maç olayına dönüşmesi `game/match.cpp`. |
| Topun gerçek konumu doğru, ekranda yanlış çiziliyor | Yayımlanmış konumu ve saha çizimini `game/pitch_renderer.cpp` içinde kontrol et. Genel kamera veya çizim hatası bağımsız motor sahnesinde de ortaya çıkıyorsa `core/` tarafını düzelt. |
| Yeni bir ses, giriş veya ağ davranışı gerekiyor | Ses örneğini çalmak, tuşu okumak ve TCP paketi taşımak çekirdek işidir. Gol sesini seçmek `game/match_audio.cpp`, seyirci paketini tanımlamak `game/broadcast.cpp`, tuşu duraklatma komutuna bağlamak `app/main.cpp` işidir. |
| Maç ekranına istatistik eklenecek | Değeri maç olaylarından oyun kabuğunda hesapla. `MatchState` ile yayımla. Arayüz aynı değeri gösterir. Seyircide de gösterilecekse sürümlü ağ şemasını güncelle. |

## 3. Maç durumunu kim değiştirir?

1. Uygulama, kullanıcı eylemini `Match` komutuna dönüştürür. Geçerliliği oyun kabuğu denetler. Örneğin pas komutunu kabul etmek ve topun gerçekten ayaktan çıkması iki ayrı andır.
2. Oyun sistemleri sabit simülasyon adımında oyuncuyu, topu, süreyi ve olay günlüğünü günceller. Pas ve şut için gerçek top konumunu, ayağın erişimini ve oyuncunun yönünü kullan. Krampon animasyonuyla topun fiziksel konumunu değiştirme.
3. Ekran ve seyirci, yayımlanmış `MatchState` verisini okur. Ses ve maç anlatımı oyun olaylarını tüketir. Seyirci bağlantısının maç üzerinde yazma yetkisi yoktur.
4. Aynı kadro, başlangıç tohumu, komutlar ve aynı adımlarda kabul edilmiş model önerileri aynı maçı üretmelidir. Karar sürelerini simülasyon adımlarıyla ölç. Maç güncellemesinde ağ veya model yanıtı bekleme. Tekrarda kaydedilmiş öneriyi, kaydedilmiş adımda uygula.

## 4. Oyuncu ve yapay zekâ sözleşmesi

- Kaleci dahil sahadaki her oyuncu ayrı ECS varlığıdır. Profilde **10 teknik, 5 karakteristik ve 5 fiziksel** tamsayı puanı bulunur. Her biri **0–100** aralığındadır. Mevki başlangıç profilini şekillendirir. Özellik adları, sırası ve doğrulamanın sahibi `game/player_profile.*` dosyalarıdır.
- Başlangıç enerjisi hız, hızlanma, dayanıklılık, çeviklik ve güç puanlarının aritmetik ortalamasıdır. Güncel enerjiyi maçlık `Fitness` bileşeninde tut. Yorgunluğu hareket hesabına uygula. Duraklama, santra ve devre geçişinde birikmiş yorgunluğu koru.
- Her oyuncunun `PlayerBrain` bileşeni kendi rastgele sayı dizisini, olay hafızasını ve taktik planını taşır. Profil oluştururken maç içi karar dizisini tüketme. Bir oyuncu için gelen öneriyi başka oyuncuya uygulama.
- Ollama üzerinden kullanılan `qwen3.5:0.8b` modelinin ağırlıkları paylaşılabilir. `app/`, `Match::observe` ile aldığı oyuncuya özel gözlem kopyasını model işçisine verir. Öneriyi `Match::applyPlan` üzerinden geri iletir. Oyun kabuğu oyuncuyu, mevkiyi, gözlem adımını ve santra kimliğini doğrular. Model geciktiğinde veya kapalıyken maç, oyuncunun kendi karar sistemiyle ilerler.

## 5. Veri ve uyumluluk

- [Başlangıç kadrosu](FMEngine/game/data/starting_roster.csv) oyuna paketlenir. Eski 15 puanlı kadroyu okurken mevcut puanları koru ve beş fiziksel puanı tanımlı mevki geçişiyle tamamla. Sütunların anlamını sessizce değiştirme.
- Seyirci mesajlarında taşıma `core/network/`, futbol verisinin biçimi `game/broadcast.*` sorumluluğundadır. Yeni alan veya olay eklerken yazıcıyı, okuyucuyu, sürüm anlaşmasını ve eski istemcinin alacağı karşılığı birlikte ele al. `spectator_schema` ile hem yeni hem eski biçimi sına.
- Yeni maç olayı eklerken olayın üretildiği yeri, sayaçları, anlatımı, sesi, seyirci akışını ve LLM’nin olay adları listesini kontrol et. Örneğin bir orta, pas toplamına bir kez eklenir. Başarılı pas olması için takım arkadaşının topu alması gerekir.

## 6. Doğrulama ve teslim

| Değişen davranış | İlgili CTest kontrolleri |
| --- | --- |
| Katman sınırı, bağımsız motor, OpenGL, TCP veya ses | `architecture_layers`, `standalone_engine`, `standalone_renderer`, `two_process_network`, `native_audio` |
| Maç komutu, ECS, ayak teması, ikili mücadele veya maç dengesi | `match_commands`, `match_ecs`, `contested_possession`, `deterministic_match`, `match_chance_balance` |
| Oyuncu puanları, enerji, eski kadro veya bireysel karar | `player_profiles`, `starting_roster_match`, `individual_player_decisions` |
| Sahadaki görüntü, maç ekranı veya seyirci | `native_opengl`, `native_match_centre`, `spectator_schema` |

Proje kökünde `./derle.ps1` Windows x64 Release sürümünü derler, CTest’i çalıştırır ve testler geçince oyunu kurar. Katman bağımlılığı değiştiğinde çekirdeği ayrı bir CMake derleme dizininde de sına. Aşağıdaki komutları Visual Studio C++ ve CMake araçlarının PATH üzerinde olduğu bir PowerShell oturumunda proje kökünden çalıştır.

```powershell
cmake -S FMEngine -B FMEngine/build/core-only -A x64 -DFMENGINE_BUILD_GAME=OFF -DBUILD_TESTING=ON
cmake --build FMEngine/build/core-only --config Release --parallel
ctest --test-dir FMEngine/build/core-only -C Release --output-on-failure
```

[Mimari sınır testi](FMEngine/tests/layer_check.cmake) çekirdek ve oyun kaynaklarındaki proje başlıklarını denetler. Futbol kuralının içeriğini veya tüm CMake bağlantılarını denetlemez. Bu nedenle bağımlılık yönünü kod incelemesinde de kontrol et. Oynanış değişikliğinde bildirilen pozisyonu yeniden üret ve normal maç akışında doğrula. Örneğin orta sorununda ortanın açılmasını, alıcıya ulaşmasını ve ardından vuruş yapılıp yapılmadığını ayrı ölç.

Oyuncuya verilen dosya **`Build/Basit FM/Basit FM.exe`** ve yanındaki `assets/` klasörüdür. Motor ve oyun kodunu `FMEngine/` altındaki kaynaklarda değiştir. `derle.ps1` kurulum klasörünü günceller. ZIP teslim edilecekse `Build/Basit-FM-Windows-x64.zip` arşivini güncel kurulum klasöründen oluştur ve içindeki EXE ile varlıkları doğrula.

Tarayıcı görevlerinde kullanıcı açıkça başka bir tarayıcı istemedikçe Codex uygulama içi tarayıcısını kullan.
