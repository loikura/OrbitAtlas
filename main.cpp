#include "packing.hpp"
#include "vendor/lodepng.h"
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace fs = std::filesystem;
constexpr int padding = 1;
constexpr unsigned long long pixel_limit = 32ULL * 1024 * 1024;
using Bytes = std::vector<unsigned char>;
struct Sprite { std::string name; int w, h; Bytes pixels; };

void check_png(unsigned error, const fs::path& path) {
    if (error) throw std::runtime_error(path.u8string() + ": " + lodepng_error_text(error));
}

std::vector<Sprite> load(const fs::path& folder, int width) {
    std::vector<Sprite> sprites;
    unsigned long long total = 0;
    for (const auto& entry : fs::directory_iterator(folder)) {
        const auto& path = entry.path();
        auto ext = path.extension().u8string();
        for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
        if (ext != ".png" || !entry.is_regular_file()) continue;
        if (sprites.size() >= 1024 || fs::file_size(path) > 128ULL*1024*1024)
            throw std::runtime_error("Input limit exceeded");
        std::ifstream file(path, std::ios::binary);
        if (!file) throw std::runtime_error("Cannot open " + path.u8string());
        Bytes encoded{std::istreambuf_iterator<char>(file), {}};
        unsigned w, h;
        lodepng::State state;
        check_png(lodepng_inspect(&w, &h, &state, encoded.data(), encoded.size()), path);
        total += static_cast<unsigned long long>(w) * h;
        if (w > unsigned(width-2*padding) || h > 16384 || total > pixel_limit)
            throw std::runtime_error("Input exceeds atlas width or pixel budget: " + path.u8string());
        Bytes rgba;
        check_png(lodepng::decode(rgba, w, h, encoded), path);
        sprites.push_back({path.filename().u8string(), int(w), int(h), std::move(rgba)});
    }
    if (sprites.empty()) throw std::runtime_error("Input folder contains no PNG files");
    std::sort(sprites.begin(), sprites.end(), [](const Sprite& a, const Sprite& b) {
        if (a.h != b.h) return a.h > b.h;
        if (a.w != b.w) return a.w > b.w;
        return a.name < b.name;
    });
    return sprites;
}

std::string csv_name(const std::string& name) {
    std::string value = "\"";
    for (char c : name) {
        if (c == '"') value += '"';
        value += c;
    }
    return value + '"';
}

void save(const fs::path& output, int width, const std::vector<Sprite>& sprites,
          const atlas::Layout& layout) {
    if (static_cast<unsigned long long>(width) * layout.height > pixel_limit)
        throw std::runtime_error("Output exceeds 32 megapixel budget");
    Bytes image(size_t(width) * layout.height * 4, 0);
    std::string csv = "name,x,y,width,height\n";
    for (size_t i = 0; i < sprites.size(); ++i) {
        const auto& s = sprites[i];
        int x = layout.slots[i].x + padding, y = layout.slots[i].y + padding;
        for (int row = 0; row < s.h; ++row) {
            auto dest = image.begin() + (size_t(y+row)*width + x)*4;
            std::copy_n(s.pixels.begin()+size_t(row)*s.w*4, s.w*4, dest);
        }
        csv += csv_name(s.name) + "," + std::to_string(x) + "," + std::to_string(y) +
               "," + std::to_string(s.w) + "," + std::to_string(s.h) + "\n";
    }
    Bytes encoded;
    check_png(lodepng::encode(encoded, image, width, layout.height), output / "atlas.png");
    if (!fs::create_directory(output)) throw std::runtime_error("Choose a new output directory");
    std::ofstream png, index;
    png.exceptions(std::ios::failbit | std::ios::badbit);
    index.exceptions(std::ios::failbit | std::ios::badbit);
    png.open(output / "atlas.png", std::ios::binary);
    png.write(reinterpret_cast<const char*>(encoded.data()), encoded.size());
    png.close();
    index.open(output / "sprites.csv", std::ios::binary);
    index << csv;
    index.close();
}

int run(const std::vector<std::string>& args) {
    if (args.size() != 4) {
        std::cerr << "Usage: OrbitAtlas INPUT_FOLDER NEW_OUTPUT_FOLDER WIDTH\n";
        return 2;
    }
    int width = 0;
    const auto& arg = args[3];
    auto result = std::from_chars(arg.data(), arg.data()+arg.size(), width);
    if (result.ec != std::errc{} || result.ptr != arg.data()+arg.size() || width < 3 || width > 16384)
        throw std::runtime_error("Width must be an integer between 3 and 16384");
    const auto sprites = load(fs::u8path(args[1]), width);
    std::vector<atlas::Size> sizes;
    long long pixels = 0;
    for (const auto& s : sprites) {
        sizes.push_back({s.w+2*padding, s.h+2*padding});
        pixels += static_cast<long long>(s.w)*s.h;
    }
    auto shelf = atlas::shelf(width, sizes), packed = atlas::maxrects(width, sizes);
    bool use_packed = packed.height < shelf.height;
    save(fs::u8path(args[2]), width, sprites, use_packed ? packed : shelf);
    std::cout << std::fixed << std::setprecision(2);
    auto report = [&](const char* name, int height) {
        std::cout << name << ": " << width << " x " << height << ", utilization "
                  << 100.0*pixels/(double(width)*height) << "%\n";
    };
    report("Shelf", shelf.height);
    report("MaxRects", packed.height);
    std::cout << "Exported " << sprites.size() << " sprites using "
              << (use_packed ? "MaxRects" : "Shelf") << "\n";
    return 0;
}

int main(int argc, char** argv) {
    try {
        std::vector<std::string> args;
#ifdef _WIN32
        auto wide = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (!wide) throw std::runtime_error("Cannot read command line");
        for (int i = 0; i < argc; ++i) args.push_back(fs::path(wide[i]).u8string());
        LocalFree(wide);
#else
        args.assign(argv, argv+argc);
#endif
        return run(args);
    } catch (const std::exception& e) {
        std::cerr << "OrbitAtlas: " << e.what() << "\n";
        return 1;
    }
}
