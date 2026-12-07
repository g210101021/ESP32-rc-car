#pragma once
#include <Arduino.h>

// Klon-dostu (GD3200B / MH2024K / YX5200) bloklamayan DFPlayer Mini UART2 surucusu.
// ACK=0x00 kullanir -> klon ciplerde kilitlenme/timeout olmaz; BUSY (GPIO 34) gercek durumu okur.
class DFPlayerMini {
public:
    static constexpr uint8_t CMD_NEXT          = 0x01;
    static constexpr uint8_t CMD_PREV          = 0x02;
    static constexpr uint8_t CMD_PLAY_TRACK    = 0x03; // 1..2999 (kok/genel sira)
    static constexpr uint8_t CMD_SET_VOL       = 0x06; // 0..30
    static constexpr uint8_t CMD_SET_EQ        = 0x07; // 0=Normal..5=Bass
    static constexpr uint8_t CMD_SELECT_DEV    = 0x09; // 2=TF/SD
    static constexpr uint8_t CMD_RESET         = 0x0C;
    static constexpr uint8_t CMD_PLAY_RESUME   = 0x0D;
    static constexpr uint8_t CMD_PAUSE         = 0x0E;
    static constexpr uint8_t CMD_PLAY_FOLDER   = 0x0F; // p1=folder(1..99), p2=track(1..255)
    static constexpr uint8_t CMD_STOP          = 0x16;

    void begin(uint8_t rxPin, uint8_t txPin, uint8_t busyPin, uint8_t initVol = 22) {
        rxPin_   = rxPin;
        txPin_   = txPin;
        busyPin_ = busyPin;
        volume_  = constrain(initVol, 0, 30);

        pinMode(busyPin_, INPUT); // GPIO 34 sadece giris (dahili pull-up yok)
        Serial2.begin(9600, SERIAL_8N1, rxPin_, txPin_);

        bootAtMs_     = millis();
        initStage_    = 0;
        lastTxMs_     = 0;
        qHead_ = qTail_ = 0;
        paused_       = false;
        startedOnce_  = false;
        fallbackAtMs_ = 0;
        fallbackTrack_ = 0;
    }

    bool isPlaying() const {
        return digitalRead(busyPin_) == LOW;
    }

    uint8_t volume() const { return volume_; }

    void setVolume(uint8_t vol) {
        volume_ = constrain(vol, 0, 30);
        enqueue(CMD_SET_VOL, 0x00, volume_);
        Serial.printf("[DF] Ses -> %u/30\n", volume_);
    }

    void adjustVolume(int delta) {
        int next = constrain(static_cast<int>(volume_) + delta, 0, 30);
        setVolume(static_cast<uint8_t>(next));
    }

    void playTrack(uint16_t track) {
        if (track < 1) track = 1;
        paused_ = false;
        startedOnce_ = true;
        fallbackAtMs_ = 0;
        enqueue(CMD_PLAY_TRACK, static_cast<uint8_t>(track >> 8), static_cast<uint8_t>(track & 0xFF));
        Serial.printf("[DF] Parca #%u caliniyor\n", track);
    }

    void playFolder(uint8_t folder, uint8_t track, uint16_t rootFallbackTrack = 0) {
        folder = constrain(folder, 1, 99);
        track  = constrain(track, 1, 255);
        paused_ = false;
        startedOnce_ = true;
        enqueue(CMD_PLAY_FOLDER, folder, track);
        if (rootFallbackTrack > 0) {
            // Klasor yoksa (dosyalar SD kokundeyse) 450 ms sonra otomatik genel parcaya dus
            fallbackAtMs_  = millis() + 450;
            fallbackTrack_ = rootFallbackTrack;
        } else {
            fallbackAtMs_ = 0;
        }
        Serial.printf("[DF] Klasor %02u / %03u.mp3\n", folder, track);
    }

    void playHorn() {
        // 01/001.mp3 cal; klasor yoksa kokteki 1. parcaya dus
        playFolder(1, hornIdx_, 1);
    }

    void nextHorn() {
        hornIdx_ = (hornIdx_ % 5) + 1;
        playFolder(1, hornIdx_, hornIdx_);
    }

    void toggleRadio() {
        if (isPlaying()) {
            paused_ = true;
            fallbackAtMs_ = 0;
            enqueue(CMD_PAUSE, 0, 0);
            Serial.println("[DF] Duraklatildi");
        } else if (paused_ && startedOnce_) {
            paused_ = false;
            enqueue(CMD_PLAY_RESUME, 0, 0);
            Serial.println("[DF] Devam ediyor");
        } else {
            // 02/001.mp3 (radyo klasoru) dene; yoksa kok 1. parcaya otomatik dus
            playFolder(2, 1, 1);
        }
    }

    void nextTrack() {
        paused_ = false;
        startedOnce_ = true;
        fallbackAtMs_ = 0;
        enqueue(CMD_NEXT, 0, 0);
        Serial.println("[DF] Sonraki parca");
    }

    void prevTrack() {
        paused_ = false;
        startedOnce_ = true;
        fallbackAtMs_ = 0;
        enqueue(CMD_PREV, 0, 0);
        Serial.println("[DF] Onceki parca");
    }

    void stop() {
        paused_ = false;
        fallbackAtMs_ = 0;
        enqueue(CMD_STOP, 0, 0);
        Serial.println("[DF] Durduruldu");
    }

    void printStatus() const {
        Serial.printf("[DF] Durum: %s | Ses=%u/30 | BUSY(G%u)=%d | RX_Paket=%lu\n",
                      isPlaying() ? "CALIYOR" : (paused_ ? "DURAKLATILDI" : "BOSTA"),
                      volume_, busyPin_, digitalRead(busyPin_), (unsigned long)rxPackets_);
    }

    void tick(uint32_t now) {
        // 1. Acilista DFPlayer SD karti mount edene kadar (~1.1 sn) bekle, sonra TF + Ses kur
        if (initStage_ == 0 && (now - bootAtMs_) >= 1100) {
            enqueue(CMD_SELECT_DEV, 0x00, 0x02); // 0x02 = TF/MicroSD
            initStage_ = 1;
        } else if (initStage_ == 1 && (now - bootAtMs_) >= 1350) {
            enqueue(CMD_SET_VOL, 0x00, volume_);
            enqueue(CMD_SET_EQ, 0x00, 0x00); // Normal EQ
            initStage_ = 2;
            Serial.printf("[DF] UART2 (RX=G%u TX=G%u BUSY=G%u) hazir | Ses=%u/30\n",
                          rxPin_, txPin_, busyPin_, volume_);
        }

        // 2. Kuyruktaki komutlari >= 75 ms arayla gonder (klon cipler paket yutmasin)
        if (qHead_ != qTail_ && (now - lastTxMs_) >= 75) {
            const Cmd& c = queue_[qHead_];
            sendRaw(c.cmd, c.p1, c.p2);
            qHead_ = (qHead_ + 1) & Q_MASK;
            lastTxMs_ = now;
        }

        // 3. Klasor fallback kontrolu: klasor yoksa BUSY HIGH kalir -> kok parcasini cal
        if (fallbackAtMs_ != 0 && static_cast<int32_t>(now - fallbackAtMs_) >= 0) {
            fallbackAtMs_ = 0;
            if (!isPlaying() && fallbackTrack_ > 0) {
                uint16_t ft = fallbackTrack_;
                fallbackTrack_ = 0;
                Serial.printf("[DF] Klasor bulunamadi -> kok parca #%u deneniyor\n", ft);
                playTrack(ft);
            }
        }

        // 4. DFPlayer'dan gelen durum/hata yanitlarini bloklamadan oku (tani icin)
        while (Serial2.available() > 0) {
            uint8_t b = static_cast<uint8_t>(Serial2.read());
            if (rxIdx_ == 0 && b != 0x7E) continue;
            rxBuf_[rxIdx_++] = b;
            if (rxIdx_ >= 10) {
                rxIdx_ = 0;
                if (rxBuf_[9] == 0xEF) {
                    rxPackets_++;
                    uint8_t rcmd = rxBuf_[3];
                    uint8_t rp2  = rxBuf_[6];
                    if (rcmd == 0x3A && rp2 == 0x02)      Serial.println("[DF] SD kart takildi");
                    else if (rcmd == 0x3B && rp2 == 0x02) Serial.println("[DF] SD kart cikarildi");
                    else if (rcmd == 0x3F)                Serial.printf("[DF] Kart acilis cevabi (dev=0x%02X)\n", rp2);
                    else if (rcmd == 0x40)                Serial.printf("[DF] Hata kodu=0x%02X (SD/dosya kontrol et)\n", rp2);
                }
            }
        }
    }

private:
    struct Cmd { uint8_t cmd, p1, p2; };
    static constexpr uint8_t Q_SIZE = 8;
    static constexpr uint8_t Q_MASK = Q_SIZE - 1;

    void enqueue(uint8_t cmd, uint8_t p1, uint8_t p2) {
        uint8_t next = (qTail_ + 1) & Q_MASK;
        if (next == qHead_) qHead_ = (qHead_ + 1) & Q_MASK; // doluysa en eskiyi at
        queue_[qTail_] = {cmd, p1, p2};
        qTail_ = next;
    }

    void sendRaw(uint8_t cmd, uint8_t p1, uint8_t p2) {
        uint8_t pkt[10] = {0x7E, 0xFF, 0x06, cmd, 0x00, p1, p2, 0x00, 0x00, 0xEF};
        uint16_t sum = 0;
        for (int i = 1; i <= 6; ++i) sum += pkt[i];
        uint16_t cs = static_cast<uint16_t>(0u - sum);
        pkt[7] = static_cast<uint8_t>(cs >> 8);
        pkt[8] = static_cast<uint8_t>(cs & 0xFF);
        Serial2.write(pkt, sizeof(pkt));
    }

    uint8_t  rxPin_        = 16;
    uint8_t  txPin_        = 17;
    uint8_t  busyPin_      = 34;
    uint8_t  volume_       = 22;
    uint8_t  initStage_    = 0;
    uint8_t  hornIdx_      = 1;
    bool     paused_       = false;
    bool     startedOnce_  = false;
    uint32_t bootAtMs_     = 0;
    uint32_t lastTxMs_     = 0;
    uint32_t fallbackAtMs_ = 0;
    uint16_t fallbackTrack_= 0;

    Cmd      queue_[Q_SIZE]{};
    uint8_t  qHead_        = 0;
    uint8_t  qTail_        = 0;

    uint8_t  rxBuf_[10]{};
    uint8_t  rxIdx_        = 0;
    uint32_t rxPackets_    = 0;
};
