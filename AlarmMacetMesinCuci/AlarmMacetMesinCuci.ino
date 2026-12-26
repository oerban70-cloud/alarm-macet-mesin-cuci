/*
 * Alarm Macet Mesin Cuci — ESP32 + jepit arus SCT-013 + getar SW-420
 * + OLED + buzzer
 *
 * Mesin cuci yang berdengung tetapi pulsatornya tidak berputar
 * (kapasitor lemah, beban menggumpal, vanbelt, bearing) membuat
 * motor menarik arus besar terus-menerus dan makin panas. Alat ini
 * MEMANTAU dari luar: jepit arus SCT-013-005 dijepitkan ke SATU
 * kabel mesin cuci (tanpa memotong kabel, tanpa menyentuh PLN),
 * sensor getar SW-420 ditempel di bodi mesin. Bila arus tinggi
 * terus-menerus selama 20 detik dan bodi bergetar berdengung,
 * buzzer berbunyi berpola, LED merah berkedip, dan kejadiannya
 * DICATAT: hitungan kejadian + durasi berdengung terakhir disimpan
 * di memori NVS, tetap ada walau alat mati listrik.
 *
 * Alat ini hanya memantau dan mencatat. Ia tidak menyalakan atau
 * mematikan mesin cuci, dan tidak memperbaiki penyebab macetnya.
 * Ambang arus adalah contoh awal — kalibrasi per mesin (lihat
 * konstanta AMBANG_ARUS_A dan README).
 *
 * Video YouTube (Short): https://youtube.com/shorts/vhTCu58i43U
 * Video tutorial lengkap: https://www.youtube.com/watch?v=bhqWJCK62Rs
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 *
 * Wiring:
 *   SCT-013-005 (5A/1V): keluaran -> simpul tengah bias -> GPIO34
 *            (ADC1). Bias: 3V3 -> resistor 10k -> simpul tengah
 *            -> resistor 10k -> GND, kapasitor 10uF dari simpul
 *            tengah ke GND. Jepit hanya SATU kabel (fasa atau
 *            netral saja, jangan dua-duanya sekaligus).
 *   SW-420:  VCC 3V3, GND, DO -> GPIO26 (ditempel di bodi mesin)
 *   OLED SSD1306 I2C 0x3C: VCC 3V3, GND, SDA GPIO21, SCL GPIO22
 *   Buzzer aktif: + ke 5V, - ke kolektor 2N2222, emitor ke GND,
 *                 basis GPIO27 lewat resistor 1k
 *   LED merah: GPIO25 lewat resistor 220 ohm, katoda ke GND
 *   Tombol diam: GPIO33 ke GND (pull-up internal)
 *   Tombol reset catatan: GPIO32 ke GND (pull-up internal),
 *            tahan 3 detik untuk menghapus hitungan
 *
 * Library: Adafruit SSD1306 + Adafruit GFX + Adafruit BusIO
 * (zip tersedia di folder libraries/ repo ini). Preferences
 * (NVS) adalah bawaan core ESP32.
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include <math.h>

// ---------------- Konfigurasi pin ----------------
constexpr uint8_t PIN_ARUS_ADC      = 34;  // SCT-013 lewat bias 1,65V
constexpr uint8_t PIN_GETAR         = 26;  // DO SW-420
constexpr uint8_t PIN_SDA_OLED      = 21;
constexpr uint8_t PIN_SCL_OLED      = 22;
constexpr uint8_t PIN_BUZZER        = 27;  // basis 2N2222 lewat 1k
constexpr uint8_t PIN_LED_MERAH     = 25;  // lewat resistor 220 ohm
constexpr uint8_t PIN_TOMBOL_DIAM   = 33;
constexpr uint8_t PIN_TOMBOL_RESET  = 32;

// ---------------- Konfigurasi perilaku ----------------
// SCT-013-005: keluaran 1 Vrms pada 5 A, jadi sekitar 0,2 V per A.
// Arus dihitung dari RMS tegangan ADC di sekitar bias 1,65 V.
// Ambang di bawah ini CONTOH awal untuk mesin dua tabung rumahan;
// ukur arus mesinmu saat berputar normal dan saat mulai berputar,
// lalu sesuaikan. Motor yang macet berdengung menarik arus besar
// yang TIDAK turun-turun, sedangkan putaran normal arusnya
// naik-turun mengikuti siklus bolak-balik pulsator.
constexpr float    VOLT_PER_AMPERE   = 0.2f;   // SCT-013-005
constexpr float    AMBANG_ARUS_A     = 1.6f;   // di atas ini = dugaan macet
constexpr uint32_t MACET_ALARM_MS    = 20000;  // arus tinggi terus -> alarm
constexpr uint32_t JENDELA_RMS_MS    = 200;    // jendela ukur RMS
constexpr uint32_t DIAM_MS           = 600000; // tombol diam 10 menit
constexpr uint32_t TAHAN_RESET_MS    = 3000;   // tahan reset 3 detik
constexpr uint32_t KEDIP_LED_MS      = 500;
constexpr uint32_t POLA_BUZZER_MS    = 2000;   // 2 beep per 2 detik
constexpr uint32_t BEEP_MS           = 180;
constexpr float    TEGANGAN_ADC_REF  = 3.3f;
constexpr float    ADC_MAKS          = 4095.0f;

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
Preferences nvs;

float    arusTerakhirA   = 0.0f;
bool     bodiBergetar    = false;
bool     alarmAktif      = false;
uint32_t macetSejakMs    = 0;   // 0 = tidak sedang diduga macet
uint32_t diamSampaiMs    = 0;
uint32_t hitunganKejadian = 0;  // tersimpan di NVS
uint32_t durasiTerakhirDetik = 0; // tersimpan di NVS

// Ukur arus RMS dari jepit SCT-013 selama satu jendela.
// Bias 1,65 V dibuang dengan menghitung rata-rata sampel dulu.
float ukurArusRms() {
  const uint32_t mulai = millis();
  double jumlah = 0.0;
  double jumlahKuadrat = 0.0;
  uint32_t sampel = 0;
  while (millis() - mulai < JENDELA_RMS_MS) {
    const double v = analogRead(PIN_ARUS_ADC) * TEGANGAN_ADC_REF / ADC_MAKS;
    jumlah += v;
    jumlahKuadrat += v * v;
    sampel++;
  }
  if (sampel == 0) return 0.0f;
  const double rata = jumlah / sampel;
  double variansi = jumlahKuadrat / sampel - rata * rata;
  if (variansi < 0.0) variansi = 0.0;
  const double vrms = sqrt(variansi);
  return (float)(vrms / VOLT_PER_AMPERE);
}

void simpanCatatan() {
  nvs.putUInt("hitung", hitunganKejadian);
  nvs.putUInt("durasi", durasiTerakhirDetik);
}

void tampilkanLayar() {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print(alarmAktif ? "ALARM MACET!" : "Pantau mesin cuci");
  oled.setTextSize(3);
  oled.setCursor(0, 16);
  oled.print(arusTerakhirA, 1);
  oled.setTextSize(2);
  oled.print(" A");
  oled.setTextSize(1);
  oled.setCursor(0, 46);
  oled.print("Kejadian tercatat: ");
  oled.print(hitunganKejadian);
  oled.setCursor(0, 56);
  oled.print("Terakhir: ");
  oled.print(durasiTerakhirDetik);
  oled.print(" detik");
  oled.display();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_GETAR, INPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED_MERAH, OUTPUT);
  pinMode(PIN_TOMBOL_DIAM, INPUT_PULLUP);
  pinMode(PIN_TOMBOL_RESET, INPUT_PULLUP);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_LED_MERAH, LOW);
  analogReadResolution(12);

  Wire.begin(PIN_SDA_OLED, PIN_SCL_OLED);
  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);

  nvs.begin("alarm-macet", false);
  hitunganKejadian = nvs.getUInt("hitung", 0);
  durasiTerakhirDetik = nvs.getUInt("durasi", 0);
  tampilkanLayar();
}

void loop() {
  const uint32_t sekarang = millis();
  arusTerakhirA = ukurArusRms();
  bodiBergetar = (digitalRead(PIN_GETAR) == HIGH);

  const bool didugaMacet =
      (arusTerakhirA >= AMBANG_ARUS_A) && bodiBergetar;

  if (didugaMacet && macetSejakMs == 0) {
    macetSejakMs = sekarang;
  }
  if (!didugaMacet && macetSejakMs != 0) {
    // Dugaan macet berakhir: catat durasinya bila alarm sempat bunyi.
    if (alarmAktif) {
      durasiTerakhirDetik = (sekarang - macetSejakMs) / 1000;
      simpanCatatan();
    }
    macetSejakMs = 0;
    alarmAktif = false;
  }
  if (didugaMacet && !alarmAktif &&
      sekarang - macetSejakMs >= MACET_ALARM_MS) {
    alarmAktif = true;
    hitunganKejadian++;
    simpanCatatan();
    Serial.printf("Alarm macet ke-%u, arus %.2f A\n",
                  hitunganKejadian, arusTerakhirA);
  }

  // Tombol diam: buzzer berhenti 10 menit, LED tetap berkedip.
  if (digitalRead(PIN_TOMBOL_DIAM) == LOW) {
    diamSampaiMs = sekarang + DIAM_MS;
  }
  // Tombol reset catatan: tahan 3 detik.
  static uint32_t resetSejakMs = 0;
  if (digitalRead(PIN_TOMBOL_RESET) == LOW) {
    if (resetSejakMs == 0) resetSejakMs = sekarang;
    if (sekarang - resetSejakMs >= TAHAN_RESET_MS) {
      hitunganKejadian = 0;
      durasiTerakhirDetik = 0;
      simpanCatatan();
      resetSejakMs = 0;
    }
  } else {
    resetSejakMs = 0;
  }

  const bool bolehBunyi = alarmAktif && (sekarang >= diamSampaiMs);
  const uint32_t fase = sekarang % POLA_BUZZER_MS;
  const bool beep = bolehBunyi &&
      (fase < BEEP_MS || (fase >= 400 && fase < 400 + BEEP_MS));
  digitalWrite(PIN_BUZZER, beep ? HIGH : LOW);
  digitalWrite(PIN_LED_MERAH,
               (alarmAktif && (sekarang / KEDIP_LED_MS) % 2 == 0)
                   ? HIGH : LOW);

  tampilkanLayar();
  delay(50);
}
