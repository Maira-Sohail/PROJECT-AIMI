#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ESP32Servo.h>
#include <BluetoothSerial.h>


BluetoothSerial SerialBT;


#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

Servo head;
#define touch 4
#define servo 13

//oled pins(SSD1306) 
#define OLED_SDA   17  //SDA pin
#define OLED_CLK    5  //SCK pin
#define OLED_DC     18  //DC pin
#define OLED_CS     19  //CS pin
#define OLED_RESET  21  //RES pin

#define WAKE_PIN 27   
#define REMOTE_ANGRY_PIN 26


Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT,OLED_SDA, OLED_CLK, OLED_DC, OLED_RESET, OLED_CS);

unsigned long angryStartTime = 0;
const unsigned long ANGRY_DURATION = 6000UL;

bool isAngry = false;
bool lastAngryPinState = LOW;


//Timing Variables
unsigned long lastInteraction = 0;
unsigned long eatingStartTime = 0;
unsigned long discoStartTime = 0;

const unsigned long SLEEP_THRESHOLD = 10000UL; // sleep
const unsigned long DISCO_THRESHOLD = 6000UL; //  disco
const unsigned long HUNGRY_THRESHOLD = 5000UL; //  hungry


const unsigned long EATING_DURATION = 6000UL; // 6 seconds eating animation
const unsigned long DISCO_DURATION = 5000UL; //  5 seconds disco animation

unsigned long nowMillis = 0;

// Blinking variables
unsigned long lastBlink = 0;
const unsigned long BLINK_INTERVAL = 10000UL; // Blink every 10 seconds

// Animation timing variables
unsigned long lastAnimFrame = 0;
int animFrame = 0;

// Bluetooth feed flag
bool feedRequested = false;
bool isHungry = false;  // Track if currently hungry
bool isEating = false;  // Track if currently eating
bool isDisco = false;       // Track if disco is currently active
bool hasDiscoPlayed = false; // Prevent repeating disco immediately
bool hasBeenFedThisCycle = false;
bool remoteAngryLatched = false;
bool lastRemoteAngryState = LOW;

bool lastWakeState = LOW;
bool clapLatched = false;

//Emotion States
enum Emotion {  
  EMO_HAPPY,
  EMO_TOUCH, 
  EMO_ANGRY, 
  EMO_SLEEPY,
  EMO_EATING,
  EMO_BORED, 
  EMO_HUNGRY,
  EMO_ROTATION
};
Emotion currentEmotion = EMO_BORED; 
Emotion lastEmotion = EMO_BORED;

//ALL FUNCTIONS
void headTilt();
void updateCurrentEmotion();
void showTouchExpression();
void showAngryFace();
void showEatingFace();
void showSleepyFace();
void showBoredFace();
void showHungryFace();
void showDiscoFace();

void performBlink();
void drawSmoothSmile(int cx, int cy, int width);
void drawSmoothFrownDOWN(int cx, int cy, int width, int curve, int thickness);
void drawFilledHeart(int cx, int cy, int size);
void drawVerticalCurve(int cx, int cy, int height, int curve, int thickness);
void drawAngerSymbol(int cx, int cy, int size);
void draw_whiskers();



void setup() {

    showBoredFace();


  Serial.begin(115200);
  Serial.println("Emotional Pet Robot Starting...");

  //Configure button pins with internal pullup
  pinMode(touch, INPUT_PULLDOWN);
  pinMode(WAKE_PIN, INPUT_PULLDOWN);
  pinMode(REMOTE_ANGRY_PIN, INPUT_PULLDOWN);

  // Initialize SPI OLED display
  if(!display.begin(SSD1306_SWITCHCAPVCC)) 
  {
    Serial.println("SSD1306 SPI initialization failed!");
    for(;;);
  }
  
  Serial.println("Display initialized!");
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  
  lastInteraction = millis();
  lastBlink = millis();
  lastAnimFrame = millis();

  head.attach(servo);
  


  // Initialize Bluetooth
  SerialBT.begin("AiMi_Cat"); // Bluetooth device name
  Serial.println("================================");
  Serial.println("Bluetooth Started!");
  Serial.println("Device Name: AiMi_Cat");
  Serial.println("Waiting for connection...");
  Serial.println("================================");
}

void loop() 
{
  
  // Check for Bluetooth commands
  if (SerialBT.available()) 
  {
    String command = SerialBT.readStringUntil('\n');
    command.trim();
    
    if (command == "FEED") 
    {
      // Only feed if hungry
      if (isHungry) 
      {
        feedRequested = true;
        SerialBT.println("Feeding AiMi!");
        Serial.println("Feeding AiMi");
      } 
      
      else 
      {
        SerialBT.println("AiMi is not hungry yet!");
        Serial.println("Feed attempt when not hungry - ignored");
      }
    }
  }
  
  nowMillis = millis();

  //CLAP WAKE-UP DETECTION (EDGE TRIGGERED)
bool wakeNow = digitalRead(WAKE_PIN);
if (wakeNow == HIGH) {
  Serial.println("WAKE LINE HIGH");
}

// Rising edge = CLAP
if (wakeNow == HIGH && lastWakeState == LOW && currentEmotion == EMO_SLEEPY)
{
  Serial.println("CLAP DETECTED! WAKING UP...");

  // HARD RESET ALL STATES
  currentEmotion = EMO_BORED;
  animFrame = 0;

  isHungry = false;
  isEating = false;
  isDisco = false;
  isAngry = false;

  hasDiscoPlayed = false;
  hasBeenFedThisCycle = false;
  feedRequested = false;

  // FULL TIMER RESET
  lastInteraction = nowMillis;
  lastBlink = nowMillis;
  lastAnimFrame = nowMillis;

  head.write(45);  // reset head

  return;  // Skip rest of loop this cycle
}

lastWakeState = wakeNow;

  //ANGRY REMOTE TRIGGER (EDGE-DETECTED + SAFE)
bool angryNow = digitalRead(REMOTE_ANGRY_PIN);

// Rising edge detection (LOW → HIGH)
if (angryNow == HIGH && lastAngryPinState == LOW && !isAngry)
{
  Serial.println("REMOTE ANGRY TRIGGERED");

  isAngry = true;
  currentEmotion = EMO_ANGRY;
  angryStartTime = nowMillis;
  animFrame = 0;

  // HARD RESET all timers & states
  lastInteraction = nowMillis;
  feedRequested = false;
  isEating = false;
  isHungry = false;
  isDisco = false;
  hasDiscoPlayed = false;
  hasBeenFedThisCycle = false;

 
}

// Save state for next loop
lastAngryPinState = angryNow;

//ANGRY TIMEOUT 
if (isAngry && (nowMillis - angryStartTime >= ANGRY_DURATION))
{
  Serial.println("ANGRY finished. Returning to BORED.");

  isAngry = false;
  currentEmotion = EMO_BORED;
  animFrame = 0;

  // FULL TIMER RESET (prevents instant sleep/hungry/disco)
  lastInteraction = nowMillis;
  hasDiscoPlayed = false;
  hasBeenFedThisCycle = false;
}

  unsigned long timeSinceInteraction = nowMillis - lastInteraction;

  //Check Feed Request
  if (feedRequested && isHungry) 
  {
    currentEmotion = EMO_EATING;
    eatingStartTime = nowMillis;
    isEating = true;
    animFrame = 0;
    feedRequested = false;
    isHungry = false;  // No longer hungry after feeding
    hasBeenFedThisCycle = true; // Mark as fed this cycle
    Serial.println("Started eating...");
  }

  //Check if eating animation is done
  if (isEating && (nowMillis - eatingStartTime) >= EATING_DURATION) 
  {
    isEating = false;
    lastInteraction = nowMillis;  
    currentEmotion = EMO_BORED;
    Serial.println("Finished eating. Timers reset.");
  }


  //Button Input Priority (highest priority)
  bool touchNow = digitalRead(touch);

  if (touchNow == HIGH && !isHungry && !isEating) 
  {  // Can't touch when hungry or eating
    currentEmotion = EMO_TOUCH;
    lastInteraction = nowMillis;
    animFrame = 0;
   hasBeenFedThisCycle = false; // Reset fed flag on new interaction
    hasDiscoPlayed = false;   // Allow disco again after interaction

    // continuously tilt head while touch is active
    headTilt();
  } 
  else if (currentEmotion == EMO_TOUCH) 
  {
    currentEmotion = EMO_BORED; // instant exit
    animFrame = 0;
    head.write(45);            // RETURN SERVO TO ORIGINAL POSITION
  }

  //Timer-based Emotions (only if not eating or hungry)
  else if (!isEating && !isHungry && !isAngry)
  {
    // Recalculate time since interaction
    timeSinceInteraction = nowMillis - lastInteraction;
    

   //DISCO FINISH FIX
  if (isDisco && (nowMillis - discoStartTime) >= DISCO_DURATION)
  {
    Serial.println("DISCO finished. Timers reset.");

    isDisco = false;
    currentEmotion = EMO_BORED;
    animFrame = 0;

    lastInteraction = nowMillis;   //  HARD RESET TIMER
    hasBeenFedThisCycle = true;   //  Allow hungry cycle again
    hasDiscoPlayed = true;         //  Prevent instant re-disco

    return;  // prevents sleep check in same loop
  }



  
    // Normal emotion progression based on time
    if (currentEmotion != EMO_ROTATION) 
    {
      if (timeSinceInteraction > SLEEP_THRESHOLD && !isDisco)
      {
        if (currentEmotion != EMO_SLEEPY) 
        {
          currentEmotion = EMO_SLEEPY;
          animFrame = 0;
          hasBeenFedThisCycle = true;
          Serial.println("Going to SLEEP");
        }
      }
      else if (timeSinceInteraction > DISCO_THRESHOLD && !hasDiscoPlayed)
        {
          if (!isDisco)
          {
            currentEmotion = EMO_ROTATION;
            discoStartTime = nowMillis;
            animFrame = 0;
            isDisco = true;
            hasDiscoPlayed = true;
            Serial.println("Starting DISCO!");
          }
        }

      else if (timeSinceInteraction > HUNGRY_THRESHOLD && !hasBeenFedThisCycle)
      {
      if (currentEmotion != EMO_HUNGRY) 
        {
          currentEmotion = EMO_HUNGRY;
          isHungry = true;
          animFrame = 0;
          Serial.println("AiMi is hungry!");
        }
      }

      
    }
  }
  

  // Check for blinking every 10 seconds
  if ((nowMillis - lastBlink) > BLINK_INTERVAL && currentEmotion != EMO_SLEEPY && currentEmotion != EMO_EATING) 
  {
    performBlink();
    lastBlink = nowMillis;
  }

  // Update animation frame based on current emotion
  updateCurrentEmotion();
  
  // Very small delay to prevent CPU hogging
  delay(10);
}

void updateCurrentEmotion() {
  // Use non-blocking animation updates
  switch(currentEmotion) {
    case EMO_TOUCH:
      showTouchExpression();
      break;
    case EMO_ANGRY:
      showAngryFace();
      break;
    case EMO_EATING:
      showEatingFace();
      break;
    case EMO_SLEEPY:
      showSleepyFace();
      break;
    case EMO_BORED:
      showBoredFace();
      break;
    case EMO_HUNGRY:
      showHungryFace();
      break;
    case EMO_ROTATION:
      showDiscoFace();
      break;
    default:
      showBoredFace();
      break;
  }
}

void headTilt() {
    static unsigned long lastMove = 0;
    static bool direction = true; // true = 45, false = -45
    const unsigned long tiltInterval = 500;
    
    if (millis() - lastMove >= tiltInterval) {
        head.write(direction ? 45 : -45);
        direction = !direction;
        lastMove = millis();
    }
}

/* HELPER FUNCTIONS*/

void performBlink() {
  display.clearDisplay();
  display.drawLine(25, 29, 47, 29, SSD1306_WHITE);
  display.drawLine(81, 29, 103, 29, SSD1306_WHITE);
  display.drawLine(25, 30, 47, 30, SSD1306_WHITE);
  display.drawLine(81, 30, 103, 30, SSD1306_WHITE);
  
  if (currentEmotion == EMO_HAPPY || currentEmotion == EMO_BORED) {
    drawSmoothSmile(64, 48, 25);
    draw_whiskers();
  } else if (currentEmotion == EMO_TOUCH) {
    drawSmoothSmile(64, 48, 25);
    draw_whiskers();
    drawFilledHeart(105, 8, 6);
    drawFilledHeart(115, 17, 5);
  } else if (currentEmotion == EMO_ANGRY) {
    drawSmoothFrownDOWN(64, 51, 24, 1, 1);
    draw_whiskers();
    drawAngerSymbol(12, 9, 10);
  } else if (currentEmotion == EMO_SLEEPY) {
    drawSmoothSmile(64, 48, 25);
    draw_whiskers();
    display.setTextSize(1);
    display.setCursor(86, 6);
    display.print("Z z");
  } else if (currentEmotion == EMO_HUNGRY) {
    drawSmoothSmile(64, 48, 25);
    draw_whiskers();
  } else if (currentEmotion == EMO_EATING) {
    display.fillRect(60, 47, 6, 8, SSD1306_WHITE);
    draw_whiskers();
  }
  
  display.display();
  delay(100);
}

void drawSmoothFrownDOWN(int cx, int cy, int width, int curve, int thickness) {
  for (int x = -width/2; x <= width/2; x += 1) {
    int y = cy - (int)(curve * sin((x + width/2) * 3.14159 / width));
    for (int t = 0; t < thickness; t++) {
      display.drawPixel(cx + x, y - t, SSD1306_WHITE);
    }
  }
}

void drawFilledHeart(int cx, int cy, int size) {
  int s = size;
  display.fillCircle(cx - s/2, cy - s/2, s/2, SSD1306_WHITE);
  display.fillCircle(cx + s/2, cy - s/2, s/2, SSD1306_WHITE);
  display.fillRect(cx - s/2, cy - s/2, s, s/2, SSD1306_WHITE);
  for (int i = 0; i <= s; i++) {
    int width = s - i;
    display.drawLine(cx - width/2, cy + i/2, cx + width/2, cy + i/2, SSD1306_WHITE);
  }
}

void drawVerticalCurve(int cx, int cy, int height, int curve, int thickness) {
  for (int y = -height/2; y <= height/2; y += 1) {
    int x = cx - (int)(curve * sin((y + height/2) * 3.14159 / height));
    for (int t = 0; t < thickness; t++) {
      display.drawPixel(x - t, cy + y, SSD1306_WHITE);
    }
  }
}

void drawAngerSymbol(int cx, int cy, int size) {
  int curveAmount = size / 3;
  int thickness = 1;
  drawSmoothFrownDOWN(cx, cy , size, -curveAmount, thickness);
  drawSmoothFrownDOWN(cx, cy+12 , size, curveAmount, thickness);
  drawVerticalCurve(cx - 7, cy+5, size, -curveAmount, thickness);
  drawVerticalCurve(cx + size-2, cy+5, size, curveAmount, thickness);
}

void drawSmoothSmile(int cx, int cy, int width) {
  for (int x = -width/2; x <= width/2; x += 1) {
    int y;
    if (x < 0) {
      y = cy + (int)(6 * sin((x + width/2) * 3.14159 / (width/2)));
    } else {
      y = cy + (int)(6 * sin(x * 3.14159 / (width/2)));
    }
    display.drawPixel(cx + x, y, SSD1306_WHITE);
    display.drawPixel(cx + x, y + 1, SSD1306_WHITE);
  }
}

void draw_whiskers() {
  for (int x = 0; x <= 15; x++) {
    int y = 48 + (int)(2 * sin(x * 3.14159 / 30));
    display.drawPixel(37 - x, y, SSD1306_WHITE);
  }
  for (int x = 0; x <= 15; x++) {
    int y = 54 + (int)(2 * sin(x * 3.14159 / 30));
    display.drawPixel(37 - x, y, SSD1306_WHITE);
  }
  for (int x = 0; x <= 15; x++) {
    int y = 58 + (int)(3 * sin(x * 3.14159 / 30));
    display.drawPixel(37 - x, y, SSD1306_WHITE);
  }
  for (int x = 0; x <= 15; x++) {
    int y = 48 + (int)(2 * sin(x * 3.14159 / 30));
    display.drawPixel(91 + x, y, SSD1306_WHITE);
  }
  for (int x = 0; x <= 15; x++) {
    int y = 54 + (int)(2 * sin(x * 3.14159 / 30));
    display.drawPixel(91 + x, y, SSD1306_WHITE);
  }
  for (int x = 0; x <= 15; x++) {
    int y = 58 + (int)(3 * sin(x * 3.14159 / 30));
    display.drawPixel(91 + x, y, SSD1306_WHITE);
  }
}

/*EMOTION FACE FUNCTIONS */

// void showHappyFace() {
//   display.clearDisplay();
//   display.fillRoundRect(26, 15, 22, 25, 8, SSD1306_WHITE);
//   display.fillRoundRect(80, 15, 22, 25, 8, SSD1306_WHITE);
//   display.fillRoundRect(30, 20, 15, 18, 4, SSD1306_BLACK);
//   display.fillRoundRect(84, 20, 15, 18, 4, SSD1306_BLACK);
//   display.fillRoundRect(31, 20, 4, 4, 2, SSD1306_WHITE);
//   display.fillRoundRect(85, 20, 4, 4, 2, SSD1306_WHITE);
//   draw_whiskers();
//   drawSmoothSmile(64, 48, 25);
//   display.display();
// }

void showTouchExpression() {
  if (nowMillis - lastAnimFrame > 30) {
    static float pumpAmount = 0;
    static bool growing = true;
    
    if (growing) {
      pumpAmount += 0.3;
      if (pumpAmount >= 3.0) growing = false;
    } else {
      pumpAmount -= 0.3;
      if (pumpAmount <= 0) growing = true;
    }
    
    display.clearDisplay();
    
    int heart1Size = 6 + (int)(pumpAmount);
    int heart2Size = 5 + (int)(pumpAmount * 0.7);
    
    drawFilledHeart(105, 8, heart1Size);
    drawFilledHeart(115, 17, heart2Size);
    
    drawSmoothFrownDOWN(36, 27, 24, 7, 5);
    drawSmoothFrownDOWN(88, 27, 24, 7, 5);
    draw_whiskers();
    drawSmoothSmile(64, 48, 25);
    
    display.display();
    lastAnimFrame = nowMillis;
  }
}

void showAngryFace() {
  if (nowMillis - lastAnimFrame > 30) {
    static float pumpAmount = 0;
    static bool growing = true;
    
    if (growing) {
      pumpAmount += 0.3;
      if (pumpAmount >= 3.0) growing = false;
    } else {
      pumpAmount -= 0.3;
      if (pumpAmount <= 0) growing = true;
    }
    
    display.clearDisplay();
    
    int symbolSize = 10 + (int)(pumpAmount);
    drawAngerSymbol(12, 9, symbolSize);
    
    display.fillRoundRect(26, 15, 22, 25, 8, SSD1306_WHITE);
    display.fillRoundRect(80, 15, 22, 25, 8, SSD1306_WHITE);
    display.fillRoundRect(24, 20, 18, 8, 2, SSD1306_BLACK);
    display.fillRoundRect(78, 20, 18, 8, 2, SSD1306_BLACK);
    
    draw_whiskers();
    drawSmoothFrownDOWN(64, 51, 24, 1, 1);
    
    display.display();
    lastAnimFrame = nowMillis;
  }
}

void showSleepyFace() {
  display.clearDisplay();
  display.drawLine(26, 30, 48, 30, SSD1306_WHITE);
  display.drawLine(26, 31, 48, 30, SSD1306_WHITE);
  display.drawLine(80, 30, 100, 30, SSD1306_WHITE);
  display.drawLine(80, 31, 100, 30, SSD1306_WHITE);
  draw_whiskers();
  drawSmoothSmile(64, 48, 25);
  display.setTextSize(1);
  display.setCursor(86, 6);
  display.print("Z z");
  display.display();
}

void showEatingFace() {
  if (nowMillis - lastAnimFrame > 200) {
    display.clearDisplay();
    
    drawSmoothFrownDOWN(36, 27, 24, 7, 4);
    drawSmoothFrownDOWN(88, 27, 24, 7, 4);
    draw_whiskers();
    
    // Alternate between wide and narrow mouth
    if (animFrame % 2 == 0) {
      display.fillRect(56, 47, 16, 8, SSD1306_WHITE);
    } else {
      display.fillRect(60, 47, 6, 8, SSD1306_WHITE);
    }
    
    display.display();
    
    animFrame++;
    
    lastAnimFrame = nowMillis;
  }
}

void showBoredFace() {
  if (nowMillis - lastAnimFrame > 1000) {
    display.clearDisplay();
    
    display.fillRoundRect(26, 15, 22, 25, 8, SSD1306_WHITE);
    display.fillRoundRect(80, 15, 22, 25, 8, SSD1306_WHITE);
    
    int pupilOffset = 0;
    int sparkleOffset = 0;
    
    if (animFrame % 3 == 0) {
      pupilOffset = 2;
      sparkleOffset = 1;
    } else if (animFrame % 3 == 1) {
      pupilOffset = 0;
      sparkleOffset = -1;
    } else {
      pupilOffset = 6;
      sparkleOffset = 5;
    }
    
    display.fillRoundRect(28 + pupilOffset, 20, 15, 18, 4, SSD1306_BLACK);
    display.fillRoundRect(82 + pupilOffset, 20, 15, 18, 4, SSD1306_BLACK);
    display.fillRoundRect(29 + sparkleOffset, 20, 4, 4, 2, SSD1306_WHITE);
    display.fillRoundRect(83 + sparkleOffset, 20, 4, 4, 2, SSD1306_WHITE);

    draw_whiskers();
    drawSmoothSmile(64, 48, 25);
    display.display();
    
    animFrame++;
    if (animFrame >= 15) animFrame = 0;
    
    lastAnimFrame = nowMillis;
  }
}

void showHungryFace() {
  if (nowMillis - lastAnimFrame > 600) {
    display.clearDisplay();
    
    display.fillRoundRect(26, 15, 22, 25, 8, SSD1306_WHITE);
    display.fillRoundRect(80, 15, 22, 25, 8, SSD1306_WHITE);
    display.fillRoundRect(28, 18, 17, 20, 4, SSD1306_BLACK);
    display.fillRoundRect(82, 18, 17, 20, 4, SSD1306_BLACK);
    display.fillRoundRect(29, 19, 4, 4, 2, SSD1306_WHITE);
    display.fillRoundRect(83, 19, 4, 4, 2, SSD1306_WHITE);

    draw_whiskers();
    
    // Alternate between smile and tongue out
    if (animFrame % 2 == 0) {
      drawSmoothSmile(64, 48, 25);
    } else {
      drawSmoothSmile(64, 48, 25);
      display.fillRect(62, 50, 5, 5, SSD1306_WHITE);
      display.fillRect(63, 53, 4, 4, SSD1306_WHITE);
    }
    
    display.display();
    
    animFrame++;
    if (animFrame >= 16) animFrame = 0;
    
    lastAnimFrame = nowMillis;
  }
}

void showDiscoFace() {
  if (nowMillis - lastAnimFrame > 150) {
    display.clearDisplay();
    
    display.fillRoundRect(26, 15, 22, 25, 8, SSD1306_WHITE);
    display.fillRoundRect(80, 15, 22, 25, 8, SSD1306_WHITE);
    display.fillCircle(37, 28, 8, SSD1306_BLACK);
    display.fillCircle(91, 28, 8, SSD1306_BLACK);
    
    if (animFrame % 2 == 0) {
      display.drawLine(30, 24, 44, 24, SSD1306_WHITE);
      display.drawLine(30, 28, 44, 28, SSD1306_WHITE);
      display.drawLine(30, 32, 44, 32, SSD1306_WHITE);
      display.drawLine(84, 24, 98, 24, SSD1306_WHITE);
      display.drawLine(84, 28, 98, 28, SSD1306_WHITE);
      display.drawLine(84, 32, 98, 32, SSD1306_WHITE);
    } else {
      display.drawLine(33, 21, 33, 35, SSD1306_WHITE);
      display.drawLine(37, 21, 37, 35, SSD1306_WHITE);
      display.drawLine(41, 21, 41, 35, SSD1306_WHITE);
      display.drawLine(87, 21, 87, 35, SSD1306_WHITE);
      display.drawLine(91, 21, 91, 35, SSD1306_WHITE);
      display.drawLine(95, 21, 95, 35, SSD1306_WHITE);
    }
    
    for (int i = 0; i < 4; i++) {
      int leftX = 32 + random(0, 10);
      int leftY = 23 + random(0, 10);
      int rightX = 86 + random(0, 10);
      int rightY = 23 + random(0, 10);
      display.fillRect(leftX, leftY, 2, 2, SSD1306_WHITE);
      display.fillRect(rightX, rightY, 2, 2, SSD1306_WHITE);
    }

    draw_whiskers();
    drawSmoothSmile(64, 48, 25);
    
    display.display();
    
    animFrame++;
    if (animFrame >= 40) animFrame = 0;
    
    lastAnimFrame = nowMillis;
  }
}