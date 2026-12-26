# Alarm Macet Mesin Cuci — ESP32 + SCT-013 + SW-420 + OLED + Buzzer

Mesin cuci berdengung tetapi pulsatornya tidak berputar? Penyebab
terseringnya kapasitor lemah, beban cucian menggumpal, vanbelt
kendor/aus, atau bearing macet. Kalau dibiarkan berdengung, motor
menarik arus besar terus-menerus dan makin panas.

Alat ini memantau dari luar tanpa menyentuh listrik mesin. Jepit
arus SCT-013-005 dijepitkan ke SATU kabel mesin cuci (tanpa
memotong kabel), dan sensor getar SW-420 ditempel di bodi mesin.
Putaran normal arusnya naik-turun mengikuti siklus bolak-balik
pulsator. Bila arus tinggi tidak turun-turun selama 20 detik dan
bodi bergetar berdengung, buzzer berbunyi berpola dan LED merah
berkedip: matikan mesin dan cek sekarang. Kejadiannya dicatat —
hitungan kejadian dan durasi berdengung terakhir tersimpan di
memori NVS, tetap ada walau alat mati listrik, dan tampil di OLED
bersama angka arusnya. Ada tombol diam 10 menit (LED tetap
berkedip) dan tombol reset catatan (tahan 3 detik).

Alat ini hanya memantau dan mencatat dugaan macet dari pola arus
dan getaran. Ia tidak menyalakan atau mematikan mesin cuci, tidak
menyentuh PLN, dan tidak memperbaiki penyebab macetnya. Ambang
arus 1,6 A di kode adalah contoh awal — ukur arus mesinmu saat
berputar normal, lalu kalibrasi konstanta AMBANG_ARUS_A.

Video YouTube (Short): https://youtube.com/shorts/vhTCu58i43U
Video tutorial lengkap: https://www.youtube.com/watch?v=bhqWJCK62Rs
Channel: Sagalana — https://www.youtube.com/@sagalana8347

## Skema

![Skema alarm macet mesin cuci](schematic.png)

## Tabel wiring

| Komponen | Pin komponen | Pin ESP32 / tujuan |
|---|---|---|
| SCT-013-005 | Keluaran | simpul bias, lalu GPIO34 |
| SCT-013-005 | Kawat kedua | GND |
| Pembagi bias | 3V3 - resistor 10k - simpul bias - resistor 10k - GND | simpul bias sekitar 1,65 V |
| Kapasitor 10uF | + ke simpul bias | - ke GND |
| SW-420 | VCC | 3V3 |
| SW-420 | DO | GPIO26 |
| SW-420 | GND | GND |
| OLED SSD1306 (I2C 0x3C) | VCC | 3V3 |
| OLED SSD1306 | GND | GND |
| OLED SSD1306 | SDA | GPIO21 |
| OLED SSD1306 | SCL | GPIO22 |
| Buzzer aktif | + | 5V (VIN) |
| Buzzer aktif | - | kolektor 2N2222, emitor ke GND, basis GPIO27 lewat resistor 1k |
| LED merah | anoda lewat resistor 220 ohm | GPIO25, katoda ke GND |
| Tombol diam | satu kaki | GPIO33, kaki lain GND (pull-up internal) |
| Tombol reset catatan | satu kaki | GPIO32, kaki lain GND (pull-up internal) |

Jepit SCT-013 hanya ke SATU kabel (fasa atau netral saja). Kalau
dua kabel dijepit sekaligus, medan magnetnya saling meniadakan
dan arus terbaca nol.

## Cara kerja

1. ESP32 mengukur arus RMS dari jepit SCT-013 tiap jendela
   200 ms di sekitar bias 1,65 V (SCT-013-005 sekitar 0,2 V
   per ampere).
2. Bila arus di atas ambang DAN sensor getar membaca bodi
   bergetar terus selama 20 detik, alarm berbunyi dan hitungan
   kejadian bertambah satu, tersimpan di NVS.
3. Alarm berhenti sendiri bila arus turun kembali; durasi
   berdengung terakhir ikut tercatat.
4. Tombol diam mendiamkan buzzer 10 menit; tahan tombol reset
   3 detik untuk menghapus catatan.

## Konfigurasi

Semua angka ada di bagian atas sketch `AlarmMacetMesinCuci.ino`:
pin, `AMBANG_ARUS_A`, `MACET_ALARM_MS`, `DIAM_MS`. Kalibrasi
ambang dengan melihat angka arus di OLED saat mesin berputar
normal dan saat mulai berputar.

## Verifikasi

Sketch terverifikasi compile dengan arduino-cli 1.6.0, ESP32
Dev Module, core 4.0.0: 345.493 byte (26%) program, RAM global
24.920 byte (7%). Library Adafruit SSD1306 + GFX + BusIO tersedia
sebagai zip di folder `libraries/`. Preferences (NVS) bawaan
core ESP32. Belum diuji fisik di mesin cuci — angka ambang adalah
contoh awal yang wajib dikalibrasi per mesin.

## Lisensi

MIT — lihat berkas LICENSE.
