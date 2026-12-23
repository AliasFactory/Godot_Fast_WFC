/**
 * Fast WFC Mixer Implementation
 */

#include "../include/fast_wfc_mixer.hpp"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <algorithm>
#include <cmath>
#include <random>

using namespace godot;

namespace {

const int MAX_GROUPS = 64;

bool fail(const String& message) {
    UtilityFunctions::printerr("FastWFCMixer: ", message);
    return false;
}

}  // namespace

void FastWFCMixer::_bind_methods() {
    ClassDB::bind_method(D_METHOD("set_pattern_size", "pattern_size"), &FastWFCMixer::set_pattern_size);
    ClassDB::bind_method(D_METHOD("add_sample", "color_array", "group", "weight", "favored_color", "favor", "symmetry"),
                         &FastWFCMixer::add_sample, DEFVAL(1.0), DEFVAL(Color(1, 1, 1)), DEFVAL(0.0), DEFVAL(8));
    ClassDB::bind_method(D_METHOD("get_colors"), &FastWFCMixer::get_colors);
    ClassDB::bind_method(D_METHOD("generate", "width", "height", "known", "shares", "seed"),
                         &FastWFCMixer::generate, DEFVAL(-1));
    BIND_CONSTANT(UNKNOWN);
}

bool FastWFCMixer::set_pattern_size(int new_size) {
    if (new_size < 1) {
        return fail("The pattern size must be 1 or more");
    }
    if (wfc) {
        return fail("Set the pattern size before the first sample");
    }
    pattern_size = new_size;
    return true;
}

int FastWFCMixer::color_index(const Color& color) {
    for (size_t i = 0; i < colors.size(); i++) {
        if (colors[i].is_equal_approx(color)) {
            return static_cast<int>(i);
        }
    }
    if (colors.size() >= UNKNOWN) {
        return -1;
    }
    colors.push_back(color);
    return static_cast<int>(colors.size() - 1);
}

bool FastWFCMixer::add_sample(const Array& color_array, int group, double weight,
                              const Color& favored_color, double favor, int symmetry) {
    if (group < 0 || group >= MAX_GROUPS) {
        return fail("The group must be 0 to " + String::num_int64(MAX_GROUPS - 1));
    }
    if (!(weight > 0.0) || !std::isfinite(weight) || !std::isfinite(favor)) {
        return fail("The weight must be more than 0, and all values must be finite");
    }
    if (symmetry < 1 || symmetry > 8) {
        return fail("The symmetry must be 1 to 8");
    }
    const int height = color_array.size();
    const int width = height > 0 && color_array[0].get_type() == Variant::ARRAY ? Array(color_array[0]).size() : 0;
    if (height < pattern_size || width < pattern_size) {
        return fail("The sample must be a 2D array that is not smaller than a pattern");
    }
    Array2D<uint8_t> sample(height, width);
    for (int y = 0; y < height; y++) {
        if (color_array[y].get_type() != Variant::ARRAY || Array(color_array[y]).size() != width) {
            return fail("The rows of the sample must be arrays of the same length");
        }
        const Array row = color_array[y];
        for (int x = 0; x < width; x++) {
            if (row[x].get_type() != Variant::COLOR) {
                return fail("The sample must have only colors");
            }
            const int index = color_index(row[x]);
            if (index < 0) {
                return fail("There are too many colors");
            }
            sample.get(y, x) = static_cast<uint8_t>(index);
        }
    }
    const int favored = color_index(favored_color);
    if (!wfc) {
        wfc = std::make_unique<MixedWFC<uint8_t>>(pattern_size);
    }
    wfc->add_sample(sample, group, weight, symmetry, [&](const Array2D<uint8_t>& pattern) {
        int count = 0;
        for (uint8_t value : pattern.data) {
            count += value == favored;
        }
        return std::exp(favor * count);
    });
    return true;
}

Array FastWFCMixer::get_colors() const {
    Array result;
    for (const Color& color : colors) {
        result.push_back(color);
    }
    return result;
}

PackedByteArray FastWFCMixer::generate(int width, int height, const PackedByteArray& known,
                                       const PackedFloat32Array& shares, int seed) const {
    if (!wfc) {
        fail("Add a sample before generate()");
        return PackedByteArray();
    }
    if (width < pattern_size || height < pattern_size || width > 4096 || height > 4096) {
        fail("The output must not be smaller than a pattern, or larger than 4096");
        return PackedByteArray();
    }
    const int64_t cells = static_cast<int64_t>(width) * height;
    const int64_t groups = static_cast<int64_t>(wfc->get_group_count());
    if (known.size() != cells || shares.size() != cells * groups) {
        fail("known needs " + String::num_int64(cells) + " values, and shares needs " + String::num_int64(cells * groups));
        return PackedByteArray();
    }
    Array2D<uint8_t> known_cells(height, width);
    std::copy(known.ptr(), known.ptr() + cells, known_cells.data.begin());
    std::vector<float> share_list(shares.ptr(), shares.ptr() + cells * groups);
    for (float share : share_list) {
        if (!(share >= 0.0f) || !std::isfinite(share)) {
            fail("A share must be 0 or more");
            return PackedByteArray();
        }
    }
    if (seed == -1) {
        seed = static_cast<int>(std::random_device()());
    }
    const auto result = wfc->run(known_cells, static_cast<uint8_t>(UNKNOWN), share_list, seed);
    PackedByteArray output;
    if (result.has_value()) {
        output.resize(cells);
        std::copy(result->data.begin(), result->data.end(), output.ptrw());
    }
    return output;
}
