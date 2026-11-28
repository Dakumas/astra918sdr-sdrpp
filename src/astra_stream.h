#pragma once
#include "cmx918_protocol.h"
#include <algorithm>
#include <complex>
#include <cstring>
#include <deque>
#include <map>
namespace cmx {
struct IqBlock {
  uint32_t generation = 0, revision = 0;
  uint32_t sequence = 0;
  uint64_t center = 0, dial = 0;
  std::vector<std::complex<float>> samples;
};

/// Iš baitų srauto išima ištisus I/Q kadrus (be tęstinumo reikalavimo).
///
/// KODĖL be tęstinumo: kadrai siunčiami DVIEM USB endpointais pakaitomis, todėl
/// kiekvienas srautas atskirai turi tik kas antrą porą. Eilę sudeda `Merger`.
class AstraDecoder {
  Bytes pending;

public:
  std::vector<IqBlock> feed(const Bytes &input) {
    if (input.size() > 65536)
      throw std::runtime_error("Oversized IQ transfer");
    pending.insert(pending.end(), input.begin(), input.end());
    std::vector<IqBlock> result;
    size_t used = 0;
    while (pending.size() - used >= iq_header) {
      const uint8_t *h = pending.data() + used;
      const uint16_t header_len = uint16_t(h[6]) | (uint16_t(h[7]) << 8);
      const uint16_t samples = uint16_t(h[28]) | (uint16_t(h[29]) << 8);
      const uint32_t rate = uint32_t(h[24]) | (uint32_t(h[25]) << 8) |
                            (uint32_t(h[26]) << 16) | (uint32_t(h[27]) << 24);
      // Sugadintas antraštė sekos atveju praleidžiame po vieną baitą, kol
      // randamas kitas „ASIQ" (cadence gali nutrūkti per jungties atstatymą).
      if (std::memcmp(h, "ASIQ", 4) != 0 || h[4] != 1 || h[5] != 0x80 ||
          header_len != iq_header || samples != iq_samples || rate != iq_rate) {
        ++used;
        continue;
      }
      if (pending.size() - used < iq_frame)
        break;
      IqBlock b;
      b.generation = uint32_t(h[8]) | (uint32_t(h[9]) << 8) |
                     (uint32_t(h[10]) << 16) | (uint32_t(h[11]) << 24);
      b.sequence = uint32_t(h[12]) | (uint32_t(h[13]) << 8) |
                   (uint32_t(h[14]) << 16) | (uint32_t(h[15]) << 24);
      b.revision = uint32_t(h[48]) | (uint32_t(h[49]) << 8) |
                   (uint32_t(h[50]) << 16) | (uint32_t(h[51]) << 24);
      b.center = u64(Bytes(h, h + 32), 0);
      b.dial = u64(Bytes(h, h + 40), 0);
      b.samples.reserve(iq_samples);
      for (size_t i = 0; i < iq_samples; i++) {
        auto p = used + iq_header + i * 4;
        b.samples.emplace_back(float(i16(pending, p)) / 32768.f,
                               float(i16(pending, p + 2)) / 32768.f);
      }
      result.push_back(std::move(b));
      used += iq_frame;
    }
    pending.erase(pending.begin(), pending.begin() + used);
    return result;
  }
};

/// Sudeda iš dviejų endpointų atėjusius kadrus atgal į vieną ištisinę eilę.
///
/// KODĖL reikia: SDR++ skaitmeninis apdorojimas tikisi ištisinio srauto, o
/// kadrų poros numeris (antraštėje) dabar šokinėja per 2, nes antrasis kadras
/// ateina kitu endpointu. Laikome nedidelį buferį ir atiduodame tik tada, kai
/// eilė yra ištisinė.
class Merger {
  std::map<uint32_t, IqBlock> pending;
  bool started = false;
  uint32_t expected = 0, generation = 0, skipped = 0;

public:
  uint32_t missing() const { return skipped; }
  /// Įdeda kadrą ir, jei eilė ištisinė, perkelia paruoštus kadrus į `out`.
  void push(IqBlock block, std::deque<IqBlock> &out) {
    if (!started || block.generation != generation) {
      started = true;
      generation = block.generation;
      pending.clear();
      expected = block.sequence;
    }
    if (static_cast<int32_t>(block.sequence - expected) < 0) {
      // Vėlavęs (jau atiduotas) kadras — praleidžiame.
      return;
    }
    pending.emplace(block.sequence, std::move(block));
    // Saugiklis: jei vienas endpointas ilgam atsilieka, nesustinkime visam
    // laikui — praleidžiame ir tęsiame nuo mažiausios turimos poros.
    while (pending.size() > 64) {
      auto first = pending.begin()->first;
      skipped += first - expected;
      expected = first;
      pending.erase(pending.begin());
    }
    auto it = pending.find(expected);
    while (it != pending.end()) {
      out.push_back(std::move(it->second));
      pending.erase(it);
      expected++;
      it = pending.find(expected);
    }
  }
};
} // namespace cmx
