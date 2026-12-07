# RC Araba Perfboard Güç & Ses Dağıtım Barası (`62 × 22 mm`)

**Kart Boyutu:** `62 × 22 mm` (`24 sütun × 8 satır`, `2.54 mm` standart delik aralığı)  
**Konum:** `PLA_Elektronik_Platform` üst katı ön bölge (`KAT2_Perfboard_Bara_62x22`)  
**Kutular:** `Kablolar & Prototipleme` (delikli plaket, 10 cm kablo bağı), `Konnektörler & Soketler` (JST / pin header), `Pasif Elemanlar` (direnç, pot, kondansatör).

---

## 1. Delik-Delik Üstten Görünüm (`24 × 8`)

> **Kural:** Kartın **alt bakır yüzünde** 1., 4. ve 7. satırları boydan boya kalın lehim yolu (veya soyulmuş tek damar bakır tel) ile 3 ana bara hâline getir. Tüm bileşenlerin `GND` ucu **yalnızca 7. satır yıldız toprağa** iner; böylece tek pinden çoklu kablo çıkmaz.

```text
Sütun:  1  2  3  4  5  6  7  8  9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24
      +------------------------------------------------------------------------+
Sat 1 | [=== +8.4V ANA BARA (BMS P+) ================================]  .  .  |
Sat 2 | [J1:PIL+] [J2:DRV+] [J3:MP+] [C1:470u+] [J4:PAM+]  .  .  .  .  .  .   |
Sat 3 |  .  .  .  .  .  .  .  .  .  .  .  .  .  [R_RX:1k] [DF_RX] [TX/BSY] .  |
Sat 4 | [=== +5.0V BARA (MP1584 OUT+) ================================] .  .  |
Sat 5 | [J3:5V+] [C2:220u+] [J5:ESP5V] [J6:SRV5V] [J7:DF5V] [C3:220u+][C4:104]|
Sat 6 | [G23]->[330R]-[C5:104]->[W103]->[15k]-+->[L_IN] <-[27k]<-[P2:10k]<-[DAC]|
Sat 7 | [=== GND YILDIZ TOPRAK BARASI (TÜM EKSİLER BURAYA!) ==========] .  .  |
Sat 8 | [PIL-][DRV-][MP-][C1-][C2-][ESP-][SRV-][DF-][C3-][PAM-][RIN-][P1-][P2-]|
      +------------------------------------------------------------------------+
```

---

## 2. Üç Yatay Güç Barası & Kondansatörler

| Bara (Satır) | Kaynak | Bağlanan Noktalar (Ayrılabilir `JST` / Pin Header) | Filtre Kondansatörü (`Pasif Elemanlar`) |
|---|---|---|---|
| **Satır 1 (`+8.4V`)** | `Balanslı 2S BMS P+` (açma-kapama anahtarı sonrası) | `DRV8833 VCC`, `MP1584 IN+`, `PAM8610 VCC` | `C1: 470 µF 16V` (`+` Sat 1, `-` Sat 7) |
| **Satır 4 (`+5.0V`)** | `MP1584 OUT+` (`5.00V` doğrulanmış) | `ESP32 5V (VIN)`, `MG90S Kırmızı`, `DFPlayer Pin 1 (VCC)` | `C2: 220 µF 25V` (giriş), `C3: 220/470 µF` + `C4: 0.1 µF (104)` (DFPlayer hemen yanı) |
| **Satır 7 (`GND`)** | `BMS P-` (Yıldız Toprak) | Pil/BMS, `DRV8833`, `MP1584`, `ESP32`, `MG90S`, `DFPlayer Pin 7 & 10`, `PAM8610 GND & R_IN`, `W103 & Pot 2 GND` | Tüm kondansatör `-` bacakları doğrudan bu satıra |

> **Uyarı:** `Type-C 2S Şarj` modülü **alt katta doğrudan `BMS P+/P-` veya pil anahtarı öncesine** kısa kalın kabloyla bağlanır; şarj akımını üst kat perfboarda taşımaya gerek yok.

---

## 3. Tek Hoparlör Pasif Ses Mikseri (Satır 6 — `Pasif Elemanlar`)

Tek hoparlör (`23 × 19 × 25 mm`) seçildiği için **ESP32 Motor Sesi** ile **DFPlayer Radyo/Korna** birbirini kısa devre etmeden `PAM8610 L_IN` kanalında toplanır:

1. **Motor Hattı (ESP32):**
   - `ESP32 GPIO 23` → **`330 Ω`** → düğüm noktasına **`0.1 µF (104)`** (`GND`'ye) → **`W103 10 kΩ`** (üst uç giriş, alt uç `GND`, orta uç çıkış) → **`15 kΩ`** → **`PAM8610 L_IN`**.
2. **DFPlayer Hattı (Radyo / Melodik Korna):**
   - `DFPlayer Pin 4 (DAC_R)` → **`0.1 µF (104)`** (DC blokaj seri) → **`10 kΩ Pot 2`** (üst uç giriş, alt uç `GND`, orta uç çıkış) → **`27 kΩ`** → **`PAM8610 L_IN`**.
3. **PAM8610 Giriş/Çıkış:**
   - `PAM8610 L_IN` ← birleşen mikser düğümü.
   - `PAM8610 R_IN` → **`GND` (Satır 7)** (boşta bırakılmaz, hışırtı engellenir).
   - `PAM8610 L+ / L-` → Hoparlör (`JST 2-pin` soketle alt kata iner).
   - `DFPlayer SPK1 (Pin 8)` ve `SPK2 (Pin 6)` → **BOŞTA** bırakılır (asla `GND` veya `PAM8610`'a bağlanmaz!).

---

## 4. DFPlayer Mini UART2 & BUSY Bağlantısı (Satır 3)

| DFPlayer Mini Pini | Görev | Bağlantı |
|---|---|---|
| **Pin 1 (`VCC`)** | 5V Güç | Bara Satır 4 (`+5V`, hemen yanında `C3 + C4`) |
| **Pin 2 (`RX`)** | Seri Giriş | **`1 kΩ` direnç üzerinden** `ESP32 GPIO 17 (TX2)` *(3.3V→5V koruma + gürültü kesici)* |
| **Pin 3 (`TX`)** | Seri Çıkış | Doğrudan `ESP32 GPIO 16 (RX2)` |
| **Pin 4 (`DAC_R`)** | Hat Seviyesi Ses | `0.1 µF` → `10 kΩ Pot 2` → `27 kΩ` → `PAM8610 L_IN` |
| **Pin 7 & 10 (`GND`)** | Toprak | Bara Satır 7 (`GND`) |
| **Pin 16 (`BUSY`)** | Çalma Durumu (`LOW` = çalıyor) | `ESP32 GPIO 34` *(input-only pin, temiz geri bildirim)* |

---

## 5. Alt Kata İnen Sökülebilir `JST` Soket Listesi (`Konnektörler & Soketler`)

Platformdaki **ana kablo yarığından** (`32 × 4 mm`) aşağı inen tüm kabloları `JST` veya dişi/erkek pin header ile ayırırsan üst katı tek parça söküp masada lehim/bakım yapabilirsin:

- `J1 (2-pin)`: `+8.4V / GND` ← Alt kat `BMS P+/P-` (anahtar sonrası)
- `J2 (4-pin)`: `DRV8833` kontrol (`GPIO 26, 27, 25, 32`) ← Alt kat `DRV8833 IN1..IN4`
- `J3 (2-pin)`: `+5V / GND` ← Alt kat `MP1584 OUT+/OUT-`
- `J4 (3-pin)`: `MG90S Servo` (`+5V / GND / GPIO 18`)
- `J5 (2-pin)`: `Hoparlör` (`PAM8610 L+ / L-`)
- `J6 (2-pin)`: `Piezo Ototrafo` ← `DRV8833 OUT3 (2×4.7 Ω seri) & OUT4`
