#pragma once

#include <Arduino.h>
#include <esp_heap_caps.h>

// Raccoglie in PSRAM il corpo di una risposta HTTP (HTTPClient::writeToStream). Oltre
// `maxSize` byte si ferma e segna `overflow`. Il contenuto e' sempre terminato da uno zero.
class PsramSink : public Stream {
 public:
  explicit PsramSink(size_t maxSize = 256 * 1024) : maxSize(maxSize) {}
  ~PsramSink() { heap_caps_free(buf); }
  PsramSink(const PsramSink&) = delete;
  PsramSink& operator=(const PsramSink&) = delete;

  char* buf = nullptr;
  size_t len = 0;
  bool overflow = false;

  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* data, size_t n) override {
    if (len + n + 1 > cap) {
      size_t newCap = max(cap * 2, len + n + 1 + 4096);
      char* nb = newCap > maxSize
                     ? nullptr
                     : (char*)heap_caps_realloc(buf, newCap, MALLOC_CAP_SPIRAM);
      if (!nb) {
        overflow = true;
        return 0;
      }
      buf = nb;
      cap = newCap;
    }
    memcpy(buf + len, data, n);
    len += n;
    buf[len] = 0;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }

 private:
  size_t maxSize;
  size_t cap = 0;
};
