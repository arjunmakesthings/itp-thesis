/*
pad testing sketch. 
*/

const unsigned long max_on_ms = 10000;
int active = 0;                 // 0 = none on
unsigned long on_since = 0;

void electrode(int pin, bool on) { digitalWrite(pin, on ? 0 : 1); }

void all_off() {
  for (int pin = 2; pin <= 10; pin++) electrode(pin, false);
  active = 0;
}

void setup() {
  for (int pin = 2; pin <= 10; pin++) { digitalWrite(pin, 1); pinMode(pin, 1); }
  Serial.begin(9600);
  Serial.println("pad tester ready. type 1-9 to turn a pad on, 0 for all off");
}

void loop() {
  if (Serial.available()) {
    char ch = Serial.read();
    if (ch == '0') { all_off(); Serial.println("all off"); }
    if (ch >= '1' && ch <= '9') {
      all_off();
      active = ch - '0';
      electrode(active + 1, true);
      on_since = millis();
      Serial.print("pad "); Serial.print(active);
      Serial.print(" on (d"); Serial.print(active + 1); Serial.println(")");
    }
  }
  if (active && millis() - on_since > max_on_ms) {
    all_off();
    Serial.println("timed out, all off");
  }
}