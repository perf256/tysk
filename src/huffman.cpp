#include "tysk/huffman.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <queue>
#include <span>
#include <stdexcept>
#include <vector>

#include "tysk/bit_io.hpp"
#include "tysk/byte_io.hpp"

namespace tysk::huffman {
namespace {
constexpr std::size_t kAlphabetSize = 256;
constexpr std::size_t kMaxCodeLength = 64;

struct Node {
  std::uint64_t freq{0};
  int symbol{0};
  int left{-1};
  int right{-1};
};

std::array<std::uint64_t, kAlphabetSize> count_frequencies(
    std::span<const std::byte> data) {
  std::array<std::uint64_t, kAlphabetSize> freq{};

  for (const auto b : data) {
    ++freq[std::to_integer<std::size_t>(b)];
  }
  return freq;
}

std::array<int, kAlphabetSize> build_code_lengths(
    const std::array<std::uint64_t, kAlphabetSize>& frequencies) {
  std::vector<Node> nodes;

  for (std::size_t i = 0; i < kAlphabetSize; ++i) {
    if (frequencies[i] > 0) {
      nodes.push_back(
          Node{.freq = frequencies[i], .symbol = static_cast<int>(i)});
    }
  }

  std::array<int, kAlphabetSize> lengths{};

  if (nodes.empty()) {
    return lengths;
  }
  if (nodes.size() == 1) {
    lengths[static_cast<std::size_t>(nodes[0].symbol)] = 1;
    return lengths;
  }

  const auto by_freq = [&nodes](int a, int b) {
    return nodes[a].freq > nodes[b].freq;
  };
  std::priority_queue<int, std::vector<int>, decltype(by_freq)> queue(by_freq);

  for (std::size_t i = 0; i < nodes.size(); ++i) {
    queue.push(static_cast<int>(i));
  }
  while (queue.size() > 1) {
    const auto a = queue.top();
    queue.pop();
    const auto b = queue.top();
    queue.pop();

    nodes.push_back(
        Node{.freq = nodes[a].freq + nodes[b].freq, .left = a, .right = b});
    queue.push(static_cast<int>(nodes.size() - 1));
  }

  std::vector<int> depth(nodes.size(), 0);
  for (int i = static_cast<int>(nodes.size()) - 1; i >= 0; --i) {
    const auto& node = nodes[i];
    if (node.left != -1) {
      depth[node.left] = depth[i] + 1;
      depth[node.right] = depth[i] + 1;
    }
  }
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (nodes[i].left == -1) {
      lengths[static_cast<std::size_t>(nodes[i].symbol)] = depth[i];
    }
  }
  return lengths;
}

std::array<std::uint64_t, kAlphabetSize> build_codes(
    const std::array<int, kAlphabetSize>& lengths) {
  std::array<std::uint64_t, kMaxCodeLength + 1> length_count{};

  for (const auto len : lengths) {
    if (len > 0) {
      ++length_count[static_cast<std::size_t>(len)];
    }
  }

  std::array<std::uint64_t, kMaxCodeLength + 1> next_code{};
  std::uint64_t code = 0;
  for (std::size_t len = 1; len <= kMaxCodeLength; ++len) {
    code = (code + length_count[len - 1]) << 1;
    next_code[len] = code;
  }

  std::array<std::uint64_t, kAlphabetSize> codes{};
  for (std::size_t i = 0; i < kAlphabetSize; ++i) {
    if (lengths[i] > 0) {
      const auto len = static_cast<std::size_t>(lengths[i]);
      codes[i] = next_code[len];
      ++next_code[len];
    }
  }
  return codes;
}
}  // namespace

std::vector<std::byte> compress(std::span<const std::byte> data) {
  std::vector<std::byte> out;
  out.reserve(kAlphabetSize);

  const auto frequencies = count_frequencies(data);
  const auto lengths = build_code_lengths(frequencies);
  const auto codes = build_codes(lengths);

  for (const auto len : lengths) {
    write_u8(out, static_cast<std::uint8_t>(len));
  }

  BitWriter writer;
  for (const auto b : data) {
    const auto code = codes[std::to_integer<std::size_t>(b)];
    const auto len = lengths[std::to_integer<std::size_t>(b)];

    for (int bit = len - 1; bit >= 0; --bit) {
      writer.write_bit(((code >> bit) & 1u) != 0);
    }
  }
  const auto bits = writer.finish();
  out.insert(out.end(), bits.begin(), bits.end());

  return out;
}

std::vector<std::byte> decompress(std::span<const std::byte> compressed,
                                  std::size_t original_size) {
  if (compressed.size() < kAlphabetSize) {
    throw std::runtime_error("invalid huffman data: truncated table");
  }

  std::array<int, kAlphabetSize> lengths{};
  for (std::size_t i = 0; i < kAlphabetSize; ++i) {
    const auto len = std::to_integer<int>(compressed[i]);

    if (len > static_cast<int>(kMaxCodeLength)) {
      throw std::runtime_error("invalid huffman data: code too long");
    }
    lengths[i] = len;
  }

  const auto codes = build_codes(lengths);
  BitReader reader(compressed.subspan(kAlphabetSize));

  std::vector<std::byte> out;
  out.reserve(original_size);
  while (out.size() < original_size) {
    std::uint64_t code = 0;
    int len = 0;
    bool found = false;

    while (!found) {
      const auto bit = reader.read_bit();
      code = (code << 1) | (bit ? 1u : 0u);
      ++len;
      if (len > static_cast<int>(kMaxCodeLength)) {
        throw std::runtime_error("invalid huffman data: bad code");
      }

      for (std::size_t s = 0; s < kAlphabetSize; ++s) {
        if (lengths[s] == len && codes[s] == code) {
          out.push_back(static_cast<std::byte>(s));
          found = true;
          break;
        }
      }
    }
  }
  return out;
}
}  // namespace tysk::huffman