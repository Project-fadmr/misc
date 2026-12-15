// SAMD21 side of the link test: releases the NINA from reset and copies its UART to USB.
void setup() {
  Serial.begin(115200);
  pinMode(NINA_GPIO0, OUTPUT);
  pinMode(NINA_RESETN, OUTPUT);
  digitalWrite(NINA_GPIO0, HIGH);   // normal boot, not download mode
  digitalWrite(NINA_RESETN, HIGH);  // active-high on this board
  delay(100);
  digitalWrite(NINA_RESETN, LOW);
  Serial1.begin(460800);
}

void loop() {
  while (Serial1.available()) Serial.write(Serial1.read());
}
