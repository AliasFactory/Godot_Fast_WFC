#ifndef FAST_WFC_MIXED_WFC_HPP_
#define FAST_WFC_MIXED_WFC_HPP_

#include <algorithm>
#include <cassert>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "overlapping_wfc.hpp"

/**
 * Overlapping WFC with more than one input image.
 *
 * Each input image belongs to a group. Each place of the output has a share for each
 * group, so the style of the output can change from place to place. A part of the
 * output can be known before the generation. The rest then fits to it.
 */
template <typename T> class MixedWFC {
private:
  unsigned pattern_size;
  std::vector<Array2D<T>> patterns;

  /**
   * The position of each pattern in patterns.
   */
  std::map<std::vector<T>, unsigned> pattern_ids;

  /**
   * group_weights[group][pattern]. A list can be shorter than patterns. The
   * other patterns are not in the group.
   */
  std::vector<std::vector<double>> group_weights;

  double get_group_weight(unsigned group, unsigned pattern) const noexcept {
    const std::vector<double> &weights = group_weights[group];
    return pattern < weights.size() ? weights[pattern] : 0.0;
  }

  /**
   * The patterns that at least one place can have. A smaller number of patterns
   * makes the generation faster.
   */
  std::vector<unsigned>
  get_used_patterns(const std::vector<float> &shares) const noexcept {
    std::vector<bool> group_used(group_weights.size(), false);
    for (std::size_t i = 0; i < shares.size(); i++) {
      if (shares[i] > 0.0f) {
        group_used[i % group_weights.size()] = true;
      }
    }
    std::vector<unsigned> used;
    for (unsigned pattern = 0; pattern < patterns.size(); pattern++) {
      for (unsigned group = 0; group < group_weights.size(); group++) {
        if (group_used[group] && get_group_weight(group, pattern) > 0.0) {
          used.push_back(pattern);
          break;
        }
      }
    }
    return used;
  }

  /**
   * True if the pattern has the known values at its place.
   */
  bool fits(const Array2D<T> &pattern, const Array2D<T> &known, T unknown,
            unsigned y, unsigned x) const noexcept {
    for (unsigned dy = 0; dy < pattern_size; dy++) {
      for (unsigned dx = 0; dx < pattern_size; dx++) {
        T value = known.get(y + dy, x + dx);
        if (value != unknown && value != pattern.get(dy, dx)) {
          return false;
        }
      }
    }
    return true;
  }

public:
  explicit MixedWFC(unsigned pattern_size) noexcept
      : pattern_size(pattern_size) {}

  unsigned get_pattern_size() const noexcept { return pattern_size; }
  std::size_t get_group_count() const noexcept { return group_weights.size(); }
  std::size_t get_pattern_count() const noexcept { return patterns.size(); }

  /**
   * Add the patterns of an input image to a group. The weights of the image have
   * the sum weight, so that a large image does not count more than a small one.
   * factor can change the weight of each pattern before that.
   */
  void add_sample(const Array2D<T> &sample, unsigned group, double weight,
                  unsigned symmetry,
                  const std::function<double(const Array2D<T> &)> &factor) {
    OverlappingWFCOptions options = {false, false, 0, 0, symmetry, false,
                                     pattern_size};
    auto found = OverlappingWFC<T>::get_patterns(sample, options);
    double sum = 0.0;
    for (std::size_t i = 0; i < found.first.size(); i++) {
      found.second[i] *= factor(found.first[i]);
      sum += found.second[i];
    }
    if (group_weights.size() <= group) {
      group_weights.resize(group + 1);
    }
    std::vector<double> &weights = group_weights[group];
    for (std::size_t i = 0; i < found.first.size(); i++) {
      auto entry = pattern_ids.emplace(found.first[i].data, patterns.size());
      if (entry.second) {
        patterns.push_back(found.first[i]);
      }
      unsigned id = entry.first->second;
      if (weights.size() <= id) {
        weights.resize(id + 1, 0.0);
      }
      weights[id] += found.second[i] / sum * weight;
    }
  }

  /**
   * Run the algorithm, and return the result if it succeeded.
   * known has the size of the output. A place without a known value has the value
   * unknown. shares has one value for each place and group: shares[(y * width +
   * x) * groups + group]. It applies to the pattern that has its top left corner
   * there. A pattern is forbidden at a place where all its groups have the share 0.
   */
  std::optional<Array2D<T>> run(const Array2D<T> &known, T unknown,
                                const std::vector<float> &shares,
                                int seed) const noexcept {
    assert(known.height >= pattern_size && known.width >= pattern_size);
    const unsigned groups = group_weights.size();
    const unsigned wave_height = known.height - pattern_size + 1;
    const unsigned wave_width = known.width - pattern_size + 1;
    const std::vector<unsigned> used = get_used_patterns(shares);
    if (used.empty()) {
      return std::nullopt;
    }

    std::vector<Array2D<T>> used_patterns;
    for (unsigned id : used) {
      used_patterns.push_back(patterns[id]);
    }
    std::vector<double> weights(
        static_cast<std::size_t>(wave_height) * wave_width * used.size(), 0.0);
    std::size_t next = 0;
    for (unsigned y = 0; y < wave_height; y++) {
      for (unsigned x = 0; x < wave_width; x++) {
        const float *cell_shares = &shares[(y * known.width + x) * groups];
        for (unsigned i = 0; i < used.size(); i++, next++) {
          if (!fits(used_patterns[i], known, unknown, y, x)) {
            continue;
          }
          for (unsigned group = 0; group < groups; group++) {
            weights[next] += cell_shares[group] * get_group_weight(group, used[i]);
          }
        }
      }
    }

    WFC wfc(seed, OverlappingWFC<T>::generate_compatible(used_patterns),
            wave_height, wave_width, weights);
    std::optional<Array2D<unsigned>> result = wfc.run();
    if (!result.has_value()) {
      return std::nullopt;
    }
    Array2D<T> output(known.height, known.width);
    for (unsigned y = 0; y < output.height; y++) {
      for (unsigned x = 0; x < output.width; x++) {
        unsigned i = std::min(y, wave_height - 1);
        unsigned j = std::min(x, wave_width - 1);
        output.get(y, x) = used_patterns[result->get(i, j)].get(y - i, x - j);
      }
    }
    return output;
  }
};

#endif // FAST_WFC_MIXED_WFC_HPP_
