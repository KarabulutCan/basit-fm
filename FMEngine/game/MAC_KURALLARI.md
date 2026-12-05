# Basit FM maç kuralları

Maç ekranının referansı Sports Interactive'ın FM 2020 kılavuzudur. Hakem kararlarında aynı dönemin IFAB 2019/20 kuralları esas alınır. Aşağıdaki kararlar Basit FM'in C++ simülasyonunda uygulanır. Olasılık katsayıları Basit FM'e aittir.

| Konu | Basit FM'deki karşılığı | Kaynak |
| --- | --- | --- |
| Maçı takip etme | Canlı 2D saha, süre ve skor birlikte görünür. Maç anlatımı ve olay sekmesi simülasyon günlüğünden beslenir. Fareyle duraklatma, hız değiştirme ve devreyi tamamlama mümkündür. | [FM 2020 maç kılavuzu](https://community.sports-interactive.com/sigames-manual/football-manager-2020/playing-a-match-r4097/) |
| Maç içi taktik | Ev sahibi için temkinli, dengeli ve hücum seçenekleri takımın saha derinliğini, ileri pas tercihini ve şut isteğini değiştirir. Oyuncu mevkisi, bireysel karar ve rakip baskısı ayrıca hesaba katılır. | [FM 2020 taktik kılavuzu](https://community.sports-interactive.com/sigames-manual/football-manager-2020/tactics-r4091/) |
| Süre, santra ve gol | İki devre 45 dakika sürer. İkinci yarıda kaleler değişir ve diğer takım başlar. Golü yiyen takım santra yapar. | [IFAB 2019/20, kurallar 7, 8 ve 10](https://downloads.theifab.com/downloads/laws-of-the-game-2019-20?l=en) |
| Ofsayt | Pas verildiğinde hedef oyuncunun merkezi, top ve sondan ikinci rakiple karşılaştırılır. Kendi yarı alanında, topla aynı hizada veya sondan ikinci rakiple aynı hizada olan oyuncu oyuna devam eder. İşaretlenen oyuncu topa ulaşırsa ihlal yerinden rakibin endirekt serbest vuruşu verilir. Doğrudan korner veya kale vuruşundan alınan pasta ofsayt aranmaz. | [IFAB 2019/20, kural 11](https://downloads.theifab.com/downloads/laws-of-the-game-2019-20?l=en) |
| Kale vuruşu | Hücumcunun şutu kaleyi dışarıdan geçerse savunan takımın kalecisi kale alanından başlar. Rakip oyuncular ceza alanı dışına alınır. | [IFAB 2019/20, kural 16](https://downloads.theifab.com/downloads/laws-of-the-game-2019-20?l=en) |
| Korner | Kalecinin çeldiği top kale çizgisini dışarıdan geçtiğinde hücum eden takım, çıkış noktasına yakın köşeden kullanır. Savunmacılar vuruş alanından uzaklaştırılır. | [IFAB 2019/20, kural 17](https://downloads.theifab.com/downloads/laws-of-the-game-2019-20?l=en) |

## Ekrandaki sayıların anlamı

Maç temposunu kontrol etmek için başlangıç kadrosu sekiz ayrı tohumla 90 dakika oynatılır. Karşılaştırma için 2019/20 Premier League sezonunda maç başına 2,72 gol atılmıştır. Basit FM her şutu kaleye uzaklık, iki direğin oluşturduğu açı, baskı, oyuncu özellikleri ve bireysel tercihle değerlendirir. [Premier League sezon toplamları](https://www.premierleague.com/es/news/3490140)

Topla oynama yüzdesi canlı oyun adımlarından hesaplanır. Top havadayken süre pası veya şutu atan takıma yazılır. Duran top bekleyişi hesaba katılmaz. Kaleyi bulan şut sayısı, ilk şut yönünün iki direk arasına düşmesine göre belirlenir. Başarılı pas için takım arkadaşının topu alması gerekir. Top kapma, topu ayağında tutan rakibe karşı kazanılan müdahaledir.

## Simülasyon kapsamı

Kanat hücumunda forvetler savunma çizgisini gözeterek ön ve arka direğe koşar. Ortayı açan oyuncu, rakiplerin konumuna ve takım arkadaşının koşusuna göre ceza sahasında bir nokta seçer. Normal pasta alıcının koşusu hesaba katılır. Pasın ve yerden ortanın hedefi ile hızı vuruş anında sabitlenir. Alıcı sonradan yön değiştirirse top kendi çizgisinde ilerler. Savunmacı topa ayağıyla müdahale edebilir. Topu alan oyuncu, kaleyi görebildiğinde ve vuruş açısı açık olduğunda ilk dokunuşta şut hazırlığına girer.

Ofsayt modelinin kapsamı hedef oyuncunun topa dokunmasıdır. Rakibin görüşünü kapatma, faul ve kartlar, taç, oyuncu değişikliği ve ilave süre bu sürümde modellenmemiştir. Başlangıç dizilişi iki takım için de 4-4-2'dir.
