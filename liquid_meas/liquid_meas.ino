#include <Wire.h>
#include <EEPROM.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
#define SCREEN_ADDRESS 0x3C

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

const uint8_t TRIG_PIN = 9;
const uint8_t ECHO_PIN = 10;
const uint8_t BTN_MIN  = 7;
const uint8_t BTN_MAX  = 8;

const float    SICAKLIK       = 20.0;  
const uint8_t  PENCERE        = 9;     
const uint8_t  BUDAMA         = 2;     
const unsigned long PING_ARALIK = 60;  
const float    EMA_ALFA       = 0.20;  
const float    SPIKE_LIMIT    = 8.0;   
const uint8_t  SPIKE_SABIR    = 4;     
const uint8_t  YUZDE_OLU_BANT = 2;     
const float    MIN_ARALIK     = 8.0;   
const uint8_t  KAL_ORNEK      = 15;    
const float    KAL_MAX_SAPMA  = 1.0;   

const float CM_PER_US = (331.3 + 0.606 * SICAKLIK) / 10000.0;


const int ADR_IMZA = 0;   
const int ADR_MIN  = 2;   
const int ADR_MAX  = 6;   
const uint16_t IMZA = 0xA55A;

const float VARSAYILAN_MIN = 30.0;
const float VARSAYILAN_MAX = 5.0;

float minMesafe, maxMesafe;


float   pencere[PENCERE];
uint8_t pIdx = 0, pSayi = 0;
float   filtreli = -1.0;
uint8_t spikeSayac = 0;
uint8_t hataSayac = 0;
int     gosterilenYuzde = -1;

unsigned long sonPing = 0, sonEkran = 0, sonBasma = 0;
const unsigned long DEBOUNCE = 300;


void eepromYukle() {
  uint16_t imza;
  EEPROM.get(ADR_IMZA, imza);
  if (imza == IMZA) {
    EEPROM.get(ADR_MIN, minMesafe);
    EEPROM.get(ADR_MAX, maxMesafe);
    if (isnan(minMesafe) || isnan(maxMesafe) ||
        minMesafe < 2.0 || minMesafe > 400.0 ||
        maxMesafe < 2.0 || maxMesafe > 400.0) {
      minMesafe = VARSAYILAN_MIN;  maxMesafe = VARSAYILAN_MAX;
    }
  } else {
    minMesafe = VARSAYILAN_MIN;  maxMesafe = VARSAYILAN_MAX;
  }
}

void eepromKaydet() {
  EEPROM.put(ADR_MIN, minMesafe);
  EEPROM.put(ADR_MAX, maxMesafe);
  uint16_t imza = IMZA;
  EEPROM.put(ADR_IMZA, imza);
}


float mesafeOlcHam() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long sure = pulseIn(ECHO_PIN, HIGH, 30000UL);
  if (sure == 0) return -1.0;
  float d = sure * CM_PER_US / 2.0;
  if (d < 2.0 || d > 400.0) return -1.0;   
  return d;
}


void pencereEkle(float d) {
  pencere[pIdx] = d;
  pIdx = (pIdx + 1) % PENCERE;
  if (pSayi < PENCERE) pSayi++;
}

void siralaKucuktenBuyuge(float *a, uint8_t n) {
  for (uint8_t i = 1; i < n; i++) {
    float k = a[i];
    int8_t j = i - 1;
    while (j >= 0 && a[j] > k) { a[j + 1] = a[j]; j--; }
    a[j + 1] = k;
  }
}


float budanmisOrtalama() {
  if (pSayi == 0) return -1.0;
  float t[PENCERE];
  for (uint8_t i = 0; i < pSayi; i++) t[i] = pencere[i];
  siralaKucuktenBuyuge(t, pSayi);

  uint8_t bud = (pSayi >= 2 * BUDAMA + 3) ? BUDAMA : (pSayi >= 5 ? 1 : 0);
  float top = 0; uint8_t s = 0;
  for (uint8_t i = bud; i < pSayi - bud; i++) { top += t[i]; s++; }
  return top / s;
}


float pencereYayilim() {
  if (pSayi < 3) return 99.0;
  float mn = pencere[0], mx = pencere[0];
  for (uint8_t i = 1; i < pSayi; i++) {
    if (pencere[i] < mn) mn = pencere[i];
    if (pencere[i] > mx) mx = pencere[i];
  }
  return mx - mn;
}


void filtreGuncelle(float yeni) {
  if (yeni < 0) return;
  if (filtreli < 0) { filtreli = yeni; return; }

  if (fabs(yeni - filtreli) > SPIKE_LIMIT) {
    spikeSayac++;
    if (spikeSayac < SPIKE_SABIR) return;  
    filtreli = yeni;                       
    spikeSayac = 0;
    return;
  }
  spikeSayac = 0;
  filtreli += EMA_ALFA * (yeni - filtreli);
}


void mesajGoster(const __FlashStringHelper* s1, const __FlashStringHelper* s2, uint16_t ms) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 22);
  display.println(s1);
  display.setCursor(0, 36);
  display.println(s2);
  display.display();
  delay(ms);
}

void barCiz(int yuzde) {
  int w = map(yuzde, 0, 100, 0, 124);
  display.drawRect(0, 50, 128, 12, SSD1306_WHITE);
  display.fillRect(2, 52, w, 8, SSD1306_WHITE);
}


bool kalibrasyonOlc(float *sonuc, float *sapma) {
  float d[KAL_ORNEK];
  uint8_t n = 0;

  for (uint8_t i = 0; i < KAL_ORNEK; i++) {
    
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 20); 
    display.println(F("Olculuyor..."));
    display.drawRect(0, 36, 128, 10, SSD1306_WHITE);
    display.fillRect(2, 38, map(i, 0, KAL_ORNEK - 1, 0, 124), 6, SSD1306_WHITE);
    display.display();

    float m = mesafeOlcHam();
    if (m > 0) d[n++] = m;
    delay(PING_ARALIK);
  }

  if (n < KAL_ORNEK / 2) return false;     
  siralaKucuktenBuyuge(d, n);
  float medyan = d[n / 2];

  float s = 0;
  for (uint8_t i = 0; i < n; i++) s += fabs(d[i] - medyan);
  *sapma  = s / n;
  *sonuc  = medyan;
  return true;
}

void kalibrasyonYap(bool minMi) {
  float olcum, sapma;

  if (!kalibrasyonOlc(&olcum, &sapma)) {
    mesajGoster(F("OLCUM HATASI"), F("Kayit yapilmadi"), 1500);
    return;
  }

  if (minMi) minMesafe = olcum; else maxMesafe = olcum;
  eepromKaydet();

 
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print(minMi ? F("MIN kaydedildi") : F("MAX kaydedildi"));
  display.setCursor(0, 14);
  display.print(F("Deger : ")); display.print(olcum, 1); display.print(F(" cm"));
  display.setCursor(0, 26);
  display.print(F("Sapma : ")); display.print(sapma, 2); display.print(F(" cm"));

  display.setCursor(0, 40);
  if (sapma > KAL_MAX_SAPMA)
    display.print(F("! Kararsiz olcum"));
  else if (fabs(minMesafe - maxMesafe) < MIN_ARALIK)
    display.print(F("! Aralik cok dar"));
  else
    display.print(F("Kalite: IYI"));

 
  float aralik = fabs(minMesafe - maxMesafe);
  display.setCursor(0, 54);
  display.print(F("Aralik ")); display.print(aralik, 1);
  display.print(F("cm  1cm=%")); display.print(aralik > 0.5 ? 100.0 / aralik : 0, 1);

  display.display();
  delay(3000);


  pSayi = 0; pIdx = 0; filtreli = -1.0; gosterilenYuzde = -1; spikeSayac = 0;
}


void setup() {
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(BTN_MIN, INPUT_PULLUP);
  pinMode(BTN_MAX, INPUT_PULLUP);

  Wire.begin();
  Wire.setClock(400000);           
  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) for (;;);
  display.setTextColor(SSD1306_WHITE);

  eepromYukle();

 
  if (digitalRead(BTN_MIN) == LOW && digitalRead(BTN_MAX) == LOW) {
    minMesafe = VARSAYILAN_MIN;  maxMesafe = VARSAYILAN_MAX;
    eepromKaydet();
    mesajGoster(F("FABRIKA AYARI"), F("Kalibrasyon silindi"), 1500);
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);  
  display.println(F("Sivi Seviye Olcer"));
  display.setCursor(0, 18); 
  display.print(F("MIN: ")); 
  display.print(minMesafe, 1); 
  display.println(F(" cm"));
  display.setCursor(0, 30); 
  display.print(F("MAX: ")); 
  display.print(maxMesafe, 1); 
  display.println(F(" cm"));
  display.setCursor(0, 48); 
  display.print(F("Aralik: "));
  display.print(fabs(minMesafe - maxMesafe), 1); 
  display.print(F(" cm"));
  display.display();
  delay(2000);

  
  for (uint8_t i = 0; i < PENCERE; i++) {
    float m = mesafeOlcHam();
    if (m > 0) pencereEkle(m);
    delay(PING_ARALIK);
  }
  filtreli = budanmisOrtalama();
}


void loop() {
  
  if (millis() - sonBasma > DEBOUNCE) {
    if (digitalRead(BTN_MIN) == LOW)      { kalibrasyonYap(true);  sonBasma = millis(); }
    else if (digitalRead(BTN_MAX) == LOW) { kalibrasyonYap(false); sonBasma = millis(); }
  }

  
  if (millis() - sonPing >= PING_ARALIK) {
    sonPing = millis();
    float m = mesafeOlcHam();
    if (m > 0) { pencereEkle(m); hataSayac = 0; }
    else if (hataSayac < 255) hataSayac++;
    filtreGuncelle(budanmisOrtalama());
  }

  
  if (millis() - sonEkran < 200) return;
  sonEkran = millis();

  float yayilim = pencereYayilim();

  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print(F("D:"));
  if (filtreli < 0) display.print(F("---"));
  else { display.print(filtreli, 1); display.print(F("cm")); }

  
  display.setCursor(72, 0);
  if (hataSayac > 3)          display.print(F("[HATA]"));
  else if (yayilim < 0.6)     display.print(F("[SABIT]"));
  else if (yayilim < 2.0)     display.print(F("[~]"));
  else                        display.print(F("[OYNAK]"));

  if (hataSayac > 5 || filtreli < 0) {
    display.setTextSize(2);
    display.setCursor(0, 26);
    display.print(F("SENSOR?"));
  }
  else if (fabs(minMesafe - maxMesafe) < MIN_ARALIK) {
    display.setTextSize(1);
    display.setCursor(0, 26); display.print(F("Kalibrasyon gerekli"));
    display.setCursor(0, 38); display.print(F("veya aralik cok dar"));
  }
  else {
    float yuzdeF = (minMesafe - filtreli) * 100.0 / (minMesafe - maxMesafe);
    int yeni = constrain((int)(yuzdeF + 0.5), 0, 100);

    
    if (gosterilenYuzde < 0 ||
        abs(yeni - gosterilenYuzde) >= (int)YUZDE_OLU_BANT ||
        yeni == 0 || yeni == 100) {
      gosterilenYuzde = yeni;
    }

    display.setTextSize(3);
    display.setCursor(0, 20);
    display.print(gosterilenYuzde);
    display.print(F("%"));
    barCiz(gosterilenYuzde);
  }

  display.display();
}