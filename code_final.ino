#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

// ===== PIN DEFINITIONS =====
#define PIR_PIN      13
#define DHT_PIN      14
#define LDR_PIN      34
#define BUZZER_PIN   5
#define RELAY_PIN    12
#define BTN1_PIN     4
#define BTN2_PIN     18
#define LED_PRESENCE 26
#define LED_ALERTE   27

// ===== SENSORS =====
#define DHTTYPE DHT11
DHT dht(DHT_PIN, DHTTYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ===== SEUILS =====
const float SEUIL_CHAUD   = 26.0;
const float SEUIL_FROID   = 24.0;
const float SEUIL_FEU     = 50.0;
const int   SEUIL_LUX     = 35;

// ===== DELAIS =====
const unsigned long DELAI_DEROG   = 600000;  // 10 min dérogation
const unsigned long DELAI_ABSENCE = 600000;  // 10 min absence

// ===== VARIABLES =====
float temp     = 25.6; // Température initiale haute pour tester l'alarme
float humidite = 50.0;
int   luxPct   = 50;

bool presence    = false;
bool relaisActif = false;
bool alarme      = false;
bool overrideON  = false;
bool overrideOFF = false;

unsigned long lastPresenceTime = 0;
unsigned long timerOverride    = 0;
unsigned long prevSensors      = 0;
unsigned long prevLCD          = 0;
unsigned long prevSerial       = 0;
unsigned long prevBlink        = 0;

int pageLCD = 0;
bool blinkState = false;

const long intervalSensors = 2000;
const long intervalLCD     = 5000;
const long intervalSerial  = 10000;

// ===== SETUP =====
void setup() {
  Serial.begin(115200);

  pinMode(PIR_PIN,      INPUT);
  pinMode(RELAY_PIN,    OUTPUT);
  pinMode(BUZZER_PIN,   OUTPUT);
  pinMode(LED_PRESENCE, OUTPUT);
  pinMode(LED_ALERTE,   OUTPUT);
  pinMode(BTN1_PIN,     INPUT_PULLUP);
  pinMode(BTN2_PIN,     INPUT_PULLUP);

  // Initialisation à l'état BAS (tout éteint)
  digitalWrite(RELAY_PIN,    LOW);
  digitalWrite(BUZZER_PIN,   LOW); 
  digitalWrite(LED_ALERTE,   LOW);
  digitalWrite(LED_PRESENCE, LOW);

  dht.begin();
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0); lcd.print("Gestion ");
  lcd.setCursor(0, 1); lcd.print("Classe");
  delay(2500);
  lcd.clear();

  Serial.println("=== SYSTEME DEMARRE ===");
}

// ===== LECTURE CAPTEURS =====
void lireCapteurs(unsigned long now) {
  if (now - prevSensors >= intervalSensors) {
    prevSensors = now;
    
    // Note : si tu veux tester l'alarme, commente ces deux lignes pour garder temp = 50.6
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    
    if (!isnan(t)) temp     = t;
    if (!isnan(h)) humidite = h;
    
    int rawL = analogRead(LDR_PIN);
    luxPct   = map(rawL, 0, 4095, 0, 100);
  }
}

// ===== PIR =====
void lirePIR(unsigned long now) {
  if (digitalRead(PIR_PIN) == HIGH) {
    if (!presence) {
      presence = true;
      Serial.println("-> Presence detectee");
    }
    lastPresenceTime = now;
  }
  else if (presence && (now - lastPresenceTime > DELAI_ABSENCE)) {
    presence = false;
    Serial.println("-> Absence 10 min - Mode Nuit active");
  }
}

// ===== BOUTONS =====
void lireBoutons(unsigned long now) {
  if (digitalRead(BTN1_PIN) == LOW) {
    overrideON  = true;
    overrideOFF = false;
    timerOverride = now;
    Serial.println("-> FORCE ON active (10 min)");
  }
  if (digitalRead(BTN2_PIN) == LOW) {
    overrideOFF = true;
    overrideON  = false;
    timerOverride = now;
    Serial.println("-> FORCE OFF active (10 min)");
  }
  if ((overrideON || overrideOFF) && (now - timerOverride >= DELAI_DEROG)) {
    overrideON  = false;
    overrideOFF = false;
    Serial.println("-> Fin derogation - Mode automatique");
  }
}

// ===== ALARME =====
void gererAlarme() {
  bool ancienneAlarme = alarme;
  alarme = (temp >= SEUIL_FEU);
  
  if (alarme && !ancienneAlarme) {
    Serial.println("!!! ALARME INCENDIE - TEMPERATURE CRITIQUE !!!");
  }
  
  if (!alarme && ancienneAlarme) {
    digitalWrite(BUZZER_PIN, LOW); // Coupe proprement le buzzer
    digitalWrite(LED_ALERTE, LOW); // Coupe proprement la LED
    blinkState = false;
    Serial.println("-> Alarme terminee - Buzzer OFF");
  }
}

// ===== DECISION RELAIS =====
bool decisionRelais() {
  if (alarme)      return false;
  if (overrideON)  return true;
  if (overrideOFF) return false;
  if (!presence)   return false;
  if (luxPct < SEUIL_LUX)   return true;
  if (temp >= SEUIL_CHAUD)  return true;
  if (temp <= SEUIL_FROID)  return false;
  return relaisActif;
}

// ===== LEDs + BUZZER =====
void gererLEDs_Buzzer(unsigned long now) {
  if (alarme) {
    // Alarme active : Clignotement toutes les 250ms
    if (now - prevBlink >= 250) {
      prevBlink  = now;
      blinkState = !blinkState;
      
      // 1. Fait clignoter la LED d'alerte
      digitalWrite(LED_ALERTE, blinkState); 

      // 2. Fait biper le buzzer (Mode Actif)
      digitalWrite(BUZZER_PIN, blinkState);
    }
  } else {
    // Tout s'éteint si pas d'alarme
    digitalWrite(BUZZER_PIN, LOW);
    digitalWrite(LED_ALERTE,  LOW);
    digitalWrite(LED_PRESENCE, presence ? HIGH : LOW);
  }
}

// ===== LCD =====
void afficherLCD(unsigned long now) {
  if (now - prevLCD >= intervalLCD) {
    prevLCD = now;

    pageLCD = (pageLCD + 1) % 3;
    lcd.clear();

    if (alarme) {
      lcd.setCursor(0, 0); lcd.print("!! ALERTE FEU !!");
      lcd.setCursor(0, 1);
      lcd.print("T:"); lcd.print(temp, 1); lcd.print("C EVACUER");
      return;
    }

    if (pageLCD == 0) {
      lcd.setCursor(0, 0);
      lcd.print("T:"); lcd.print(temp, 1);
      lcd.print("C H:"); lcd.print(humidite, 0); lcd.print("%");
      lcd.setCursor(0, 1);
      lcd.print("Lux:"); lcd.print(luxPct); lcd.print("% ");
      lcd.print(presence ? "PRES" : "VIDE");

    } else if (pageLCD == 1) {
      lcd.setCursor(0, 0);
      if (overrideON) {
        lcd.print("Relais:ON  MANU ");
      } else if (overrideOFF) {
        lcd.print("Relais:OFF MANU ");
      } else {
        lcd.print("Relais:");
        lcd.print(relaisActif ? "ON      " : "OFF     ");
      }
      lcd.setCursor(0, 1);
      lcd.print("Presence:");
      lcd.print(presence ? "OUI   " : "NON   ");

    } else if (pageLCD == 2) {
      lcd.setCursor(0, 0);
      lcd.print("  MODE  ");
      lcd.setCursor(0, 1);
      if (overrideON) {
        lcd.print(" MAN ON");
      } else if (overrideOFF) {
        lcd.print(" MAN OFF");
      } else {
        lcd.print("  AUTO");
      }
    }
  }
}

// ===== SERIAL =====
void afficherSerial(unsigned long now) {
  if (now - prevSerial >= intervalSerial) {
    prevSerial = now;
    Serial.println("======= RAPPORT SYSTEME =======");
    Serial.print("Presence   : "); Serial.println(presence ? "OUI" : "NON");
    Serial.print("Temperature: "); Serial.print(temp, 1); Serial.println(" C");
    Serial.print("Humidite   : "); Serial.print(humidite, 0); Serial.println(" %");
    Serial.print("Luminosite : "); Serial.print(luxPct); Serial.println(" %");
    Serial.print("Relais     : "); Serial.println(relaisActif ? "ON" : "OFF");
    Serial.print("Override   : ");
    if      (overrideON)  Serial.println("FORCE ON");
    else if (overrideOFF) Serial.println("FORCE OFF");
    else                  Serial.println("AUTO");
    Serial.print("Alarme     : "); Serial.println(alarme ? "ACTIVE!!!" : "Normale");
    Serial.println("==============================");
  }
}

// ===== LOOP =====
void loop() {
  unsigned long now = millis();

  lireCapteurs(now);
  lirePIR(now);
  lireBoutons(now);
  gererAlarme();

  relaisActif = decisionRelais();
  digitalWrite(RELAY_PIN, alarme ? LOW : (relaisActif ? HIGH : LOW));

  gererLEDs_Buzzer(now);
  afficherLCD(now);
  afficherSerial(now);
}
