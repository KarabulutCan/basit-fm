# FMEngine mimari kuralları

## Katmanların sahipliği

- `core/` genel amaçlı C++ motorudur. ECS altyapısı, sabit zaman adımı, fizik, OpenGL, ses aygıtı, girdi, varlık yönetimi, ikili serileştirme ve TCP burada yaşar. Çekirdek tek başına derlenebilmelidir. Futbola ve dil modeline ait türleri, başlıkları ve bağımlılıkları çekirdeğe eklemeyin.
- `game/` futbolun kurallarını, oyuncu profillerini, maç olaylarını, taktik kararları ve seyirci protokolünü yönetir. Maç durumunu yalnızca bu katman değiştirir. Çizim ve ses, maçın yayımladığı durumu veya olayları tüketir.
- `app/` pencereyi ve çalışma modlarını kurar. Kullanıcı girdisini oyun komutlarına dönüştürür. Futbol kurallarını burada yeniden uygulamayın.
- `llm/` isteğe bağlı yerel çıkarım katmanıdır. Model maç öncesinde kadro, maç sırasında oyuncuya özel taktik önerisi üretebilir. `app/` değişmez gözlem kopyalarını işçiye iletir. Oyun kabuğu öneriyi oyuncu, mevki, santra ve gözlem zamanı üzerinden doğrular. Çekirdek ve maç güncellemesi model çalıştırmamalı, modele ağ isteği göndermemeli veya model yanıtı beklememelidir.

## Oyuncular ve simülasyon

- Her saha oyuncusu ve kaleci bir ECS varlığıdır. Profilde 10 teknik, 5 karakteristik ve 5 fiziksel tamsayı puanı bulunur. 0 ve 100 geçerlidir. Eski 15 puanlı kadro şemasını okurken mevcut puanları koruyun, fiziksel puanları oyun katmanının sabit mevki geçişiyle tamamlayın. Her satırı başlığının şemasına göre doğrulayın.
- Maç başındaki enerji beş fiziksel puanın aritmetik ortalamasıdır. Güncel enerji oyuncunun maçlık ECS bileşeninde tutulur. Koşu mesafesi enerji tüketir. Duraklama, santra ve devre geçişi mevcut enerjiyi korur. Arayüz, seyirci ve model gözlemi yayımlanmış oyuncu enerjisini kullanır.
- Özelliklerin adları, sırası, mevki şablonları ve kadro doğrulaması `game/player_profile.*` dosyalarına aittir. Arayüz ve model aracı bu tanımları kullanır. Kaydedilmiş kadrolarda sütun anlamlarını koruyun. Şema değişecekse eski veriyi okuyacak geçişi de ekleyin.
- Başlangıç puanları oyuncunun mevkisine göre oluşturulur. Oyuncu hareket ettiğinde, devre değiştiğinde veya top başka oyuncuya geçtiğinde profili yeniden üretmeyin.
- Her oyuncunun `PlayerBrain` bileşeni kendi rastgele sayı dizisini, olay hafızasını ve taktik planını taşır. Bir oyuncunun modeli için yalnızca o oyuncunun gözlemini kullanın. Model ağırlıkları ortak olabilir. Kadrodaki playerId oyuncunun kalıcı kimliğidir. Forma sırası, taktik mevki ve başlangıç konumu ayrı tutulur. Bir öneriyi uygulamadan önce o formadaki güncel oyuncunun kimliğini doğrulayın.
- Toplu değerlendirme bariyeri kurmayın. Her oyuncunun saha okuma zamanı, bekleyen gözlemi, model isteği ve yanıtı bağımsızdır. Bir oyuncunun gecikmesi veya başarısız müdahalesi başka bir oyuncunun erişebildiği top için harekete geçmesini engelleyemez. Müdahale sonucu ve top sahipliği oyun kabuğunda çözülür.
- Maçın sabit zaman adımını koruyun. Aynı kadro, başlangıç tohumu ve aynı adımlarda uygulanan komutlar aynı maç sonucunu vermelidir. Model kadrosunu maçtan önce saklayın. Canlı öneri kabul edildiğinde öneriyi uygulama adımıyla birlikte maçın karar günlüğüne kaydedin. Tekrarda kaydedilen kararları kullanın. Profil üretimi oyuncuların rastgele sayı dizilerini tüketmemelidir.
- Ağ üzerinden taşınan şemayı değiştirirken sürümü, okuyucuyu ve uyumluluk testlerini birlikte güncelleyin. Seyirci maç durumunu yalnızca okur.

## Değişikliği doğrulama

- Mevcut CMake hedeflerini ve normal giriş noktalarını kullanın. Çalıştırılabilir oyun ve çekirdek C++ olarak derlenir. Model ağırlıkları yerel çalışma zamanı önbelleğinde tutulur.
- FMEngine motor kütüphanesinin adıdır. Oyuncuya verilen Windows paketi `Build/Basit FM/` altında `Basit FM.exe` ve çalışma zamanı varlıklarını içerir. Oyunun CMake hedefi ve Visual Studio başlangıç projesi `BasitFM` adını taşır. Testler ve kadro üretim aracı geliştirme çıktılarıdır.
- Değişiklikten sonra `./derle.ps1` ile Release derlemesini ve mevcut testleri çalıştırın. Katman bağımlılıklarını değiştirirseniz ayrıca `FMENGINE_BUILD_GAME=OFF` ile çekirdeği derleyip test edin. Oyuncu şeması, kadro yükleme veya deterministik davranış değiştiğinde ilgili regresyon testini güncelleyin.
- `architecture_layers` testi katman sınırını aşan proje başlıklarını bildirir. `player_profiles` testi saha oyuncularının ECS bileşenlerini, mevki farklarını, puan sınırlarını ve kadro dosyası doğrulamasını kontrol eder.
