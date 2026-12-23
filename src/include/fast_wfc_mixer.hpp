/**
 * Fast WFC Mixer for Godot
 *
 * Overlapping WFC with more than one sample, and with a known part of the output.
 */

#ifndef FAST_WFC_MIXER_HPP
#define FAST_WFC_MIXER_HPP

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <memory>
#include <vector>

#include "../fast-wfc/src/include/mixed_wfc.hpp"

namespace godot {

/**
 * FastWFCMixer
 *
 * Each sample belongs to a group. Each cell of the output has a share for each group, so
 * the style of the output can change from place to place. Cells can be known before the
 * generation. This makes it possible to join outputs: give the edge of a finished output
 * to the next one.
 *
 * Usage:
 * 1. Add the samples with add_sample().
 * 2. Call generate(). You can call it again with other values.
 *
 * The output and the known cells are numbers. A number is a position in get_colors().
 *
 * Thread safety: do not add samples while another thread calls generate().
 */
class FastWFCMixer : public RefCounted {
    GDCLASS(FastWFCMixer, RefCounted)

public:
    /// The value of a cell in `known` that has no color yet.
    static constexpr int UNKNOWN = 255;

    /**
     * @brief Sets the size of the patterns (default 3). Call it before add_sample().
     * @return false if the size is not valid, or if there are samples already
     */
    bool set_pattern_size(int pattern_size);

    /**
     * @brief Adds a sample to a group
     *
     * @param color_array 2D array of Color objects
     * @param group Number of the group, 0 to 63
     * @param weight How much the sample counts in its group, more than 0
     * @param favored_color Patterns with many cells of this color get a different weight
     * @param favor 0 changes nothing. A pattern gets the factor exp(favor * cells), so a
     *              value more than 0 makes the color more frequent, and less than 0 rarer.
     * @param symmetry Number of symmetries to consider (1-8)
     * @return false if a value is not valid
     */
    bool add_sample(const Array& color_array, int group, double weight = 1.0,
                    const Color& favored_color = Color(1, 1, 1), double favor = 0.0, int symmetry = 8);

    /**
     * @brief The colors of all samples, in the order in which they were found
     */
    Array get_colors() const;

    /**
     * @brief Generates an output that fits to the known cells
     *
     * @param width Output width
     * @param height Output height
     * @param known One value for each cell (y * width + x): the number of a color, or UNKNOWN
     * @param shares One value for each cell and group ((y * width + x) * groups + group). It
     *               applies to the pattern with its top left corner in this cell. A pattern
     *               is forbidden where all its groups have the share 0.
     * @param seed Random seed (-1 for random)
     * @return One value for each cell, or an empty array on failure
     */
    PackedByteArray generate(int width, int height, const PackedByteArray& known,
                             const PackedFloat32Array& shares, int seed = -1) const;

private:
    int pattern_size = 3;
    std::unique_ptr<MixedWFC<uint8_t>> wfc;  ///< Exists after the first sample
    std::vector<Color> colors;

    /// The number of a color. A new color gets the next number. -1 if there are too many.
    int color_index(const Color& color);

protected:
    static void _bind_methods();
};

}  // namespace godot

#endif // FAST_WFC_MIXER_HPP
