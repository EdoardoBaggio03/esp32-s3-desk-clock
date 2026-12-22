#ifndef QR_GEN_H
#define QR_GEN_H

#include <stdint.h>

// Generatore QR Code compatto (ISO/IEC 18004, Byte Mode, ECC Low, Versioni 2..5)
// Supporta URL fino a 106 caratteri (inclusi URL di pairing ~63 caratteri in Versione 4 = 33x33)
class QrCode {
public:
  static constexpr uint8_t MAX_SIZE = 37; // Versione 5 = 37x37 (Versione 4 = 33x33)

  QrCode() : _size(0) {}

  bool encodeText(const char* text);
  uint8_t size() const { return _size; }
  bool getModule(uint8_t x, uint8_t y) const;

private:
  uint8_t _size;
  uint8_t _modules[MAX_SIZE * MAX_SIZE];   // 0 = bianco, 1 = nero
  uint8_t _isFunc[MAX_SIZE * MAX_SIZE];    // 1 = pattern di funzione

  void setFuncModule(uint8_t x, uint8_t y, bool dark);
  void drawFinder(uint8_t cx, uint8_t cy);
  void drawAlignment(uint8_t cx, uint8_t cy);
  void drawFormatBits(uint8_t mask);
  void applyMask(uint8_t mask);
  int32_t calcPenalty() const;
};

#endif // QR_GEN_H
