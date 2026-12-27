VIDEO, LIVE CAMERA AND SCREEN SHARING ON ESP32 + 2.8 INCH TFT, WITH SOUND
=========================================================================

WHAT IT DOES
  - Plays a video file from a mobile or laptop
  - Shows the live camera of a mobile (Android) or laptop
  - Shows the laptop screen live
  - Plays the sound on a speaker through a MAX98357A amplifier

HOW IT WORKS
The ESP32 makes its own Wi-Fi network and a small web page. The browser
shrinks each picture, collects the sound and sends both to the ESP32.
The ESP32 draws the picture on the TFT (SPI) and plays the sound (I2S).

You do NOT need: extra Arduino libraries, Python, a router or internet.


WHAT YOU NEED
- ESP32 Dev Module (the normal ESP32, not S2, S3, C3 or C6)
- 2.8 inch SPI TFT, 320x240, ILI9341 (ST7789 also possible)
- MAX98357A I2S amplifier board
- Speaker, 4 or 8 ohm, about 3 W
- Jumper wires and a USB DATA cable
- Laptop with Arduino IDE


STEP 1: WIRING
Unplug USB before connecting or changing wires.

  TFT pin       ESP32 pin        (same as the earlier project)
  ---------     ---------
  VCC           3.3V  (check the voltage printed on your display)
  GND           GND
  CS            GPIO 15
  RESET         GPIO 4
  DC (or RS)    GPIO 2
  SDI (MOSI)    GPIO 23
  SCK           GPIO 18
  LED           3.3V
  SDO (MISO)    GPIO 19

  MAX98357A     ESP32 pin
  ---------     ---------
  VIN           5V (also marked VIN)
  GND           GND
  BCLK          GPIO 26
  LRC           GPIO 25
  DIN           GPIO 22
  GAIN          leave unconnected
  SD            leave unconnected

  Speaker: connect its two wires to + and - on the MAX98357A.

IMPORTANT
- Never connect a speaker wire to GND. Both speaker outputs are active,
  and grounding one can damage the amplifier.
- Do not connect the speaker directly to the ESP32.
- SD on the MAX98357A means "shutdown". It is not an SD card pin.


STEP 2: SET UP ARDUINO IDE
1. Open Tools > Board > Boards Manager.
2. Search "esp32" and install "esp32 by Espressif Systems".
3. Choose Tools > Board > esp32 > ESP32 Dev Module.
4. Plug in the ESP32 and choose its port in Tools > Port.


STEP 3: UPLOAD
1. Extract the zip file. Do not open the sketch from inside the zip.
2. Open ESP32_TFT_Video_Audio/ESP32_TFT_Video_Audio.ino
   Keep audio.h, font.h and webpage.h in the same folder.
3. Click Upload. If it stops at "Connecting....", hold the BOOT button.


STEP 4: CHECK PICTURE AND SOUND
After the upload you should get:
  a) four bars on the TFT: red, green, blue, white
  b) two short tones from the speaker
  c) the Wi-Fi name, password and address on the TFT
If something is missing, go to PROBLEMS before continuing.


STEP 5: OPEN THE PAGE
1. On the mobile or laptop, connect to this Wi-Fi:
      Name:      ESP32-TFT
      Password:  12345678
2. If it says "no internet", stay connected. Turn off mobile data.
3. Open Chrome and type the full address:  http://192.168.4.1
   Type http, not https.


STEP 6: PLAY A VIDEO
Tap "Choose a video" and pick a video stored on the device.
Works on Android, iPhone and laptop.


STEP 7: ALLOW CAMERA AND SCREEN SHARING (ONE TIME)
Browsers block the camera and screen on simple http pages. In Chrome on
Android or a laptop, you can allow it for this one address:
1. Open a new tab and go to:
      chrome://flags/#unsafely-treat-insecure-origin-as-secure
2. In the box, type:   http://192.168.4.1
3. Change Disabled to Enabled.
4. Tap Relaunch, then open http://192.168.4.1 again.
Do this on each device you use. Enter only this address, and set it back
to Disabled when you have finished with the project.


STEP 8: LIVE CAMERA (Android or laptop)
1. Tap "Start live camera" and allow the camera.
2. "Switch camera" changes between front and back.
3. For sound, tick "Send microphone sound". Keep the speaker away from
   the microphone, or it will whistle.
iPhone and iPad do not support this step. Use "Choose a video" there; it
also lets you record a new video.


STEP 9: SHARE THE LAPTOP SCREEN (laptop only)
1. Open the page in its own small window.
2. Click "Share laptop screen" and choose a tab, window or whole screen.
3. For sound, turn on the "share audio" option in that box. A Chrome tab
   works best. Whole-screen sound depends on your system, and a single
   window usually has no sound.
4. Keep the page window visible. Do not minimise it.
Protected videos such as Netflix appear black.
Mobile browsers cannot share their screen. To show a mobile screen, mirror
it to the laptop first (for example with scrcpy for Android), then share
the laptop screen.


SETTINGS ON THE PAGE
  Picture          Smooth = 160x120, Sharp = 320x240 but slower
  Speaker volume   Start low and raise it slowly
  Picture delay    Raise it if the picture comes before the sound,
                   lower it if the sound comes first
  Also play sound on this device
                   Plays the video on the mobile or laptop speaker too


PROBLEMS

No tones after the upload
  Check that VIN is on 5V, then BCLK 26, LRC 25, DIN 22 and GND. Check
  the speaker wires. Use "Sound test" on the page to try again.

Tones work, but the video has no sound
  Tap anywhere on the page once. Raise "Speaker volume" and check that
  the video player itself is not muted.

Sound breaks up
  Choose "Smooth", move closer to the ESP32 and disconnect other devices
  from the ESP32-TFT Wi-Fi.

Crackling, or the ESP32 restarts when the sound is loud
  The power is too weak. Lower the volume, use a better USB cable or
  port, or power VIN of the MAX98357A from a separate 5V supply with its
  GND connected to the ESP32 GND.

Completely dark screen
  Check VCC, GND and LED.

White screen, nothing drawn
  Check CS, RESET, DC, SDI and SCK. Unsoldered header pins are a common
  cause.

Wrong colours, upside down or mirrored
  Use "Swap red and blue", "Invert colours" or "Turn picture" on the page.

Noisy picture
  Use shorter wires. In the sketch, change SPI_SPEED to 10000000.

The display says ST7789 on the back
  In the sketch, change DISPLAY_IS_ILI9341 from 1 to 0.

"This browser is blocking the camera and screen"
  Repeat Step 7. The address must be exactly http://192.168.4.1

The page does not open
  Check that you are on the ESP32-TFT Wi-Fi and mobile data is off.


ASKING FOR HELP
  1. What the TFT shows, and whether you hear the two tones
  2. The text from Tools > Serial Monitor at 115200 baud
  3. A photo of the wiring
