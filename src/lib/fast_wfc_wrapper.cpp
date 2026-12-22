/**
 * Fast WFC Wrapper Implementation
 * 
 * Implementation of the Godot GDExtension wrapper for the fast-wfc library.
 * Handles data conversion, error handling, and algorithm execution.
 */

#include "../include/fast_wfc_wrapper.hpp"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include "../fast-wfc/example/src/include/image.hpp"

using namespace godot;

/**
 * Generates a random seed for WFC algorithms
 * Returns a random integer seed
 */
int get_random_seed() {
    // Not std::rand(): it gives the same numbers at each start of the program.
    return static_cast<int>(std::random_device()());
}

/*
 * Checks for the values that the user gives. The core library does not check them,
 * and a wrong value there stops the complete program. Each function prints what is
 * wrong and returns false.
 */
namespace {

/// A 2D array with at least one cell, and with rows of the same length.
bool check_grid(const Array& grid, const String& name) {
    int width = 0;
    for (int y = 0; y < grid.size(); y++) {
        if (grid[y].get_type() != Variant::ARRAY) {
            UtilityFunctions::printerr("FastWFCWrapper: ", name, " must be a 2D array, but row ", y, " is not an array");
            return false;
        }
        int row_width = Array(grid[y]).size();
        if (y == 0) {
            width = row_width;
        } else if (row_width != width) {
            UtilityFunctions::printerr("FastWFCWrapper: The rows of ", name, " must have the same length, but row 0 has ",
                                       width, " cells and row ", y, " has ", row_width);
            return false;
        }
    }
    if (width == 0) {
        UtilityFunctions::printerr("FastWFCWrapper: ", name, " is empty");
        return false;
    }
    return true;
}

bool check_output_size(int width, int height, int minimum) {
    if (width < minimum || height < minimum) {
        UtilityFunctions::printerr("FastWFCWrapper: The output size is ", width, " x ", height,
                                   ", but each side must be ", minimum, " or more");
        return false;
    }
    if (static_cast<int64_t>(width) * height > std::numeric_limits<int>::max()) {
        UtilityFunctions::printerr("FastWFCWrapper: The output size ", width, " x ", height, " is too large");
        return false;
    }
    return true;
}

bool check_overlapping(const Array2D<::Color>& input, int out_width, int out_height, int pattern_size,
                       bool periodic_input, bool periodic_output, int symmetry) {
    if (pattern_size < 1) {
        UtilityFunctions::printerr("FastWFCWrapper: pattern_size is ", pattern_size, ", but it must be 1 or more");
        return false;
    }
    if (symmetry < 1 || symmetry > 8) {
        UtilityFunctions::printerr("FastWFCWrapper: symmetry is ", symmetry, ", but it must be from 1 to 8");
        return false;
    }
    if (input.width == 0 || input.height == 0) {
        UtilityFunctions::printerr("FastWFCWrapper: The input is empty");
        return false;
    }
    size_t size = static_cast<size_t>(pattern_size);
    if (!periodic_input && (input.width < size || input.height < size)) {
        UtilityFunctions::printerr("FastWFCWrapper: The input is smaller than pattern_size ", pattern_size,
                                   ". Use a larger input, a smaller pattern_size, or periodic_input");
        return false;
    }
    return check_output_size(out_width, out_height, periodic_output ? 1 : pattern_size);
}

} // namespace

void FastWFCWrapper::_bind_methods() {
    // Core generation method
    ClassDB::bind_method(D_METHOD("generate"), &FastWFCWrapper::generate);
    
    // Overlapping WFC methods
    ClassDB::bind_method(D_METHOD("initialize_overlapping_from_array", "color_array", "out_width", "out_height", "pattern_size", 
                                "periodic_input", "periodic_output", "ground", "symmetry", "seed"),
                        &FastWFCWrapper::initialize_overlapping_from_array, 
                        DEFVAL(false), DEFVAL(8), DEFVAL(-1));
    
    ClassDB::bind_method(D_METHOD("initialize_overlapping_from_path", "image_path", "out_width", "out_height", "pattern_size", 
                                 "periodic_input", "periodic_output", "ground", "symmetry", "seed"),
                         &FastWFCWrapper::initialize_overlapping_from_path, 
                         DEFVAL(false), DEFVAL(8), DEFVAL(-1));
    
    ClassDB::bind_method(D_METHOD("set_pattern_from_array", "color_array", "x", "y"),
                         &FastWFCWrapper::set_pattern_from_array);
    
    ClassDB::bind_method(D_METHOD("set_pattern_from_path", "pattern_path", "x", "y"),
                         &FastWFCWrapper::set_pattern_from_path);
    
    // Tiling WFC methods
    ClassDB::bind_method(D_METHOD("initialize_tiling", "tile_data", "adjacency_rules", 
                                 "width", "height", "periodic_output", "seed"),
                         &FastWFCWrapper::initialize_tiling,
                         DEFVAL(-1));
    
    ClassDB::bind_method(D_METHOD("set_tile", "tile_key", "orientation", "x", "y"),
                         &FastWFCWrapper::set_tile);
    
    // Output methods
    ClassDB::bind_method(D_METHOD("save_result_to_image", "path"),
                         &FastWFCWrapper::save_result_to_image);
    
    // Register enums
    BIND_ENUM_CONSTANT(TYPE_OVERLAPPING);
    BIND_ENUM_CONSTANT(TYPE_TILING);
}

FastWFCWrapper::FastWFCWrapper() : current_type(TYPE_OVERLAPPING) {
    wfc_instance = std::unique_ptr<OverlappingWFC<::Color>>(nullptr);
    last_result = std::optional<Array2D<::Color>>(std::nullopt);
}

FastWFCWrapper::~FastWFCWrapper() {
    // Smart pointers handle cleanup automatically
}

Array FastWFCWrapper::generate() {
    try {
        if (std::holds_alternative<std::unique_ptr<OverlappingWFC<::Color>>>(wfc_instance)) {
            auto& wfc = std::get<std::unique_ptr<OverlappingWFC<::Color>>>(wfc_instance);
            
            if (!wfc) {
                UtilityFunctions::printerr("FastWFCWrapper: Overlapping WFC instance not initialized");
                return Array();
            }
            
            auto result_opt = wfc->run();
            if (result_opt.has_value()) {
                last_result = result_opt;
                return array2D_to_godot_color_array(result_opt.value());
            } else {
                UtilityFunctions::printerr("FastWFCWrapper: Overlapping WFC generation failed");
                return Array();
            }
        }
        else if (std::holds_alternative<std::unique_ptr<TilingWFC<godot::Variant>>>(wfc_instance)) {
            auto& wfc = std::get<std::unique_ptr<TilingWFC<godot::Variant>>>(wfc_instance);
            
            if (!wfc) {
                UtilityFunctions::printerr("FastWFCWrapper: Tiling WFC instance not initialized");
                return Array();
            }

            auto result_opt = wfc->run();
            if (result_opt.has_value()) {
                last_result = result_opt;
                return convert_variant_result_to_godot_array(result_opt.value());
            } else {
                UtilityFunctions::printerr("FastWFCWrapper: Tiling WFC generation failed");
                return Array();
            }
        }
        
        UtilityFunctions::printerr("FastWFCWrapper: No WFC instance initialized");
        return Array();
        
    } catch (const std::exception& e) {
        UtilityFunctions::printerr(String("FastWFCWrapper: Exception during generation: ") + e.what());
        return Array();
    } catch (...) {
        UtilityFunctions::printerr("FastWFCWrapper: Unknown error during generation");
        return Array();
    }
}

void FastWFCWrapper::initialize_overlapping_from_array(const Array& color_array,
                                                     int out_width, int out_height, int pattern_size,
                                                     bool periodic_input, bool periodic_output,
                                                     bool ground, int symmetry, int seed) {
    reset(TYPE_OVERLAPPING);
    
    if (!check_grid(color_array, "color_array")) {
        return;
    }
    
    initialize_overlapping(godot_color_array_to_array2d(color_array), out_width, out_height, pattern_size,
                           periodic_input, periodic_output, ground, symmetry, seed);
}

void FastWFCWrapper::initialize_overlapping(const Array2D<::Color>& input, int out_width, int out_height,
                                            int pattern_size, bool periodic_input, bool periodic_output,
                                            bool ground, int symmetry, int seed) {
    if (!check_overlapping(input, out_width, out_height, pattern_size, periodic_input, periodic_output, symmetry)) {
        return;
    }
    
    // Configure WFC options
    OverlappingWFCOptions options = {
        periodic_input,
        periodic_output,
        static_cast<unsigned>(out_height),
        static_cast<unsigned>(out_width),
        static_cast<unsigned>(symmetry),
        ground,
        static_cast<unsigned>(pattern_size)
    };
    
    if (ground && !OverlappingWFC<::Color>::has_ground_pattern(input, options)) {
        UtilityFunctions::printerr("FastWFCWrapper: The input has no ground pattern. Use ground with periodic_input");
        return;
    }
    
    // Create WFC instance
    int actual_seed = (seed == -1) ? get_random_seed() : seed;
    wfc_instance = std::make_unique<OverlappingWFC<::Color>>(input, options, actual_seed);
}

void FastWFCWrapper::reset(WFCType type) {
    current_type = type;
    tile_keys.clear();
    if (type == TYPE_TILING) {
        wfc_instance = std::unique_ptr<TilingWFC<godot::Variant>>(nullptr);
    } else {
        wfc_instance = std::unique_ptr<OverlappingWFC<::Color>>(nullptr);
    }
}

void FastWFCWrapper::initialize_overlapping_from_path(const String& image_path, int out_width, int out_height, 
                                                    int pattern_size, bool periodic_input, bool periodic_output,
                                                    bool ground, int symmetry, int seed) {
    reset(TYPE_OVERLAPPING);
    
    std::string std_path = image_path.utf8().get_data();
    auto input_array_opt = read_image(std_path);
    
    if (!input_array_opt.has_value()) {
        UtilityFunctions::printerr(String("FastWFCWrapper: Failed to load image: ") + image_path);
        return;
    }
    
    initialize_overlapping(input_array_opt.value(), out_width, out_height, pattern_size,
                           periodic_input, periodic_output, ground, symmetry, seed);
}

bool FastWFCWrapper::set_pattern_from_array(const Array& color_array, int x, int y) {
    if (current_type != TYPE_OVERLAPPING) {
        UtilityFunctions::printerr("FastWFCWrapper: set_pattern_from_array only works with overlapping WFC");
        return false;
    }
    
    if (!std::holds_alternative<std::unique_ptr<OverlappingWFC<::Color>>>(wfc_instance)) {
        UtilityFunctions::printerr("FastWFCWrapper: Overlapping WFC not initialized");
        return false;
    }
    
    auto& wfc = std::get<std::unique_ptr<OverlappingWFC<::Color>>>(wfc_instance);
    if (!wfc) {
        UtilityFunctions::printerr("FastWFCWrapper: Overlapping WFC not initialized");
        return false;
    }
    
    if (!check_grid(color_array, "color_array")) {
        return false;
    }
    
    Array2D<::Color> pattern_array = godot_color_array_to_array2d(color_array);
    
    return wfc->set_pattern(pattern_array, static_cast<unsigned>(x), static_cast<unsigned>(y));
}

bool FastWFCWrapper::set_pattern_from_path(const String& pattern_path, int x, int y) {
    if (current_type != TYPE_OVERLAPPING) {
        UtilityFunctions::printerr("FastWFCWrapper: set_pattern_from_path only works with overlapping WFC");
        return false;
    }
    
    std::string std_path = pattern_path.utf8().get_data();
    auto pattern_array_opt = read_image(std_path);
    
    if (!pattern_array_opt.has_value()) {
        UtilityFunctions::printerr(String("FastWFCWrapper: Failed to load pattern: ") + pattern_path);
        return false;
    }
    
    if (std::holds_alternative<std::unique_ptr<OverlappingWFC<::Color>>>(wfc_instance)) {
        auto& wfc = std::get<std::unique_ptr<OverlappingWFC<::Color>>>(wfc_instance);
        
        if (!wfc) {
            UtilityFunctions::printerr("FastWFCWrapper: Overlapping WFC not initialized");
            return false;
        }
        
        return wfc->set_pattern(pattern_array_opt.value(), static_cast<unsigned>(x), static_cast<unsigned>(y));
    }
    
    return false;
}

void FastWFCWrapper::initialize_tiling(const Dictionary& tile_data, const Array& adjacency_rules,
                                        int width, int height, bool periodic_output, int seed) {
    reset(TYPE_TILING);
    
    if (tile_data.is_empty()) {
        UtilityFunctions::printerr("FastWFCWrapper: tile_data is empty");
        return;
    }
    if (!check_output_size(width, height, 1)) {
        return;
    }
    
    // Convert tile definitions to internal format
    std::vector<Tile<godot::Variant>> tiles;
    int tile_id = 0;
    int tile_size = 0;
    
    Array keys = tile_data.keys();
    for (int i = 0; i < keys.size(); i++) {
        String key = keys[i];
        if (tile_data[keys[i]].get_type() != Variant::DICTIONARY) {
            UtilityFunctions::printerr("FastWFCWrapper: The data of tile ", key, " must be a Dictionary");
            return;
        }
        Dictionary tile_info = tile_data[keys[i]];
        
        // Map tile key to numeric ID
        tile_keys.push_back(std::make_pair(key, tile_id++));
        
        // Parse symmetry type
        String sym_str = tile_info["symmetry"];
        Symmetry symmetry = Symmetry::X;
        if (sym_str == "I") symmetry = Symmetry::I;
        else if (sym_str == "L") symmetry = Symmetry::L;
        else if (sym_str == "T") symmetry = Symmetry::T;
        else if (sym_str == "backslash") symmetry = Symmetry::backslash;
        else if (sym_str == "P") symmetry = Symmetry::P;
        
        // Get tile weight
        double weight = tile_info.has("weight") ? static_cast<double>(tile_info["weight"]) : 1.0;
        if (!std::isfinite(weight) || weight <= 0.0) {
            UtilityFunctions::printerr("FastWFCWrapper: The weight of tile ", key, " is ", weight,
                                       ", but it must be more than 0");
            return;
        }
        
        // Convert tile content
        Variant content = tile_info.get("content", Variant());
        if (content.get_type() != Variant::ARRAY) {
            UtilityFunctions::printerr("FastWFCWrapper: The content of tile ", key, " must be a 2D array");
            return;
        }
        Array content_array = content;
        if (!check_grid(content_array, String("the content of tile ") + key)) {
            return;
        }
        int size = content_array.size();
        if (i == 0) {
            tile_size = size;
        }
        if (Array(content_array[0]).size() != size || size != tile_size) {
            UtilityFunctions::printerr("FastWFCWrapper: The content of each tile must be a square of the same size, but tile ",
                                       key, " is ", Array(content_array[0]).size(), " x ", size,
                                       " and the first tile has ", tile_size, " rows");
            return;
        }
        
        Array2D<godot::Variant> tile_array(size, size);
        for (int y = 0; y < size; y++) {
            Array row = content_array[y];
            for (int x = 0; x < size; x++) {
                tile_array.get(y, x) = godot::Variant(row[x]);
            }
        }
        tiles.push_back(Tile<godot::Variant>(tile_array, symmetry, weight));
    }
    
    // Convert adjacency rules to internal format
    std::vector<std::tuple<unsigned, unsigned, unsigned, unsigned>> neighbors;
    for (int i = 0; i < adjacency_rules.size(); i++) {
        Dictionary rule = adjacency_rules[i];
        
        String tile1_key = rule["tile1"];
        int64_t orientation1 = rule["orientation1"];
        String tile2_key = rule["tile2"];
        int64_t orientation2 = rule["orientation2"];
        
        // Look up tile IDs
        int tile1_id = find_tile_id(tile1_key);
        int tile2_id = find_tile_id(tile2_key);
        
        if (tile1_id >= 0 && tile2_id >= 0) {
            int64_t count1 = tiles[tile1_id].data.size();
            int64_t count2 = tiles[tile2_id].data.size();
            if (orientation1 < 0 || orientation1 >= count1 || orientation2 < 0 || orientation2 >= count2) {
                UtilityFunctions::printerr("FastWFCWrapper: Rule ", i, " uses ", tile1_key, " with orientation ", orientation1,
                                           " and ", tile2_key, " with orientation ", orientation2,
                                           ", but these tiles have ", count1, " and ", count2, " orientations");
                return;
            }
            neighbors.push_back(std::make_tuple(
                static_cast<unsigned>(tile1_id),
                static_cast<unsigned>(orientation1),
                static_cast<unsigned>(tile2_id),
                static_cast<unsigned>(orientation2)
            ));
        }
    }
    
    // Configure tiling options
    TilingWFCOptions options;
    options.periodic_output = periodic_output;
    
    // Create tiling WFC instance
    int actual_seed = (seed == -1) ? get_random_seed() : seed;
    wfc_instance = std::make_unique<TilingWFC<godot::Variant>>(
        tiles, neighbors, height, width, options, actual_seed);
}

bool FastWFCWrapper::set_tile(const String& tile_key, int orientation, int x, int y) {
    if (current_type != TYPE_TILING) {
        UtilityFunctions::printerr("FastWFCWrapper: set_tile only works with tiling WFC");
        return false;
    }
    
    if (std::holds_alternative<std::unique_ptr<TilingWFC<godot::Variant>>>(wfc_instance)) {
        auto& wfc = std::get<std::unique_ptr<TilingWFC<godot::Variant>>>(wfc_instance);
        
        if (!wfc) {
            UtilityFunctions::printerr("FastWFCWrapper: Tiling WFC not initialized");
            return false;
        }
        
        int tile_id = find_tile_id(tile_key);
        if (tile_id < 0) {
            UtilityFunctions::printerr(String("FastWFCWrapper: Unknown tile key: ") + tile_key);
            return false;
        }
        
        return wfc->set_tile(static_cast<unsigned>(tile_id), orientation, x, y);
    }
    
    return false;
}

bool FastWFCWrapper::save_result_to_image(const String& path) {
    std::string std_path = path.utf8().get_data();
    
    if (std::holds_alternative<std::optional<Array2D<::Color>>>(last_result)) {
        auto& result_opt = std::get<std::optional<Array2D<::Color>>>(last_result);
        
        if (result_opt.has_value()) {
            write_image_png(std_path, result_opt.value());
            return true;
        }
    }
    else if (std::holds_alternative<std::optional<Array2D<godot::Variant>>>(last_result)) {
        auto& result_opt = std::get<std::optional<Array2D<godot::Variant>>>(last_result);
        
        if (result_opt.has_value()) {
            const Array2D<godot::Variant>& variant_array = result_opt.value();
            Array2D<::Color> color_array(variant_array.height, variant_array.width);
            
            // Convert variants to colors for image export
            for (size_t y = 0; y < variant_array.height; y++) {
                for (size_t x = 0; x < variant_array.width; x++) {
                    godot::Variant var = variant_array.get(y, x);
                    ::Color color;
                    
                    if (var.get_type() == godot::Variant::COLOR) {
                        godot::Color godot_color = var;
                        color = {
                            static_cast<unsigned char>(godot_color.r * 255),
                            static_cast<unsigned char>(godot_color.g * 255),
                            static_cast<unsigned char>(godot_color.b * 255)
                        };
                    } else {
                        // Default color for non-color variants
                        color = {255, 0, 0};
                    }
                    
                    color_array.get(y, x) = color;
                }
            }
            
            write_image_png(std_path, color_array);
            return true;
        }
    }
    
    UtilityFunctions::printerr("FastWFCWrapper: No result available to save");
    return false;
}

Array2D<::Color> FastWFCWrapper::godot_color_array_to_array2d(const Array& color_array) {
    if (color_array.size() == 0) {
        return Array2D<::Color>(0, 0);
    }
    
    int height = color_array.size();
    Array first_row = color_array[0];
    int width = first_row.size();
    
    Array2D<::Color> result(height, width);
    
    for (int y = 0; y < height; y++) {
        Array row = color_array[y];
        for (int x = 0; x < width && x < row.size(); x++) {
            godot::Color godot_color = row[x];
            ::Color color = {
                static_cast<unsigned char>(godot_color.r * 255),
                static_cast<unsigned char>(godot_color.g * 255),
                static_cast<unsigned char>(godot_color.b * 255)
            };
            result.get(y, x) = color;
        }
    }
    
    return result;
}

Array FastWFCWrapper::array2D_to_godot_color_array(const Array2D<::Color>& result) {
    Array output_array;
    
    for (size_t y = 0; y < result.height; y++) {
        Array row;
        for (size_t x = 0; x < result.width; x++) {
            const ::Color& color = result.get(y, x);
            godot::Color godot_color(
                color.r / 255.0f,
                color.g / 255.0f,
                color.b / 255.0f
            );
            row.append(godot_color);
        }
        output_array.append(row);
    }
    
    return output_array;
}

Array FastWFCWrapper::convert_variant_result_to_godot_array(const Array2D<godot::Variant>& result) {
    Array output_array;
    
    for (size_t y = 0; y < result.height; y++) {
        Array row;
        for (size_t x = 0; x < result.width; x++) {
            row.append(result.get(y, x));
        }
        output_array.append(row);
    }
    
    return output_array;
}

int FastWFCWrapper::find_tile_id(const String& key) const {
    auto it = std::find_if(tile_keys.begin(), tile_keys.end(),
                         [&key](const std::pair<String, int>& pair) {
                             return pair.first == key;
                         });
    
    return (it != tile_keys.end()) ? it->second : -1;
}