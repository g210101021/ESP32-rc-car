# 2S ESP32 RC Araba — Hibrit Ses Mimarisi, Klasik NFS Teknikleri ve Hafıza Kartı Entegrasyonu (Derin Araştırma Raporu)

**Tarih:** 2026-12-01  
**Proje:** 2S ESP32 RC Araba (`Urban Space Patrol / Speed`)  
**Mevcut Donanım Zemini:** `ESP32 DevKit V4` (`Bluepad32 v4.1.0`), `PAM8610 V373` Stereo Class-D Amfi, `MP3-TF-16P DFPlayer Mini`, `Toshiba 16 GB MicroSDHC`, `XH BA96-05825A 4 Ω 2W` + `Siyah Küp Kutu 4 Ω` hoparlörler, `GPIO 23` üzerinde doğrulanmış **`78.125 kHz` 10-bit LEDC PWM + `16 kHz` `IRAM_ATTR` ISR** (`0` hışırtılı ses hattı).

---

## 1. Eski Need for Speed (*Underground 2 / Most Wanted 2005*) Nasıl Yapmış?

EA Black Box dönemindeki klasik *Need for Speed* oyunları, yüksek kaliteli ama düşük işlemci/bellek bütçeli araç sesi üretmek için iki katmanlı bir dosya ve sentez mimarisi kullanır:

| Katman / Dosya | Görev | İçerik ve Mantık |
| :--- | :--- | :--- |
| **`.gin` (Ginsu Engine Format)** | Dinamik, devir (`RPM`) ve yük bağımlı sürekli motor çekirdeği | Tek bir sesi hızlandırmak yerine, gerçek *dyno* kaydının **sıfır geçişlerinde (zero-crossing)** ateşleme çevrimlerine bölünmüş kısa döngüler (**grain / cycle**) ve bunları RPM sınırlarına bağlayan eşleme tabloları tutar (EA ADPCM / PCM). |
| **`.abk` (Audio Bank)** | Olay bazlı ayrık efektler (`BNK` paketleri) | Vites değişim çatırtısı, turbo *blow-off / wastegate*, NOS tıslaması, korna, polis sireni, lastik cıyaklaması gibi motor döngüsünden bağımsız tetiklenen tekil/kısa örnekler. |

### NFS'yi "Oyuncak / Arı Vızıltısı" Sesinden Kurtaran 3 Temel Sır

1. **Tek Döngüyü Hızlandırmamak (Dar RPM Bantları + Çapraz Geçiş):**
   - Tek bir rölanti sesini `1×`'ten `5×` hıza çıkarırsanız hem piston vuruşları hem de tüm gövde rezonansları aynı anda tizleşir; buna *"çim biçme makinesi / sincap (chipmunk) efekti"* denir.
   - `.gin` yapısı `Idle → 1500 → 2500 → 4000 → Redline` gibi dar RPM bantlarına ayrılmış örnekler tutar. Her örnek kendi merkez devrinde yalnızca **`±%15–25`** kadar oynatılır; bantlar arasında geçiş yapılırken algılanan ses yüksekliğinin ortada düşmemesi için **eşit-güç çapraz geçiş (`Equal-Power Crossfade`, $\cos\theta / \sin\theta$)** uygulanır.
2. **Yük (`Accel`) ve Gaz Kesme (`Decel / Coast`) İkili Bankası:**
   - Gerçek bir motor gaza basılıyken (*kompresyon + emme yükü altında kükreme*) ile gazdan ayak çekildiğinde (*vakum, kompresyon freni ve egzoz homurtusu*) tamamen farklı tını verir.
   - `.gin` içinde aynı devir aralığı için ayrı **Accel** ve **Decel** dilimleri bulunur. Fizik motorundan gelen gaz pedalı oranı ve devir değişim türevi (`dRPM/dt`) bu iki banka arasında sürekli harmanlama (blending) yapar.
3. **Çok Katmanlı Eşzamanlı Bindirme:**
   - Ana egzoz çekirdeğinin üzerine aynı anda süperşarj/turbo ıslığı, mekanik supap/enjektör sesi ve `.abk` üzerinden vites/blow-off darbeleri bindirilir. *(Örn. topluluk aracı **EnGINSU Simulator** bu mantığı tarayıcıda canlı `.gin` katmanı karıştırarak gösterir.)*

---

## 2. Açık Kaynak ve Ticari RC Ses Projelerinin İncelenmesi

### 2.1. `TheDIYGuy999/Rc_Engine_Sound_ESP32` (ESP32 Standardı)
- **Çalışma Prensibi:** Harici SD kart yerine `22,050 Hz 8-bit mono WAV` dosyalarını `Audio2Header.html` aracıyla C dizilerine (`.h`, `PROGMEM`) dönüştürür ve anlık olarak **en fazla 4 kanalı aynı anda miksler**.
- **Kritik Dizel Sırrı (`Fixed vs Variable Rate`):**
  - Ana motor ve turbo katmanları devirle **değişken örnekleme hızında** hızlanıp incelirken, **Dizel Enjektör Takırtısı (`Diesel Knock`) sabit örnekleme hızında (`fixed sample rate`)** tetiklenir. Yani motor devri arttıkça takırtı daha sık çalar ama her vuruşun kendi tok tonu incelmez (`Max Knock Length ≈ Idle Length / (Silindir × MAX_RPM_PERCENTAGE)`).
- **Bizim Araçla Donanım Farkı:** Proje varsayılan olarak ESP32 dahili 8-bit DAC pinlerini (**`GPIO 25` ve `GPIO 26`**) kullanır. Bizim araçta `GPIO 26` arka motor sürücüye (`DRV8833 IN1`), `GPIO 25` ise egzoz duman piezo sürücüsüne (`IN3`) bağlı olduğundan bu DAC pinleri doludur. Ancak bizim dün doğruladığımız **`GPIO 23` (`78.125 kHz 10-bit LEDC PWM` + `16 kHz IRAM ISR`)** çıkışımız dijitalden analoğa yüksek SNR verdiği için TheDIYGuy999 miks mantığı doğrudan mevcut çıkışımıza uyarlanabilir.

### 2.2. Diğer Açık Kaynak Yaklaşımlar
- **`DragonRailway/RC_Engine` (ESP32-S3):** BLE mobil uygulama bağlantısı (*RadioKit*), volan eylemsizliği / otomatik tork konvertörü kayması fiziği, turbo spool, Jake brake ve dizel vuruntu katmanlarıyla modern bir yeniden yazımdır (ancak ESP32-S3 hedeflidir).
- **`forgevolt/SoundEngine`:** Flash bayt dizilerini arka planda serbest (`non-blocking`) bir FreeRTOS görevi üzerinden I2S çıkışına miksleyen hafif bir efekt motorudur.
- **`Open Panzer TCB`:** Teensy tabanlı, doğrudan SD karttan çoklu WAV katmanı okuyup motor + taret + duman kontrolüyle birleştiren tank/ağır vasıta mimarisidir.

### 2.3. Ticari Referans Modüller (`Sense Innovations ESS-Dual+` & `Beier USM-RC-3`)
- **`ESS-Dual+`:** Gaz tetiğinin çekilme hızını ve değişimini izleyerek (*DNS/DCR algoritması*) yük altındaki ağır hızlanma tonunu taklit eder; ayrıca titreşimi sönümlemek için çift zıt hoparlör kullanır.
- **`Beier USM-RC-3`:** `Driving Sound Diagram` ile teker hızı ve motor devrini ayrıştırır, vites küçültme/büyütme clunk seslerini SD karttaki örneklerle birleştirir.

---

## 3. Hafıza Kartı (`Toshiba 16 GB MicroSDHC`) ve ESP32 Flash Gerçekçilik Analizi

### 3.1. Envanter ve Bellek Bütçemizin Net Fotoğrafı

| Depolama / Ses Birimi | Mevcut Envanter Durumu | Kapasite | Gecikme & Yetenekler | En Uygun Rol |
| :--- | :--- | :--- | :--- | :--- |
| **ESP32 İç Flash (`app0` + `spiffs`)** | **Hazır (Kart üzerinde)** | **`~1.85 MiB` boş `app0`** + **`896 KB` boş `spiffs`** *(Mevcut derleme: `1,208,425 B` / `%38.4`)* | `0 ms` anlık erişim; yazılımsal pitch kaydırma, crossfade, 4+ kanal miksleme. | **Mini-NFS Motor Katmanı + Dizel Knock + Turbo + Anlık Korna** |
| **`MP3-TF-16P DFPlayer Mini` + `Toshiba 16 GB MicroSDHC`** | **Hazır (Kutu 6 + Toshiba 16 GB + USB SD Okuyucu)** | **16 GB (FAT32)** | Sıralı MP3/WAV donanım çözümü (`0%` ESP32 CPU yükü), `~50–150 ms` UART gecikmesi, tek seferde 1 akış. | **Araç Radyosu / Müzik / Uzun Siren & Anonslar** |
| **Doğrudan ESP32 SPI MicroSD Modülü** | **ELİMİZDE YOK** *(USB SD okuyucu sadece PC içindir)* | MicroSD | İleride harici 3.3V SPI modül alınırsa tüm WAV'lar SD'den okunabilir. | Faz 4 dışı (opsiyonel gelecek) |

### 3.2. Matematik: ESP32 İç Flash'a Kaç Tane NFS Motoru Sığar?
- **`16 kHz / 8-bit Mono PCM`** ham ses: **`16,000` bayt/saniye (`15.6 KB/sn`)**.
- **`16 kHz / 4-bit IMA-ADPCM`** sıkıştırılmış ses (ESP32 tam sayı kaydırma ile çok düşük CPU harcayarak çözer): **`8,000` bayt/saniye (`7.8 KB/sn`)**.
- **Tam Bir "Mini-NFS" Araç Profili Örneği (`16 kHz 8-bit`):**
  - Rölanti (`Idle`, `1.5 sn`): `24 KB`
  - Orta Devir Yük (`Cruise/Accel`, `1.0 sn`): `16 KB`
  - Yüksek Devir Yük (`High Accel`, `1.0 sn`): `16 KB`
  - Gaz Kesme / Motor Freni (`Decel`, `1.0 sn`): `16 KB`
  - Sabit Hızlı Dizel Enjektör Takırtısı (`Knock`, `0.15 sn`): `2.4 KB`
  - Marş Basma (`Starter`, `1.5 sn`): `24 KB`
  - Blow-Off / Wastegate (`0.8 sn`): `12.8 KB`
  - Döngülenebilir Anlık Korna (`0.8 sn`): `12.8 KB`
  - **TOPLAM:** **`~124 KB`** (IMA-ADPCM ile **`~62 KB`**!).
- Mevcut `huge_app.csv` bölümleme tablosunda boş kalan **`~1.85 MiB` `app0`** + **`896 KB` `spiffs/LittleFS`** alanı içinde aynı anda **8–10 farklı araba karakteri** (*Minibüs Dizel, NFS Turbo Benzinli, V8 Muscle, Kamyon vb.*) hafıza kartına dahi ihtiyaç duymadan flash içine sığabilir; istenirse boş `896 KB` LittleFS alanı üzerinden Web Stüdyosuyla derleme yapmadan ses paketi yüklenebilir.

### 3.3. Kritik ESP32 & DFPlayer Mini Güvenlik / Kararlılık Bulguları
1. **ESP32 `PROGMEM` + NVS Flash Cache Çökme Kuralı (`Guru Meditation`):**
   - ESP32'de `SAVE` (`Preferences/NVS` yazımı) veya `Bluepad32` Bluetooth eşleştirme anahtarı yazımı anında SPI Flash önbelleği (`flash cache`) geçici olarak kapatılır.
   - `onAudioTimer()` (`IRAM_ATTR`) doğrudan `PROGMEM` Flash adresinden bayt okursa, `SAVE` anında **`Cache disabled but cached memory region accessed`** panik hatasıyla işlemci reset atar.
   - **Çözüm:** Mevcut `engine_audio.h` mimarisini koruyup güçlendiriyoruz: `onAudioTimer()` (**`IRAM_ATTR` kesmesi**) **yalnızca dahili `SRAM` içindeki `ringBuf[]`** tamponundan okuyup `ledcWrite()` yapar. **Core 1 üzerindeki bir FreeRTOS `audioFillTask`** ise `PROGMEM/LittleFS` (veya aktif aracın SRAM ön-belleği) üzerinden NFS çapraz geçiş/interpolasyon hesabını yapıp `ringBuf`'u doldurur.
2. **DFPlayer Mini Klon Gerçeği (`YX5200` vs `GD3200B` / `MH2024K`):**
   - Piyasadaki birçok DFPlayer modülü orijinal `YX5200` yerine **`GD3200B`** veya **`MH2024K`** klon çipi taşır.
   - `MH2024K` seri komutlar arasında gecikme ister ve uyku komutunda (`0x0A`) kilitlenebilir; `GD3200B` ise dosya sıralamasını ada göre değil **FAT tablosuna kopyalanma sırasına** göre yapar ve `ADVERT` / `pause-resume` komutlarında bazen `0001.mp3` başına dönebilir.
   - **Güvenilir Kullanım Kuralı:** `DFPlayer` dosya sıralamasını temiz `FAT32` (`01/001.mp3`) yapısıyla ve `50–100 ms` komut aralığıyla kullanmak, **korna sesini DFPlayer yerine ESP32 PWM katmanında tutmak** (böylece korna çalarken radyo asla kesilmez ve klon `ADVERT` hatasından etkilenmeyiz!).
3. **`DAC_L` / `DAC_R` Çıkışı Mono Kopyadır:**
   - DFPlayer üzerindeki `DAC_L` ve `DAC_R` iki bağımsız stereo kanal değil, aynı mono sesin iki kopyasıdır (yani DFPlayer aynı anda hem radyo hem motor çalamaz). Ancak harici `PAM8610`'a bağlarken daima `SPK1/SPK2` yerine **`DAC_R` veya `DAC_L`** hat çıkışı kullanılmalıdır.

---

## 4. Önerilen Hibrit Mimari ("Mini-NFS + TheDIYGuy999 + DFPlayer")

Elimizdeki mevcut donanımlarla **hiçbir yeni modül almadan** elde edebileceğimiz en güçlü yapı **Çift Katmanlı Hibrit Ses Mimarisi**dir:

```text
  [ BIGBIG WON Rainbow 2 SE (Bluepad32 BT) ] + [ EngineSim Vites / Debriyaj / Yük Fiziği ]
                          │                                      │
         (Anlık Gaz, RPM, dRPM/dt, Korna)             (Radyo Aç/Kapa, Kanal, Ses +/-)
                          ▼                                      ▼
  ┌─────────────────────────────────────────┐    ┌──────────────────────────────────────┐
  │ KATMAN 1: ESP32 Core 1 Hibrit Sentez    │    │ KATMAN 2: DFPlayer Mini + 16 GB SD   │
  │ (78.125 kHz 10-bit LEDC PWM @ GPIO 23)  │    │ (UART2: GPIO 16/17 @ 9600 + BUSY 34) │
  │                                         │    │                                      │
  │ 1) Kayıtlı 3–4 Bant Accel/Decel Motor   │    │ • Araba Radyosu (MP3 çalma listeleri)│
  │    (NFS tarzı cos/sin Equal-Power Mix)  │    │ • Melodik Havalı Korna / Polis Siren │
  │ 2) Sabit Hızlı Dizel Takırtısı (Knock)  │    │ • Sesli Sistem Anonsları             │
  │ 3) Prosedürel Alt Bas + Turbo Islığı    │    │   ("Motor Çalıştı", "Spor Mod" vb.)  │
  │ 4) Anlık 0 ms Korna + Blow-off + Marş   │    │                                      │
  └────────────────────┬────────────────────┘    └──────────────────┬───────────────────┘
                       │ (RC + W103 10k)                            │ (DAC_R)
                       ▼                                            ▼
             ┌──────────────────┐                       ┌────────────────────┐
             │ PAM8610 L_IN → L±│  (Çift Hoparlör)      │ PAM8610 R_IN → R±  │
             │ XH 4 Ω 2W (Motor)│  VEYA Tek Hoparlörde  │ Siyah Küp 4 Ω(Radyo)
             └──────────────────┘  10k+10k Pasif Mikser └────────────────────┘
```

### Neden Bu Hibrit Yapı En İyisidir?
- **Prosedürel + Örnek (`Wavetable`) Sentez Birleşimi:** Alt bas (`20–100 Hz`) ve kesintisiz turbo ıslığı mevcut matematiksel osilatörle **0 bellek harcayarak** pürüzsüz kalırken; dijital olarak taklit edilmesi zor olan **dizel enjektör şakırtısı, gerçek egzoz karakteri, gaz kesme hırıltısı, marş ve korna** gerçek WAV örneklerinden gelir.
- **Gerçek Araç / GTA / NFS Deneyimi:** Korna bastığınızda veya vites değiştirip `blow-off` çuffladığında araç radyosu (`DFPlayer`) **kesilmez**, iki ses birbirinin üzerine biner.
- **Sıfır Bluetooth / Flaş Çakışması:** DFPlayer kendi içinde MP3 çözerken ESP32 CPU'sunu `%0` yorar; `Bluepad32`, `MG90S`, `DRV8833` ve `Piezo 110 kHz` zamanlamaları bozulmaz.

---

## 5. Kesin Donanım Bağlantısı ve Gürültü Koruması (`Envanter Birebir Eşleşme`)

### 5.1. ESP32 DevKit V4 Pin Haritası (Mevcut + Yeni Eklemeler)
*(Kaynak: `main.cpp` mevcut atamalar + `pins_arduino.h` doğrulaması)*

| ESP32 Pini | Mevcut / Yeni Görev | Not ve Güvenlik |
| :--- | :--- | :--- |
| `GPIO 18` | `MG90S` Direksiyon Servosu | Mevcut (`CH0, Timer 0`) — Dokunulmaz |
| `GPIO 26, 27` | `DRV8833 IN1, IN2` (Arka 130 Motor) | Mevcut (`CH2/3, Timer 1`) — Dokunulmaz |
| `GPIO 25, 32` | `DRV8833 IN3, IN4` (Piezo Duman) | Mevcut (`CH4/5, Timer 2`) — Dokunulmaz |
| `GPIO 23` | Motor + Korna Hibrit PWM Çıkışı | Mevcut (`CH6, Timer 3, 78.125 kHz`) |
| **`GPIO 17` (`TX2`)** | **`1 kΩ` seri direnç → `DFPlayer RX`** | Yeni (`UART2`) — Gürültü ve 3.3V/5V hat koruması için `1 kΩ` şart! |
| **`GPIO 16` (`RX2`)** | **`DFPlayer TX`** (doğrudan) | Yeni (`UART2`) — DFPlayer mantık seviyesi `3.3V` |
| **`GPIO 34`** | **`DFPlayer BUSY` (Giriş)** | Yeni (`Input-only` pin, `LOW` = Çalıyor, `HIGH` = Boşta, `3.3V` güvenli) |
| **`GPIO 19` veya `33`** | *(Opsiyonel)* **`PAM8610 SW` Oto-Mute** | Araç tamamen durgun/beklemedeyken amfiyi donanımsal kapatır (`0` dip ses) |

### 5.2. Ses Çıkışı İçin İki Kablolama Topolojisi (Kalan Dirençlere Göre Exact Plan)
*Envanterdeki kalan kritik direnç ve potlar:* `1 kΩ` **(2 adet)**, `330 Ω` **(1 adet)**, `15 kΩ` **(1 adet)**, `27 kΩ` **(1 adet)**, `33 kΩ` **(1 adet)**, `10 kΩ pot` **(2 adet yedek + `W103` devrede)**, `BOX-07` (`0.1 µF`, `100–1000 µF`).

#### Topoloji 1 — ÖNERİLEN: Ayrı Stereo Kanallar (Çift Hoparlör: Motor Sol, Radyo Sağ)
`PAM8610 V373` zaten çift kanallı stereo bir amfidir ve elimizde **2 adet `4 Ω` hoparlör** (`XH 4 Ω 2W` + `Siyah Küp 4 Ω`) vardır:
- **`PAM8610 L` Kanalı (Motor + Turbo + Korna):** Mevcut devre hiç bozulmaz (`GPIO 23 → 330 Ω + 0.1 µF → W103 10 kΩ → L_IN`, `L±` → Şasi altı motor hoparlörü).
- **`PAM8610 R` Kanalı (Radyo / Müzik / Efekt):** `R_IN` üzerindeki GND şase köprüsü sökülür. `DFPlayer DAC_R` → **yedek `10 kΩ` potansiyometre** (Radyo ana trimi, ayrıca DFPlayer yazılımdan `0–30` kontrol edilir) → **`0.1 µF` veya `1 µF` seri DC ayırma kondansatörü** *(PAM8610 kartında zaten giriş kuplaj kondansatörü olsa bile DC kaçağına tam garanti verir)* → `PAM8610 R_IN`, `R±` → Kabin içi küp hoparlör.
- **Avantajı:** Pasif direnç mikseri kaynakları zayıflatmaz (`0 dB` güç kaybı), motor alt şasiden gümbürderken radyo kabinden ayrı ses sahnesinde tertemiz çıkar, kalan `1 kΩ` dirençten **1 adet hâlâ yedek** kalır!

#### Topoloji 2 — Tek Hoparlör Kasası İçin Pasif Direnç/Pot Mikseri
Kasa içinde sadece tek hoparlör kullanmak isterseniz iki çıkış **asla kısa devre edilmez** (`PAM8610 R_IN` şasede bırakılır):
- `ESP32 TX2 (GPIO 17)` → **`1 kΩ`** (1 adet) → `DFPlayer RX`
- `ESP32 Ses Hattı (W103 çıkışı)` → **`10 kΩ` (yedek pot 1, seri ayırıcı/düşürücü)** → `PAM8610 L_IN`
- `DFPlayer DAC_R` → **`10 kΩ` (yedek pot 2, radyo seviye ayarı)** → `PAM8610 L_IN` (`PAM8610` giriş empedansı `~15 kΩ` olduğundan her iki kaynağı izole eder ve klippingi önler).

### 5.3. DFPlayer Mini Hışırtı & Reset Önleme Kontrol Listesi
- **Besleme:** DFPlayer aktifken `~50 mA` (SD okuma darbelerinde/dahili amfi açıksa `200–400 mA` pik) çeker. ESP32 `3.3V` pinine **kesinlikle** bağlanmaz; **`MP1584 5V`** çıkışına bağlanır ve `DFPlayer VCC ↔ GND` bacaklarının hemen yanına `BOX-07`'den **`220 µF` veya `470 µF` elektrolitik + `0.1 µF` seramik** kondansatör konur.
- **Topraklama:** `DFPlayer GND`, `PAM8610 Giriş GND` ve `ESP32 GND` aynı yıldız noktada buluşur.
- **SD Kart Hazırlığı:** `Toshiba 16 GB MicroSDHC` PC'de `FAT32` biçimlendirilir; `01/` klasörüne radyo parçaları (`001.mp3`, `002.mp3`...), `02/` klasörüne uzun efektler konur (Linux/macOS gizli `._*` dosyaları silinir).

---

## 6. Kumanda (`Rainbow 2 SE`) & Aşamalı Uygulama Yol Haritası (`Faz 4.1 → 4.4`)

### Önerilen Kumanda Tuş Haritası Taslağı
*(Mevcut: `RT/LT` gaz/fren, `L-Stick` direksiyon, `A` duman test, `X` oto-duman, `D-Pad` hız/trim, `L1+D-Pad` piezo kHz)*
- **Korna (Anlık `0 ms` ESP32 Katmanı):** `B` veya `LB` basılı tutulduğu sürece sürekli korna döngüsü çalar (radyo kesilmez).
- **Radyo Aç/Kapa & Sonraki Parça (DFPlayer Katmanı):** `Y` (Radyo Başlat/Durdur), `RB` veya `R1 + D-Pad Sağ/Sol` (Sonraki/Önceki şarkı + Ses `+/-`).
- **Motor Profili Değiştirme:** `Select / View` (veya `L1 + Y`) ile *1: Minibüs Dizel (Hibrit)* ↔ *2: NFS Turbo Spor* ↔ *3: V8 Muscle* geçişi.

### Uygulama Fazları
- **Faz 4.1 — Fiziksel DFPlayer & Radyo Katmanı:** `DFPlayer Mini` (`UART2 GPIO 16/17` + `BUSY 34` + `1 kΩ` + `470 µF` dekuplaj) bağlantısı, `Toshiba 16 GB` içine örnek radyo/efekt MP3'lerin atılması, `PAM8610` L/R kanal testinin sıfır dip sesle doğrulanması.
- **Faz 4.2 — Hibrit "Mini-NFS + Dizel Knock" Motor Çekirdeği:** `engine_audio.h` yapısının `Core 1 FreeRTOS` görev + `SRAM` tamponlu katmana güncellenmesi; prosedürel alt bas & turbo üzerine **gerçek `16 kHz` `Accel/Decel` motor döngüleri**, **sabit hızlı dizel enjektör takırtısı** ve **anlık `0 ms` korna** eklenmesi.
- **Faz 4.3 — Web Stüdyosu Araçları (`projects/rc_araba/studio/`):** Mevcut Web Stüdyosuna PC'den ses kırpıp otomatik sıfır-geçişli `8-bit PCM / IMA-ADPCM` C dizisi (veya `LittleFS` paketi) üreten + Web Audio üzerinde `RPM/Accel/Decel` önizleyen yeni sekme eklenmesi.
- **Faz 4.4 — Işık, `SW` Oto-Mute ve Karoser Montajı:** Arka 2 mavi LED + `5V ARGB` şerit + `PAM8610 SW` sessize alma bağlantısının tamamlanıp gövdenin kapatılması.

---

## 7. Dönüşte Karar Verilecek 3 Net Nokta
1. **Hoparlör Düzeni:** Çift hoparlör (**Sol = Motor/Korna, Sağ = Radyo/Efekt** — önerilen) mi kurulsun, tek hoparlör + `10 kΩ + 10 kΩ` pasif mikser mi?
2. **İlk Motor Ses Paketi:** Araç ilk açılışta hangi 2–3 profille gelsin? (*Ticari Minibüs Turbo Dizel*, *NFS U2/MW Turbo Benzinli (R34/Supra tarzı)*, *V8 Amerikan*?)
3. **16 GB SD Kart İçeriği:** `Toshiba 16 GB` karta ilk aşamada hangi radyo müzik türleri / siren / anons klipleri hazırlansın?
