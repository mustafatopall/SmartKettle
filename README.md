# SmartKettle

ESP32-S3 tabanlı, kestirimci sıcaklık kontrol algoritması kullanan akıllı su ısıtıcı sistemi.

## Proje Yapısı

```
SmartKettle/
├── firmware/
│   ├── SmartKettle.ino          # Ana firmware
│   ├── TemperatureSensor.h      # DS18B20 sensör sınıfı (header)
│   ├── TemperatureSensor.cpp    # DS18B20 sensör sınıfı (kaynak)
│   ├── RelayController.h        # Röle kontrol sınıfı (header)
│   ├── RelayController.cpp      # Röle kontrol sınıfı (kaynak)
│   └── data/                    # LittleFS web arayüzü dosyaları
│       ├── index.html
│       ├── style.css
│       └── script.js
├── docs/
│   └── circuit_diagram.pdf      # Devre şeması
└── README.md
```

## Donanım

| Bileşen | Model | GPIO |
|---------|-------|------|
| Mikrodenetleyici | ESP32-S3 | - |
| Sıcaklık Sensörü | DS18B20 (Waterproof) | GPIO 4 |
| Röle Modülü | 5V Low-Trigger Relay | GPIO 5 |
| Isıtıcı Eleman | 220V Kettle Rezistansı | Röle üzerinden |

Devre şeması: [docs/circuit_diagram.pdf](docs/circuit_diagram.pdf)

DS18B20 sensörü 4.7k ohm pull-up direnci ile VCC hattına bağlanır. Röle modülü low-trigger olarak çalışır; GPIO pini LOW seviyesine çekildiğinde röle aktif olur. Güvenlik için röle kapatma işlemi `pinMode(pin, INPUT)` ile Hi-Z moduna alınarak yapılır.

## Sıcaklık Ölçüm Sistemi

DS18B20 sensörü 9-bit çözünürlük ve asenkron okuma modunda çalışır.

| Parametre | Değer |
|-----------|-------|
| Çözünürlük | 9-bit |
| Hassasiyet | +-0.5 C |
| Dönüşüm süresi | 93.75 ms |
| Okuma aralığı | 100 ms |
| Okuma frekansı | ~10 Hz |

Asenkron okuma sayesinde `loop()` fonksiyonu bloklanmaz. `requestTemperatures()` bir sonraki ölçüm için dönüşüm başlatır, `getTempCByIndex(0)` ise bir önceki dönüşüm sonucunu okur.

## Kestirimci Sıcaklık Kontrol Algoritması

### Problem

Elektrikli ısıtıcı elemanlarda termal atalet (thermal inertia) önemli bir sorun oluşturur. Röle kapatıldıktan sonra ısıtıcı eleman ve su içindeki birikmiş ısı enerjisi, sıcaklığın bir süre daha yükselmeye devam etmesine neden olur. Bu durum "overshoot" olarak adlandırılır.

Örnek: Hedef 90 C olan bir ısıtma işleminde, basit eşik kontrolü ile röle 90 C'de kapatılırsa, sıcaklık termal atalet nedeniyle 95-97 C'ye kadar yükselir.

### Çözüm: Türev Tabanlı Tahmin

Sistem, sıcaklık değişim hızını (türev) ölçerek, röle kapandıktan sonra sıcaklığın ne kadar daha yükseleceğini önceden tahmin eder ve röleyi erken kapatır.

#### Veri Toplama

Son 5 saniyenin sıcaklık değerleri bir dairesel tamponda tutulur:

```
tempHistory[0] = en son ölçüm
tempHistory[1] = 1 sn önceki
tempHistory[2] = 2 sn önceki
tempHistory[3] = 3 sn önceki
tempHistory[4] = 4 sn önceki
```

Her saniye güncellenir.

#### Isıtma Hızı Hesabı

```
tempIncreaseIn5Sec = tempHistory[0] - tempHistory[4]
currentHeatingRate = tempIncreaseIn5Sec / 5.0    (birim: C/sn)
```

Örnek: Son 5 saniyede sıcaklık 72.0 C'den 73.5 C'ye çıktıysa:

```
tempIncreaseIn5Sec = 73.5 - 72.0 = 1.5 C
currentHeatingRate = 1.5 / 5.0 = 0.3 C/sn
```

#### Tahmini Zirve Sıcaklık

```
predictedTemp = currentTemp + (currentHeatingRate * K_SABITI)
```

`K_SABITI` (38.5), sistemin termal gecikme sabitidir. Rölenin kapanmasından sonra sıcaklığın ne kadar daha artacağını belirler. Bu değer deneysel olarak kalibre edilmiştir.

Örnek: Mevcut sıcaklık 82 C, ısıtma hızı 0.3 C/sn ise:

```
predictedTemp = 82.0 + (0.3 * 38.5) = 82.0 + 11.55 = 93.55 C
```

Hedef 90 C ise: 93.55 >= 90.0, dolayısıyla röle kapatılır. Sistem 82 C'de röleyi kapatır, sıcaklık termal ataletle ~90 C'ye yükselir.

#### Kapatma Kararı

```
shouldShutOff() = (predictedTemp >= targetTemp)
```

Bu fonksiyon sadece sürekli ısıtma modunda (hedeften 7 C'den uzakken) uygulanır. Pulse modda kestirimci kapatma devre dışı bırakılır, çünkü pulse'ın kendi duty cycle mekanizması overshoot'u sınırlar.

### Sayısal Örnek

Hedef: 90 C, su hacmi: 500 mL

| Zaman (sn) | Sıcaklık (C) | Isıtma Hızı (C/sn) | Tahmini Zirve (C) | Röle |
|------------|-------------|--------------------|--------------------|------|
| 0 | 25.0 | - | - | ACIK |
| 30 | 55.0 | 0.45 | 72.3 | ACIK |
| 60 | 72.0 | 0.35 | 85.5 | ACIK |
| 75 | 80.0 | 0.30 | 91.6 | KAPALI |
| 90 | 89.5 | - | - | KAPALI |

Röle 80 C'de kapatılır. Sıcaklık termal ataletle ~89.5 C'ye yükselir. Hata: 0.5 C.

## Isıtma Modları

### 1. Sürekli Isıtma

Hedef sıcaklığa 7 C'den fazla mesafe varsa röle sürekli açık tutulur. Kestirimci algoritma ile kapatma kararı verilir.

### 2. Kademeli Pulse Isıtma

Hedef sıcaklığa 7 C'den az mesafe varsa, sabit sürekli ısıtma yerine kısa süreli açma-kapama döngüleri (pulse) uygulanır. Bu yaklaşım, az miktarda enerji vererek hedefe yavaşça yaklaşmayı sağlar.

| Hedefe Mesafe | Açık Süresi | Periyot | Duty Cycle |
|---------------|-------------|---------|------------|
| 5-7 C | 1500 ms | 4000 ms | %37.5 |
| 3-5 C | 1000 ms | 4000 ms | %25.0 |
| 0-3 C | 500 ms | 5000 ms | %10.0 |

Pulse modu aktif olabilmesi için `currentHeatingRate < 0.2 C/sn` koşulu sağlanmalıdır. Bu, sürekli ısıtmadan pulse moduna geçişin yalnızca ısıtma hızı yeterince düşmüş olduğunda yapılmasını garantiler.

Pulse modda kestirimci kapatma devre dışıdır. Röle duty cycle ile sınırlandığından, her pulse'ta aktarılan enerji zaten düşüktür ve overshoot riski minimumdur.

### 3. Sıcak Tutma Modu

Kullanıcı tarafından etkinleştirildiğinde, hedef sıcaklığa ulaşıldıktan sonra 10 dakika boyunca sıcaklık korunur.

Sıcaklık hedefin altına düştüğünde pulse ısıtma uygulanır:

| Hedefe Mesafe | Açık Süresi | Periyot |
|---------------|-------------|---------|
| >= 2 C | 1500 ms | 4000 ms |
| < 2 C | 800 ms | 5000 ms |

Sıcak tutma modunda da kestirimci kapatma aktiftir. Röle açıkken `predictedTemp >= targetTemp` koşulu sağlanırsa röle kapatılır.

### 4. Coasting Modu

Kestirimci algoritma röleyi erken kapattığında, sıcaklık termal ataletle yükselmeye devam eder. Bu süreçte web arayüzü hala "ISITILIYOR" gösterir.

Coasting modu aşağıdaki koşullardan biri sağlandığında sona erer:
- Sıcaklık hedefe ulaştı: `currentTemp >= coastingTargetTemp`
- Sıcaklık zirve yapıp düşmeye başladı: `coastingPeakTemp - currentTemp >= 0.5`

## Web Arayüzü

ESP32 üzerinde çalışan asenkron web sunucusu, LittleFS dosya sisteminden HTML/CSS/JS dosyalarını sunar. Arayüz iki kontrol modu sunar:

**Yapay Zeka Modu:** Kullanıcı doğal dilde içecek adı yazar (örneğin "yeşil çay"). Gemini API üzerinden ideal demleme sıcaklığı sorgulanır. API'dan geçersiz cevap (0) döndüğünde hata gösterilir.

**Manuel Mod:** Slider ile 40-100 C aralığında hedef seçilir.

### REST API

| Endpoint | Metot | Açıklama |
|----------|-------|----------|
| `/status` | GET | `{"temp": "72.5", "state": "ISITILIYOR"}` |
| `/set_target?temp=90&keepWarm=true` | GET | Hedef sıcaklık ayarla |
| `/stop` | GET | Isıtmayı durdur |

`/set_target` endpoint'i, hedef sıcaklık mevcut sıcaklıktan düşük veya eşitse HTTP 400 döndürür.

Durum değerleri: `BEKLEMEDE`, `ISITILIYOR`, `SICAK TUTULUYOR`

`ISITILIYOR` durumu, röle fiziksel olarak kapalı olsa bile (pulse OFF periyodu, coasting) aktif hedef olduğu sürece döndürülür. Bu sayede arayüzde yanıltıcı durum değişiklikleri önlenir.

## Röle Kontrol Stratejisi

Röle modülü low-trigger olarak çalışır. Kapatma işlemi `digitalWrite(pin, HIGH)` yerine `pinMode(pin, INPUT)` ile yapılır. Bu yaklaşım, GPIO pinini yüksek empedans (Hi-Z) durumuna alarak röle bobininin enerjisiz kalmasını garanti eder. Böylece yazılım hatası veya beklenmedik yeniden başlatma durumlarında röle varsayılan olarak kapalı kalır.

## Kurulum

### Gerekli Kütüphaneler

- OneWire
- DallasTemperature
- ESPAsyncWebServer
- AsyncTCP
- LittleFS (ESP32 Core ile birlikte gelir)

### Yükleme

1. `firmware/SmartKettle.ino` dosyasındaki `ssid` ve `password` değerlerini kendi ağ bilgilerinizle değiştirin.

2. Arduino IDE'de kart olarak "ESP32S3 Dev Module" seçin.

3. Firmware'i yükleyin (Upload).

4. LittleFS dosyalarını yükleyin:

```bash
mklittlefs -c firmware/data -p 256 -b 4096 -s 1441792 littlefs.bin
esptool --chip esp32s3 --port /dev/cu.usbmodem101 --baud 921600 write-flash 0x290000 littlefs.bin
```

5. Serial Monitor'den IP adresini okuyun ve tarayıcıdan bağlanın.
