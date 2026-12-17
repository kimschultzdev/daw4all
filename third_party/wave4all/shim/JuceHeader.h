/* wave4all: tiny stand-in for JUCE so Vital's sound engine builds without it.
 * Only what src/synthesis uses: leak-detector macros, denormal flush, Base64 for
 * samples stored in presets. Kim Schultz · @kimschultz.jpg · kimschultz.com.br -- GPL-3.0-or-later */
#pragma once
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>
#if defined(__x86_64__) || defined(__i386__)
#include <xmmintrin.h>
#include <pmmintrin.h>
#endif

#define JUCE_LEAK_DETECTOR(x)
#define JUCE_DECLARE_NON_COPYABLE(x) x(const x&) = delete; x& operator=(const x&) = delete;
#define JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(x) JUCE_DECLARE_NON_COPYABLE(x)
#define jassert(x) ((void)0)
#define jassertfalse ((void)0)

struct FloatVectorOperations {
  /* flush denormals to zero on this thread (the audio thread calls it) */
  static void disableDenormalisedNumberSupport() {
#if defined(__aarch64__)
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    fpcr |= (1ull << 24);
    __asm__ volatile("msr fpcr, %0" :: "r"(fpcr));
#elif defined(__x86_64__) || defined(__i386__)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
  }
};

struct String {
  std::string s;
  String() {}
  String(const std::string& x) : s(x) {}
  String(const char* x) : s(x) {}
  std::string toStdString() const { return s; }
};

struct MemoryOutputStream {
  std::vector<char> d;
  explicit MemoryOutputStream(size_t reserve = 0) { d.reserve(reserve); }
  const void* getData() const { return d.data(); }
  size_t getDataSize() const { return d.size(); }
};

struct Base64 {
  static String toBase64(const void* data, size_t n) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const unsigned char* p = (const unsigned char*)data;
    std::string o; o.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3) {
      unsigned v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
      o += t[v >> 18 & 63]; o += t[v >> 12 & 63];
      o += i + 1 < n ? t[v >> 6 & 63] : '=';
      o += i + 2 < n ? t[v & 63] : '=';
    }
    return String(o);
  }
  static bool convertFromBase64(MemoryOutputStream& out, const String& in) {
    unsigned v = 0; int bits = 0;
    for (char c : in.s) {
      int x;
      if (c >= 'A' && c <= 'Z') x = c - 'A';
      else if (c >= 'a' && c <= 'z') x = c - 'a' + 26;
      else if (c >= '0' && c <= '9') x = c - '0' + 52;
      else if (c == '+') x = 62;
      else if (c == '/') x = 63;
      else continue;
      v = v << 6 | x; bits += 6;
      if (bits >= 8) { bits -= 8; out.d.push_back((char)(v >> bits & 255)); }
    }
    return true;
  }
};
