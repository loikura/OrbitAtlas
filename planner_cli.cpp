#include "orbitatlas/planner.hpp"
#include "orbitatlas/repack.hpp"
#include "vendor/json.hpp"
#include "vendor/lodepng.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

using Json = nlohmann::json;
using orbitatlas::Rows;
namespace fs = std::filesystem;

int integer(const Json& value, int lo, int hi) {
    if (!value.is_number_integer() || value < lo || value > hi)
        throw std::invalid_argument("integer outside accepted range");
    return value.get<int>();
}

Json place(const Json& request) {
    if (!request.is_object()) throw std::invalid_argument("expected JSON object");
    const auto board = request.at("board").get<Rows>(), mask = request.at("item").get<Rows>();
    int slack = integer(request.value("slack", Json(0)), 0, 64);
    std::vector<orbitatlas::Forecast> future;
    auto entries = request.value("future", Json::array());
    if (!entries.is_array() || entries.size() > 16) throw std::invalid_argument("expected up to 16 future items");
    for (const auto& e : entries)
        future.push_back({e.at("mask").get<Rows>(), integer(e.value("weight", Json(1)), 1, 1000000)});
    auto plan = orbitatlas::plan(board, mask, slack, future);
    if (!plan) return {{"status","no_fit"}};
    const auto& p = *plan;
    return {{"status","placed"}, {"x",p.x}, {"y",p.y}, {"board",p.board},
            {"used_height",p.used_height}, {"minimum_height",p.minimum_height},
            {"horizon",p.horizon}, {"forecast_score",p.forecast_score},
            {"largest_empty_rectangle",p.largest_empty_rectangle}, {"future_fits",p.future_fits}};
}

Json rearrange(const Json& req) {
    auto entries=req.at("items");
    if (!entries.is_array()) throw std::invalid_argument("items must be an array");
    std::vector<orbitatlas::ExistingItem> items;
    for (const auto& e:entries)
        items.push_back({e.at("id").get<std::string>(),e.at("mask").get<Rows>(),
                         {integer(e.at("x"),0,63),integer(e.at("y"),0,63)}});
    auto result=orbitatlas::repack(req.at("fixed").get<Rows>(),items,
                                   integer(req.value("budget",Json(0)),0,2147483647));
    auto rect=[](orbitatlas::EmptyRect r)->Json {
        return {{"x",r.x},{"y",r.y},{"width",r.width},{"height",r.height},{"area",r.area()}};
    };
    Json positions=Json::array();
    for (size_t i=0;i<items.size();++i)
        positions.push_back({{"id",items[i].id},{"x",result.positions[i].x},{"y",result.positions[i].y}});
    return {{"status","repacked"},{"optimal",result.optimal},{"examined",result.examined},
            {"before",rect(result.before)},{"after",rect(result.after)},
            {"positions",positions},{"board",result.board}};
}

// Conservatively occupy a cell if any source pixel in it has nonzero alpha.
Json png_mask(const fs::path& path, int cell) {
    if (fs::file_size(path) > 128ULL*1024*1024) throw std::invalid_argument("PNG too large");
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open PNG");
    std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file), {}}, pixels;
    lodepng::State state;
    unsigned w=0, h=0;
    unsigned error = lodepng_inspect(&w, &h, &state, bytes.data(), bytes.size());
    if (error) throw std::runtime_error(lodepng_error_text(error));
    if (std::uint64_t(w)*h > 32ULL*1024*1024 || w > 64U*cell || h > 64U*cell)
        throw std::invalid_argument("image exceeds pixel budget or grid limit; check cell size");
    error = lodepng::decode(pixels, w, h, bytes);
    if (error) throw std::runtime_error(lodepng_error_text(error));
    Rows grid((h+cell-1)/cell, std::string((w+cell-1)/cell, '.'));
    int left = 64, top = 64, right = -1, bottom = -1;
    for (unsigned y=0; y<h; ++y) for (unsigned x=0; x<w; ++x) {
        if (!pixels[(size_t(y)*w+x)*4+3]) continue;
        int col = x/cell, row = y/cell;
        grid[row][col] = '#';
        left = std::min(left,col); right = std::max(right,col);
        top = std::min(top,row); bottom = std::max(bottom,row);
    }
    if (right < 0) throw std::invalid_argument("PNG is fully transparent");
    Rows trimmed;
    for (int y=top; y<=bottom; ++y) trimmed.push_back(grid[y].substr(left,right-left+1));
    return {{"mask",trimmed},{"offset_x_cells",left},{"offset_y_cells",top},{"cell_px",cell}};
}

int main(int argc, char** argv) {
    try {
        Json result;
        if (argc == 1) {
            const auto req=Json::parse(std::cin);
            auto op=req.value("op",std::string("place"));
            if (op=="repack") result=rearrange(req);
            else if (op=="place") result=place(req);
            else throw std::invalid_argument("unknown op");
        }
        else if (argc == 4 && std::string(argv[1]) == "mask") {
            int cell = integer(Json::parse(argv[3]), 1, 65536);
#ifdef _WIN32
            auto wide = CommandLineToArgvW(GetCommandLineW(), &argc);
            if (!wide) throw std::runtime_error("cannot read path");
            fs::path path(wide[2]);
            LocalFree(wide);
#else
            fs::path path(argv[2]);
#endif
            result = png_mask(path, cell);
        } else throw std::invalid_argument("usage: orbit-plan < request.json | orbit-plan mask IMAGE.png CELL_PX");
        std::cout << result.dump() << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cout << Json({{"status","error"},{"error",e.what()}}).dump(-1,' ',false,Json::error_handler_t::replace) << '\n';
        return 2;
    }
}
