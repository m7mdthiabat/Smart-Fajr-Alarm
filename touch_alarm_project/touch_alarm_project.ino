#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Servo.h>
#include <ThreeWire.h>  
#include <RtcDS1302.h>
#include <math.h>
#include <avr/sleep.h>
#include <avr/wdt.h>

LiquidCrystal_I2C lcd(0x27, 16, 2); // تأكد من العنوان (0x27 أو 0x3F)

ThreeWire myWire(7, 6, 8); // (DAT=7, CLK=6, RST=8)
RtcDS1302<ThreeWire> Rtc(myWire);
Servo myServo;

const int buttonPin = 2; 
const int buzzerPin = 3; // بن البزر على D3
const int servoPin  = 9;

// إحداثيات مدينة الرمثا - الأردن
const double LATITUDE = 32.5592;
const double LONGITUDE = 36.0069;
const double TIMEZONE = 3.0; 

// متغيرات السليب مود وإدارة الشاشة
volatile bool wakeByButton = false;
unsigned long screenWakeTimer = 0;
bool isScreenOn = true;
int lastTriggeredDay = -1; // لمنع تكرار المنبه في نفس اليوم

void wakeUpISR() {
  wakeByButton = true;
}

ISR(WDT_vect) {
  // مقاطعة مؤقت الحراسة لإيقاظ المعالج كل 8 ثوانٍ
}

void goToSleep8Sec() {
  // تفعيل المقاطعة على بن D2 للاستيقاظ الفوري عند الضغط
  attachInterrupt(digitalPinToInterrupt(buttonPin), wakeUpISR, LOW);

  // ضبط مؤقت الحراسة (Watchdog) على 8 ثوانٍ
  MCUSR &= ~(1 << WDRF);
  WDTCSR |= (1 << WDCE) | (1 << WDE);
  WDTCSR = (1 << WDIE) | (1 << WDP3) | (1 << WDP0);

  set_sleep_mode(SLEEP_MODE_PWR_DOWN);
  sleep_enable();
  sleep_mode(); // دخول المعالج في وضع النوم العميق

  // --- نقطة الاستيقاظ ---
  sleep_disable();
  wdt_disable();
  detachInterrupt(digitalPinToInterrupt(buttonPin));
}

void calculateFajr(int year, int month, int day, int &fHour, int &fMin) {
  int N1 = floor(275 * month / 9);
  int N2 = floor((month + 9) / 12);
  int N3 = (1 + floor((year - 4 * floor(year / 4) + 2) / 3));
  int N = N1 - (N2 * N3) + day - 30;

  double deg2rad = PI / 180.0;
  double rad2deg = 180.0 / PI;

  double g = (357.529 + 0.98560028 * N) * deg2rad;
  double q = 280.459 + 0.98564736 * N;
  double L = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * deg2rad;
  double e = (23.439 - 0.00000036 * N) * deg2rad;
  double decl = asin(sin(e) * sin(L));

  double RA = atan2(cos(e) * sin(L), cos(L)) * rad2deg / 15.0;
  while (RA < 0) RA += 24;
  while (RA >= 24) RA -= 24;
  double EqT = (q / 15.0) - RA;
  if (EqT > 12) EqT -= 24;
  if (EqT < -12) EqT += 24;

  double fajrAngle = -18.0 * deg2rad;
  double cosH = (sin(fajrAngle) - sin(LATITUDE * deg2rad) * sin(decl)) / (cos(LATITUDE * deg2rad) * cos(decl));

  double H = acos(cosH) * rad2deg / 15.0;
  double solarNoon = 12.0 + TIMEZONE - (LONGITUDE / 15.0) - EqT;
  double fajrTime = solarNoon - H;

  fHour = (int)fajrTime;
  fMin = (int)round((fajrTime - fHour) * 60.0);
  if (fMin >= 60) {
    fMin -= 60;
    fHour += 1;
  }
}

// دالة موحدة لتشغيل المنبه (تُستدعى تلقائياً عند الفجر أو يدوياً عند العرض)
void triggerAlarm() {
  // إيقاظ الشاشة وتوصيل السيرفو لحظة التنبيه فقط
  lcd.backlight();
  isScreenOn = true;
  myServo.attach(servoPin);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WAKE UP! FAJR!");
  lcd.setCursor(0, 1);
  lcd.print("Press to Stop...");

  unsigned long startTime = millis();
  
  while (millis() - startTime < 60000) {
    myServo.write(17);
    tone(buzzerPin, 3500);
    delay(250);
    
    myServo.write(25);
    delay(250);
    
    myServo.write(12);
    noTone(buzzerPin);
    delay(250);

    // كبسة عادية لإيقاف المنبه
    if (digitalRead(buttonPin) == LOW) {
      break; 
    }
  }

  noTone(buzzerPin);
  myServo.write(90);
  delay(350);         // مهلة ليعود السيرفو لوضع 90 قبل فصله
  myServo.detach();   // فصل السيرفو لتوفير الطاقة

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Alarm Stopped!");
  delay(2000);
  lcd.clear();

  // إعادة ضبط مؤقت إبقاء الشاشة مضيئة 15 ثانية
  screenWakeTimer = millis();
  isScreenOn = true;
}

void setup () {
  Serial.begin(9600);
  
  myServo.attach(servoPin);
  myServo.write(90); 
  delay(400);
  myServo.detach(); // فصل السيرفو بعد تثبيت زاوية البداية
  
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(buzzerPin, OUTPUT);
  noTone(buzzerPin);

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Fajr Auto-Sync");

  Rtc.Begin();

//  RtcDateTime now = RtcDateTime(__DATE__, __TIME__);
//  Rtc.SetDateTime(now);

  if (!Rtc.GetIsRunning()) {
    Rtc.SetIsRunning(true);
  }
  
  delay(2000);
  lcd.clear();

  screenWakeTimer = millis();
  isScreenOn = true;
}

void loop () {
  // إذا استيقظ الجهاز بضغطة زر والشاشة كانت مطفية -> أضئ الشاشة فقط
  if (wakeByButton) {
    wakeByButton = false;
    lcd.backlight();
    isScreenOn = true;
    screenWakeTimer = millis();
    // انتظار رفع الإصبع عن الزر حتى لا يدخل في Demo Mode بالخطأ
    while (digitalRead(buttonPin) == LOW) {
      delay(20);
    }
  }

  RtcDateTime now = Rtc.GetDateTime();

  int year = now.Year();
  int month = now.Month();
  int day = now.Day();
  int hour = now.Hour();
  int minute = now.Minute();
  int second = now.Second();

  int targetFajrHour, targetFajrMinute;
  calculateFajr(year, month, day, targetFajrHour, targetFajrMinute);

  if (isScreenOn) {
    lcd.setCursor(0, 0);
    lcd.print("Time: ");
    if(hour < 10) lcd.print("0");
    lcd.print(hour);
    lcd.print(":");
    if(minute < 10) lcd.print("0");
    lcd.print(minute);
    lcd.print(":");
    if(second < 10) lcd.print("0");
    lcd.print(second);

    lcd.setCursor(0, 1);
    lcd.print("Fajr: ");
    if(targetFajrHour < 10) lcd.print("0");
    lcd.print(targetFajrHour);
    lcd.print(":");
    if(targetFajrMinute < 10) lcd.print("0");
    lcd.print(targetFajrMinute);
    lcd.print(" (Auto)");
  }

  // 1. التشغيل التلقائي عند موعد الفجر (ضمن الدقيقة كاملة لضمان عدم تفويتها أثناء النوم)
  if (hour == targetFajrHour && minute == targetFajrMinute && lastTriggeredDay != day) {
    lastTriggeredDay = day;
    triggerAlarm();
  }

  // 2. التشغيل اليدوي للعرض (اضغط الزر باستمرار لمدة ثانيتين والشاشة مضيئة)
  if (isScreenOn && digitalRead(buttonPin) == LOW) {
    unsigned long pressStart = millis();
    while (digitalRead(buttonPin) == LOW) {
      if (millis() - pressStart >= 2000) {
        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("DEMO MODE...");
        delay(800);
        triggerAlarm();
        break;
      }
    }
    screenWakeTimer = millis(); // تمديد إضاءة الشاشة بعد أي ضغطة
  }

  // 3. إطفاء إضاءة الشاشة بعد 15 ثانية من عدم الاستخدام والدخول في السليب مود
  if (isScreenOn && (millis() - screenWakeTimer >= 15000)) {
    lcd.noBacklight();
    isScreenOn = false;
  }

  if (!isScreenOn) {
    goToSleep8Sec();
  } else {
    delay(100);
  }
}