// Plays an update .wav into the decoder of the Marbles bootloader, and
// compares the result with the .bin. Usage: check_wav firmware.wav firmware.bin
#include <cstdio>
#include <cstring>
#include <vector>

#include "stm_audio_bootloader/qpsk/demodulator.h"
#include "stm_audio_bootloader/qpsk/packet_decoder.h"

using namespace stm_audio_bootloader;

static std::vector<unsigned char> Load(const char* name) {
  std::vector<unsigned char> data;
  FILE* f = fopen(name, "rb");
  int c;
  while (f && (c = fgetc(f)) != EOF) data.push_back(c);
  if (f) fclose(f);
  return data;
}

Demodulator demodulator;
PacketDecoder decoder;

int main(int argc, char** argv) {
  std::vector<unsigned char> wav = Load(argv[1]), bin = Load(argv[2]), out;
  decoder.Init(20000);
  demodulator.Init(6000.0 / 48000.0 * 4294967296.0, 48000 / 6000, 2.0 * 48000 / 12000);
  demodulator.SyncCarrier(true);
  decoder.Reset();
  int packets = 0;
  bool done = false;
  for (size_t i = 44; i + 1 < wav.size() && !done; i += 2) {
    short sample = wav[i] | (wav[i + 1] << 8);
    demodulator.PushSample(2048 + (sample >> 5));
    demodulator.ProcessAtLeast(32);
    while (demodulator.available() && !done) {
      switch (decoder.ProcessSymbol(demodulator.NextSymbol())) {
        case PACKET_DECODER_STATE_OK:
          out.insert(out.end(), (const unsigned char*)decoder.packet_data(),
                     (const unsigned char*)decoder.packet_data() + kPacketSize);
          decoder.Reset();
          if (++packets % (16384 / kPacketSize) == 0) {
            // The module hears nothing while it writes the flash: 0.07 s, and
            // longer if it has to erase a sector (of 16, 64 or 128 KB) first.
            unsigned offset = 0x8000 + (packets - 1) * kPacketSize / 16384 * 16384;
            double pause = 0.07;
            if (offset < 0x10000) pause += 0.3;
            else if (offset == 0x10000) pause += 0.7;
            else if (offset % 0x20000 == 0) pause += 1.2;
            i += 2 * static_cast<size_t>(pause * 48000);
            demodulator.SyncCarrier(false);
          } else {
            demodulator.SyncDecision();
          }
          break;
        case PACKET_DECODER_STATE_ERROR_SYNC:
        case PACKET_DECODER_STATE_ERROR_CRC:
          printf("error in packet %d\n", packets);
          return 1;
        case PACKET_DECODER_STATE_END_OF_TRANSMISSION: done = true; break;
        default: break;
      }
    }
  }
  bool same = out.size() >= bin.size() && !memcmp(&out[0], &bin[0], bin.size());
  printf("%s: %d packets, %s, end marker %s\n", argv[1], packets,
         same ? "identical to the .bin" : "DIFFERENT", done ? "found" : "MISSING");
  return !(same && done);
}
