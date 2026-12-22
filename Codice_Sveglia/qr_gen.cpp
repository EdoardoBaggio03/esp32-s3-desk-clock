#include "qr_gen.h"

#include <string.h>

// Moltiplicazione in GF(256) con polinomio primitivo 0x11D
static uint8_t gfMul(uint8_t a, uint8_t b) {
  uint8_t res = 0;
  for (int i = 0; i < 8; i++) {
    if (b & 1) res ^= a;
    const bool hi = (a & 0x80) != 0;
    a <<= 1;
    if (hi) a ^= 0x1D;
    b >>= 1;
  }
  return res;
}

// Calcola i byte Reed-Solomon per 1 blocco (ecLen <= 30)
static void rsCompute(const uint8_t* data, uint8_t dataLen, uint8_t* ecOut, uint8_t ecLen) {
  uint8_t gen[32];
  memset(gen, 0, sizeof(gen));
  gen[ecLen - 1] = 1;

  uint8_t root = 1;
  for (uint8_t i = 0; i < ecLen; i++) {
    for (uint8_t j = 0; j < ecLen; j++) {
      gen[j] = gfMul(gen[j], root);
      if (j + 1 < ecLen) {
        gen[j] ^= gen[j + 1];
      }
    }
    root = gfMul(root, 0x02);
  }

  memset(ecOut, 0, ecLen);
  for (uint8_t i = 0; i < dataLen; i++) {
    const uint8_t factor = data[i] ^ ecOut[0];
    memmove(&ecOut[0], &ecOut[1], ecLen - 1);
    ecOut[ecLen - 1] = 0;
    for (uint8_t j = 0; j < ecLen; j++) {
      ecOut[j] ^= gfMul(gen[j], factor);
    }
  }
}

static inline bool maskBit(uint8_t mask, uint8_t x, uint8_t y) {
  switch (mask) {
    case 0: return ((x + y) % 2) == 0;
    case 1: return (y % 2) == 0;
    case 2: return (x % 3) == 0;
    case 3: return ((x + y) % 3) == 0;
    case 4: return (((y / 2) + (x / 3)) % 2) == 0;
    case 5: return (((x * y) % 2) + ((x * y) % 3)) == 0;
    case 6: return ((((x * y) % 2) + ((x * y) % 3)) % 2) == 0;
    default: return ((((x + y) % 2) + ((x * y) % 3)) % 2) == 0;
  }
}

// Format strings precalcolati per ECC-Low (01) e maschere 0..7 (con maschera 0x5412)
static const uint16_t FORMAT_ECC_L[8] = {
  0x77C4, 0x72F3, 0x7DAA, 0x789D, 0x662F, 0x6318, 0x6C41, 0x6976
};

void QrCode::setFuncModule(uint8_t x, uint8_t y, bool dark) {
  if (x >= _size || y >= _size) return;
  const uint16_t idx = (uint16_t)y * _size + x;
  _modules[idx] = dark ? 1 : 0;
  _isFunc[idx]  = 1;
}

void QrCode::drawFinder(uint8_t cx, uint8_t cy) {
  for (int8_t dy = -4; dy <= 4; dy++) {
    for (int8_t dx = -4; dx <= 4; dx++) {
      const int16_t xx = (int16_t)cx + dx;
      const int16_t yy = (int16_t)cy + dy;
      if (xx < 0 || yy < 0 || xx >= _size || yy >= _size) continue;
      const int8_t adx = (dx < 0) ? -dx : dx;
      const int8_t ady = (dy < 0) ? -dy : dy;
      const int8_t dist = (adx > ady) ? adx : ady;
      const bool dark = (dist != 2 && dist != 4);
      setFuncModule((uint8_t)xx, (uint8_t)yy, dark);
    }
  }
}

void QrCode::drawAlignment(uint8_t cx, uint8_t cy) {
  for (int8_t dy = -2; dy <= 2; dy++) {
    for (int8_t dx = -2; dx <= 2; dx++) {
      const int8_t adx = (dx < 0) ? -dx : dx;
      const int8_t ady = (dy < 0) ? -dy : dy;
      const int8_t dist = (adx > ady) ? adx : ady;
      setFuncModule((uint8_t)(cx + dx), (uint8_t)(cy + dy), dist != 1);
    }
  }
}

void QrCode::drawFormatBits(uint8_t mask) {
  const uint16_t bits = FORMAT_ECC_L[mask & 7];

  // Prima copia attorno al finder in alto a sinistra
  for (uint8_t i = 0; i <= 5; i++) setFuncModule(8, i, ((bits >> i) & 1) != 0);
  setFuncModule(8, 7, ((bits >> 6) & 1) != 0);
  setFuncModule(8, 8, ((bits >> 7) & 1) != 0);
  setFuncModule(7, 8, ((bits >> 8) & 1) != 0);
  for (uint8_t i = 9; i < 15; i++) setFuncModule(14 - i, 8, ((bits >> i) & 1) != 0);

  // Seconda copia (basso-sinistra e alto-destra)
  for (uint8_t i = 0; i < 8; i++) setFuncModule(_size - 1 - i, 8, ((bits >> i) & 1) != 0);
  for (uint8_t i = 8; i < 15; i++) setFuncModule(8, _size - 15 + i, ((bits >> i) & 1) != 0);
  setFuncModule(8, _size - 8, true); // Dark module fisso
}

void QrCode::applyMask(uint8_t mask) {
  for (uint8_t y = 0; y < _size; y++) {
    for (uint8_t x = 0; x < _size; x++) {
      const uint16_t idx = (uint16_t)y * _size + x;
      if (!_isFunc[idx] && maskBit(mask, x, y)) {
        _modules[idx] ^= 1;
      }
    }
  }
}

int32_t QrCode::calcPenalty() const {
  int32_t penalty = 0;

  // Regola 1: sequenze consecutive orizzontali/verticali
  for (uint8_t y = 0; y < _size; y++) {
    uint8_t runLen = 1;
    uint8_t last = _modules[(uint16_t)y * _size];
    for (uint8_t x = 1; x < _size; x++) {
      const uint8_t cur = _modules[(uint16_t)y * _size + x];
      if (cur == last) {
        runLen++;
        if (runLen == 5) penalty += 3;
        else if (runLen > 5) penalty += 1;
      } else {
        last = cur;
        runLen = 1;
      }
    }
  }
  for (uint8_t x = 0; x < _size; x++) {
    uint8_t runLen = 1;
    uint8_t last = _modules[x];
    for (uint8_t y = 1; y < _size; y++) {
      const uint8_t cur = _modules[(uint16_t)y * _size + x];
      if (cur == last) {
        runLen++;
        if (runLen == 5) penalty += 3;
        else if (runLen > 5) penalty += 1;
      } else {
        last = cur;
        runLen = 1;
      }
    }
  }

  // Regola 2: blocchi 2x2 dello stesso colore
  for (uint8_t y = 0; y + 1 < _size; y++) {
    for (uint8_t x = 0; x + 1 < _size; x++) {
      const uint8_t c = _modules[(uint16_t)y * _size + x];
      if (c == _modules[(uint16_t)y * _size + x + 1] &&
          c == _modules[(uint16_t)(y + 1) * _size + x] &&
          c == _modules[(uint16_t)(y + 1) * _size + x + 1]) {
        penalty += 3;
      }
    }
  }

  // Regola 4: bilanciamento moduli scuri/chiari
  int32_t darkCount = 0;
  const int32_t total = (int32_t)_size * _size;
  for (int32_t i = 0; i < total; i++) {
    darkCount += _modules[i];
  }
  int32_t diff = darkCount * 20 - total * 10;
  if (diff < 0) diff = -diff;
  penalty += (diff / total) * 10;

  return penalty;
}

bool QrCode::encodeText(const char* text) {
  if (!text) return false;
  const size_t len = strlen(text);
  if (len == 0 || len > 106) {
    _size = 0;
    return false;
  }

  // Seleziona Versione 2..5 (ECC-Low, tutte a singolo blocco Reed-Solomon e 1 pattern allineamento)
  uint8_t dataCap = 34;
  uint8_t ecLen   = 10;
  if (len <= 32) {
    _size   = 25; // Versione 2
    dataCap = 34;
    ecLen   = 10;
  } else if (len <= 53) {
    _size   = 29; // Versione 3
    dataCap = 55;
    ecLen   = 15;
  } else if (len <= 78) {
    _size   = 33; // Versione 4 (~63 char URL di pairing Worker)
    dataCap = 80;
    ecLen   = 20;
  } else {
    _size   = 37; // Versione 5 (fino a 106 char)
    dataCap = 108;
    ecLen   = 26;
  }
  const uint8_t alignPos = (uint8_t)(_size - 7);
  const uint8_t totalCodewords = (uint8_t)(dataCap + ecLen);

  memset(_modules, 0, sizeof(_modules));
  memset(_isFunc, 0, sizeof(_isFunc));

  // 1. Pattern di funzione
  for (uint8_t i = 0; i < _size; i++) {
    setFuncModule(6, i, (i % 2) == 0);
    setFuncModule(i, 6, (i % 2) == 0);
  }
  drawFinder(3, 3);
  drawFinder(_size - 4, 3);
  drawFinder(3, _size - 4);
  drawAlignment(alignPos, alignPos);
  drawFormatBits(0); // Riserva aree formato

  // 2. Costruzione bitstream Byte Mode (0100) + len (8 bit) + payload + terminator + pad
  uint8_t cw[140];
  memset(cw, 0, sizeof(cw));

  uint16_t bitPos = 0;
  auto pushBits = [&](uint32_t val, uint8_t nBits) {
    for (int8_t b = nBits - 1; b >= 0; b--) {
      if ((val >> b) & 1U) {
        cw[bitPos >> 3] |= (uint8_t)(1U << (7 - (bitPos & 7)));
      }
      bitPos++;
    }
  };

  pushBits(0x4, 4);               // Byte mode
  pushBits((uint32_t)len, 8);     // Lunghezza
  for (size_t i = 0; i < len; i++) {
    pushBits((uint8_t)text[i], 8);
  }

  // Terminator (fino a 4 bit zero) + allineamento a byte
  const uint16_t capBits = (uint16_t)dataCap * 8;
  uint8_t term = 4;
  if (bitPos + term > capBits) term = (uint8_t)(capBits - bitPos);
  bitPos += term;
  if (bitPos & 7) bitPos = (bitPos + 7) & ~7U;

  // Padding alternato 0xEC, 0x11
  uint8_t padByte = 0xEC;
  uint8_t byteIdx = (uint8_t)(bitPos >> 3);
  while (byteIdx < dataCap) {
    cw[byteIdx++] = padByte;
    padByte = (padByte == 0xEC) ? 0x11 : 0xEC;
  }

  // 3. Reed-Solomon ECC
  rsCompute(cw, dataCap, &cw[dataCap], ecLen);

  // 4. Posizionamento zigzag nei moduli dati
  uint16_t dataBit = 0;
  const uint16_t totalBits = (uint16_t)totalCodewords * 8;
  for (int16_t right = _size - 1; right >= 1; right -= 2) {
    if (right == 6) right = 5;
    for (int16_t vert = 0; vert < _size; vert++) {
      for (uint8_t j = 0; j < 2; j++) {
        const uint8_t x = (uint8_t)(right - j);
        const bool upward = (((right + 1) & 2) == 0);
        const uint8_t y = upward ? (uint8_t)(_size - 1 - vert) : (uint8_t)vert;
        const uint16_t idx = (uint16_t)y * _size + x;
        if (!_isFunc[idx] && dataBit < totalBits) {
          const bool bit = ((cw[dataBit >> 3] >> (7 - (dataBit & 7))) & 1U) != 0;
          _modules[idx] = bit ? 1 : 0;
          dataBit++;
        }
      }
    }
  }

  // 5. Scegli la maschera migliore tra 0..7
  uint8_t bestMask = 0;
  int32_t bestPen = 0x7FFFFFFF;
  for (uint8_t m = 0; m < 8; m++) {
    applyMask(m);
    drawFormatBits(m);
    const int32_t p = calcPenalty();
    if (p < bestPen) {
      bestPen = p;
      bestMask = m;
    }
    applyMask(m); // Ripristina
  }

  applyMask(bestMask);
  drawFormatBits(bestMask);
  return true;
}

bool QrCode::getModule(uint8_t x, uint8_t y) const {
  if (x >= _size || y >= _size) return false;
  return _modules[(uint16_t)y * _size + x] != 0;
}
