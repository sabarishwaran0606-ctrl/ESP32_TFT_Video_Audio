// Sound output for the MAX98357A amplifier (I2S).
// Works with "esp32 by Espressif Systems" 2.0.x and 3.x.
#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/stream_buffer.h>

#if ESP_ARDUINO_VERSION_MAJOR >= 3
#include <driver/i2s_std.h>
static i2s_chan_handle_t i2sOut = nullptr;
#else
#include <driver/i2s.h>
#endif

const uint32_t SOUND_RATE = 32000;              // must match RATE in webpage.h
const size_t BYTES_PER_MS = SOUND_RATE * 2 / 1000;
const size_t SOUND_BUFFER = 750 * BYTES_PER_MS; // 0.75 seconds
const size_t SOUND_START  = 300 * BYTES_PER_MS; // collect this much, then play
const size_t SOUND_TOO_MUCH = 600 * BYTES_PER_MS;

static StreamBufferHandle_t soundBuffer = nullptr;
static bool soundReady = false;

static bool i2sBegin(int bclk, int lrc, int din) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan.dma_desc_num = 6;
  chan.dma_frame_num = 256;
  chan.auto_clear = true;
  if (i2s_new_channel(&chan, &i2sOut, nullptr) != ESP_OK) return false;
  i2s_std_config_t cfg = {};
  cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SOUND_RATE);
  cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  cfg.gpio_cfg.bclk = (gpio_num_t)bclk;
  cfg.gpio_cfg.ws   = (gpio_num_t)lrc;
  cfg.gpio_cfg.dout = (gpio_num_t)din;
  cfg.gpio_cfg.din  = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(i2sOut, &cfg) != ESP_OK) return false;
  return i2s_channel_enable(i2sOut) == ESP_OK;
#else
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = SOUND_RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 6;
  cfg.dma_buf_len = 256;
  cfg.tx_desc_auto_clear = true;
  if (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) != ESP_OK) return false;
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = bclk;
  pins.ws_io_num = lrc;
  pins.data_out_num = din;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  return i2s_set_pin(I2S_NUM_0, &pins) == ESP_OK;
#endif
}

static void i2sSend(const int16_t* data, size_t bytes) {
  size_t written = 0;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  i2s_channel_write(i2sOut, data, bytes, &written, portMAX_DELAY);
#else
  i2s_write(I2S_NUM_0, data, bytes, &written, portMAX_DELAY);
#endif
}

// Runs by itself, so drawing the picture does not interrupt the sound
static void soundTask(void*) {
  static int16_t mono[128];
  static int16_t stereo[256];
  bool playing = false;
  while (true) {
    size_t ready = xStreamBufferBytesAvailable(soundBuffer);
    if (!playing && ready >= SOUND_START) playing = true;

    // Too far behind the picture: skip forward
    while (playing && ready > SOUND_TOO_MUCH) {
      size_t n = xStreamBufferReceive(soundBuffer, mono, sizeof(mono), 0);
      if (!n) break;
      ready -= n;
      if (ready <= SOUND_START) break;
    }

    size_t n = 0;
    if (playing) n = xStreamBufferReceive(soundBuffer, mono, sizeof(mono), 0) / 2;
    if (playing && n == 0) playing = false;
    for (size_t i = 0; i < 128; i++) {
      int16_t s = i < n ? mono[i] : 0;
      stereo[i * 2] = s;      // same sound on left and right
      stereo[i * 2 + 1] = s;
    }
    i2sSend(stereo, sizeof(stereo));
  }
}

static bool soundBegin(int bclk, int lrc, int din) {
  soundBuffer = xStreamBufferCreate(SOUND_BUFFER, 1);
  if (!soundBuffer || !i2sBegin(bclk, lrc, din)) return false;
  soundReady = xTaskCreatePinnedToCore(soundTask, "sound", 4096, nullptr, 5, nullptr, 1) == pdPASS;
  return soundReady;
}

// Adds 16-bit mono samples. Extra sound is dropped if the buffer is full.
static void soundAdd(const uint8_t* data, size_t bytes) {
  if (!soundReady) return;
  size_t space = xStreamBufferSpacesAvailable(soundBuffer) & ~(size_t)1;
  if (bytes > space) bytes = space;
  if (bytes) xStreamBufferSend(soundBuffer, data, bytes, 0);
}

// Two short tones, to test the amplifier and speaker
static void soundTest() {
  int16_t part[64];
  const int total = SOUND_RATE * 6 / 10;
  float phase = 0;
  for (int i = 0; i < total; i += 64) {
    for (int k = 0; k < 64; k++) {
      int pos = i + k;
      float edge = min(1.0f, min(pos, total - pos) / 600.0f);
      if (edge < 0) edge = 0;
      part[k] = (int16_t)(6000 * edge * sinf(phase));
      phase += 2 * PI * (pos < total / 2 ? 660 : 880) / SOUND_RATE;
      if (phase > 2 * PI) phase -= 2 * PI;
    }
    soundAdd((uint8_t*)part, sizeof(part));
  }
}
