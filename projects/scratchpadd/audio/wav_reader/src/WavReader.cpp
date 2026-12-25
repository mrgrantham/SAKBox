#include <ScratchPadd/Audio/WavReader.hpp>

#include <ScratchPadd/Audio/ImaAdpcm.hpp>

#include <algorithm>
#include <cstring>

namespace ScratchPadd::Audio::Wav {

namespace {

constexpr std::uint16_t kPcm = 1;
constexpr std::uint16_t kImaAdpcm = 0x11;
// IMA-ADPCM: frames in each block of `kAdpcmBlockBytes` (mono): the
// block's 4-byte header holds the first sample, then two samples a byte
constexpr std::uint16_t kAdpcmBlockBytes = 256;
constexpr std::uint16_t kAdpcmBlockFrames = 1 + (kAdpcmBlockBytes - 4) * 2;

std::uint16_t u16(const std::uint8_t *p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
std::uint32_t u32(const std::uint8_t *p) {
  return static_cast<std::uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16)) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}
void put16(std::vector<std::uint8_t> &out, std::uint32_t value) {
  out.push_back(static_cast<std::uint8_t>(value));
  out.push_back(static_cast<std::uint8_t>(value >> 8));
}
void put32(std::vector<std::uint8_t> &out, std::uint32_t value) {
  put16(out, value & 0xFFFF);
  put16(out, value >> 16);
}

bool readImaAdpcm(const std::uint8_t *data, std::size_t size, std::uint16_t channels,
                  std::uint16_t blockAlign, Sound &sound, std::string &error) {
  if (channels != 1 || blockAlign < 5) {
    error = "IMA-ADPCM WAV: only mono is read";
    return false;
  }
  sound.bits = 16;
  for (std::size_t block = 0; block + 4 <= size; block += blockAlign) {
    const std::size_t end = std::min(block + blockAlign, size);
    ImaAdpcm::State state{.predicted = static_cast<std::int16_t>(u16(data + block)),
                          .index = std::min<int>(data[block + 2], 88)};
    sound.samples16.push_back(static_cast<std::int16_t>(state.predicted));
    for (std::size_t i = block + 4; i < end; ++i) {
      sound.samples16.push_back(state.decode(data[i] & 0x0F));
      sound.samples16.push_back(state.decode(data[i] >> 4));
    }
  }
  return true;
}

std::vector<std::uint8_t> header(std::uint16_t format, std::uint32_t rate, std::uint16_t channels,
                                 std::uint16_t bits, std::uint16_t blockAlign,
                                 std::uint32_t bytesPerSecond, std::uint32_t dataBytes,
                                 const std::vector<std::uint8_t> &extra) {
  std::vector<std::uint8_t> out = {'R', 'I', 'F', 'F'};
  const auto fmtBytes = static_cast<std::uint32_t>(16 + (extra.empty() ? 0 : 2 + extra.size()));
  put32(out, 4 + 8 + fmtBytes + 8 + dataBytes);
  out.insert(out.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  put32(out, fmtBytes);
  put16(out, format);
  put16(out, channels);
  put32(out, rate);
  put32(out, bytesPerSecond);
  put16(out, blockAlign);
  put16(out, bits);
  if (!extra.empty()) {
    put16(out, static_cast<std::uint32_t>(extra.size()));
    out.insert(out.end(), extra.begin(), extra.end());
  }
  out.insert(out.end(), {'d', 'a', 't', 'a'});
  put32(out, dataBytes);
  return out;
}

} // namespace

bool read(const std::uint8_t *data, std::size_t size, Sound &sound, std::string &error) {
  sound = {};
  if (size < 12 || std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0) {
    error = "not a WAV file";
    return false;
  }
  std::uint16_t format = 0, blockAlign = 0;
  bool haveFormat = false;
  // The chunks: "fmt " says what the samples are, "data" holds them
  for (std::size_t at = 12; at + 8 <= size;) {
    // Its length, but no further than the file goes: a cut or corrupt file's
    // can say anything, and near 2^32 would wrap round
    const std::uint8_t *body = data + at + 8;
    const std::size_t length = std::min<std::size_t>(u32(data + at + 4), size - at - 8);
    if (std::memcmp(data + at, "fmt ", 4) == 0 && length >= 16) {
      format = u16(body);
      sound.channels = u16(body + 2);
      sound.rate = u32(body + 4);
      blockAlign = u16(body + 12);
      sound.bits = u16(body + 14);
      haveFormat = true;
    } else if (std::memcmp(data + at, "data", 4) == 0) {
      if (!haveFormat || sound.channels == 0) {
        error = "WAV file has no format before its samples";
        return false;
      }
      if (format == kImaAdpcm) {
        return readImaAdpcm(body, length, sound.channels, blockAlign, sound, error);
      }
      if (format != kPcm || (sound.bits != 8 && sound.bits != 16)) {
        error = "WAV file isn't 8- or 16-bit PCM or IMA-ADPCM";
        return false;
      }
      if (sound.bits == 8) {
        // WAV's 8-bit samples are unsigned, around 128
        sound.samples8.resize(length);
        for (std::size_t i = 0; i < length; ++i) {
          sound.samples8[i] = static_cast<std::int8_t>(body[i] - 128);
        }
      } else {
        sound.samples16.resize(length / 2);
        for (std::size_t i = 0; i < length / 2; ++i) {
          sound.samples16[i] = static_cast<std::int16_t>(u16(body + 2 * i));
        }
      }
      return true;
    }
    at += 8 + length + (length & 1); // chunks are padded to even lengths
  }
  error = "WAV file has no samples";
  return false;
}

std::vector<std::uint8_t> write16(const std::vector<std::int16_t> &interleaved, std::uint32_t rate,
                                  std::uint16_t channels) {
  const auto bytes = static_cast<std::uint32_t>(interleaved.size() * 2);
  auto out = header(kPcm, rate, channels, 16, static_cast<std::uint16_t>(2 * channels),
                    rate * 2 * channels, bytes, {});
  for (std::int16_t sample : interleaved) {
    put16(out, static_cast<std::uint16_t>(sample));
  }
  return out;
}

std::vector<std::uint8_t> write8(const std::vector<std::int8_t> &interleaved, std::uint32_t rate,
                                 std::uint16_t channels) {
  auto out = header(kPcm, rate, channels, 8, channels, rate * channels,
                    static_cast<std::uint32_t>(interleaved.size()), {});
  for (std::int8_t sample : interleaved) {
    out.push_back(static_cast<std::uint8_t>(sample + 128));
  }
  if (interleaved.size() & 1) {
    out.push_back(0); // pad the chunk to an even length
  }
  return out;
}

std::vector<std::uint8_t> writeImaAdpcm(const std::vector<std::int16_t> &mono, std::uint32_t rate) {
  std::vector<std::uint8_t> blocks;
  ImaAdpcm::State state;
  for (std::size_t start = 0; start < mono.size(); start += kAdpcmBlockFrames) {
    // Each block starts from its first sample, as it is
    state.predicted = mono[start];
    put16(blocks, static_cast<std::uint16_t>(mono[start]));
    blocks.push_back(static_cast<std::uint8_t>(state.index));
    blocks.push_back(0);
    for (std::size_t i = start + 1; i < start + kAdpcmBlockFrames; i += 2) {
      const int low = state.encode(i < mono.size() ? mono[i] : 0);
      const int high = state.encode(i + 1 < mono.size() ? mono[i + 1] : 0);
      blocks.push_back(static_cast<std::uint8_t>(low | (high << 4)));
    }
  }
  std::vector<std::uint8_t> framesPerBlock;
  put16(framesPerBlock, kAdpcmBlockFrames);
  auto out =
      header(kImaAdpcm, rate, 1, 4, kAdpcmBlockBytes, rate * kAdpcmBlockBytes / kAdpcmBlockFrames,
             static_cast<std::uint32_t>(blocks.size()), framesPerBlock);
  out.insert(out.end(), blocks.begin(), blocks.end());
  return out;
}

} // namespace ScratchPadd::Audio::Wav
