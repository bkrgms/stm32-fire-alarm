# Yangın Algılama ve Alarm Kontrol Sistemi

STM32F401RET6 için C ve STM32 HAL ile geliştirdiğim bir yangın alarmı prototipi. Sistem duman ve sıcaklık girişlerini saniyede bir okur. Bir sensör art arda üç ölçümde eşiği aşarsa LED ve buzzer devreye girer. Her ölçümün sonucu UART üzerinden izlenebilir.

![STM32CubeMX pin görünümü: STM32F401RETx üzerinde ADC, USART2, alarm LED’i, buzzer ve sıfırlama butonu pinleri](docs/cubemx-pinout.png)

![Duman ve sıcaklık girişlerinden ADC1'e, karar mantığına, LED ve buzzer ile UART çıkışlarına giden akış. TIM2 örneklemeyi, PC13 alarm sıfırlamayı yönetir.](docs/sistem-akisi.svg)

[**Teknik doküman (PDF)**](docs/FireAlarm_Teknik_Dokuman.pdf) · [CubeMX yapılandırması](FireAlarm_Stm_Bg_8.ioc) · [Uygulama kodu](Core/Src/main.c) · [Test çıktısı](Test/sonuc.txt)

## Ölçüm ve bağlantılar

TIM2'yi 16 MHz giriş saatiyle çalıştırdım. Prescaler `15999`, sayaç periyodu `999` olduğunda kesme periyodu 1 saniyedir. Kesme yalnızca sayaç değerini artırır. ADC okumasını, alarm kararını ve UART gönderimini ana döngü yapar.

| İşlev | Pin / çevre birimi | Ayar |
| --- | --- | --- |
| Duman girişi | PA0 / ADC1_IN0 | Rank 1, eşik **2500** |
| Sıcaklık girişi | PA1 / ADC1_IN1 | Rank 2, eşik **1800** |
| Alarm LED'i | PA5 | GPIO çıkışı, aktif yüksek |
| Aktif buzzer sürücüsü | PB0 | GPIO çıkışı, aktif yüksek |
| Reset butonu | PC13 | Dahili pull-up, basışta LOW, 30 ms filtre |
| Seri iletişim | USART2, PA2 TX / PA3 RX | 115200 baud, 8N1 |

ADC1 iki kanalı 12 bit çözünürlükle sırasıyla okur. Her kanal için örnekleme süresi 84 çevrimdir. Eşikler ham ADC değeridir. Fiziksel birime çevirmek için kullanılan sensörün transfer eğrisi ve kalibrasyonu gerekir.

## Sistem nasıl karar veriyor?

| Durum | Koşul ve davranış |
| --- | --- |
| `NORMAL` | Ölçümler geçerli ve alarm kilitlenmemiş. Kısa eşik aşımları bu durumda kalabilir. |
| `ALARM` | Aynı sensör eşiği art arda üç geçerli ölçümde aştı. LED ve buzzer açık kalır. Güvenli ölçümler sırasında yapılan yeni bir buton basışı, bir sonraki ölçüm de güvenliyse alarmı sıfırlar. |
| `FAULT` | Bir giriş 100–4000 aralığı dışında, ADC okuması başarısız veya bir ölçüm periyodu kaçırıldı. Alarm daha önce kilitlenmişse LED ve buzzer açık kalır. |

Her sensörün sayacı ayrı. Eşiğe eşit, eşik altı veya geçersiz bir ölçüm ilgili sayacı sıfırlar. Örneğin duman için `2600 → 2700 → 2400` alarm üretmez. `2600 → 2700 → 2800` ise üçüncü ölçümde alarmı tetikler. Eşik aşımı veya hata sürerken yapılan basış alarmı kapatmaz.

Fiziksel bağlantıda her analog girişin kart tarafında harici bir pull-down direnci varsaydım. Böylece sensör kablosu ayrıldığında giriş sıfıra yaklaşır ve aralık kontrolü `FAULT` üretir.

## Donanımsız doğrulama

CubeIDE derlemesi **0 hata, 0 uyarı** ile tamamlandı. Bilgisayarda HAL girişlerini simüle eden test, `main.c` içindeki karar mantığını çalıştırır. UART mesajı ve iki GPIO çıkış komutu **20/20** örnekte beklenen değerlerle eşleşti.

| Testten örnek | Çıktı |
| --- | --- |
| Duman iki kez yüksek, üçüncü ölçüm eşik altında | `NORMAL`, çıkışlar kapalı |
| Duman art arda üç kez 2600 | Üçüncü ölçümde `ALARM`, çıkışlar açık |
| Duman yüksekken butona basıldı | `ALARM`, çıkışlar açık |
| Ölçümler güvenli ve yeni bir basış geldi | `NORMAL`, çıkışlar kapalı |
| Duman girişi 0 olarak okundu | `FAULT` |
| Alarm kilitliyken sıcaklık girişi 4095 oldu | `FAULT`, çıkışlar açık |

UART formatının testten bir örneği:

```text
t=7 smoke_raw=2600 temp_raw=1000 adc_ok=1 state=ALARM alarm_out=1
```

Testi tekrarlamak için proje kökünde bir C derleyicisiyle çalıştır:

```sh
sh Test/test_alarm.sh
```

Kart üzerindeki sinyaller ve fiziksel zamanlama ölçülmedi. Test, uygulamanın bu girişlere verdiği yazılım tepkisini doğrular.

## CubeIDE'de açma

1. Depoyu klonla. STM32CubeIDE'de **File → Import → General → Existing Projects into Workspace** adımlarını izle.
2. Klonlanan klasörü seç ve **Finish**'e bas.
3. Sol paneldeki `FireAlarm_Stm_Bg_8` projesine sağ tıkla ve **Build Project** seç.
