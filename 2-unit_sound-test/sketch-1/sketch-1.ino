/*
to flash on each board.
*/

int mic = A0; 
int speaker = 8; 

void setup() {
  Serial.begin(9600); 

  pinMode(A0, INPUT); 
  pinMode(8, OUTPUT); 
}

void loop() {
  listen(); 
}

void speak(){
  
}

void listen(){
  int val = analogRead(mic); 
  Serial.println(val); 
  delay(10); 
}
