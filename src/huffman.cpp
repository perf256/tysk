#include "tysk/huffman.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <queue>
#include <span>
#include <stdexcept>
#include <vector>

namespace tysk::huffman {
namespace {
constexpr std::size_t kAlphabetSize = 256;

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

}  // namespace
}  // namespace tysk::huffman