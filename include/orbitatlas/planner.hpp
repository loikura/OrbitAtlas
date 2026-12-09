#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace orbitatlas {

using Rows = std::vector<std::string>;
using Bits = std::uint64_t;
struct EmptyRect {
    int x=0, y=0, width=0, height=0;
    int area() const { return width*height; }
};

namespace detail {
struct Grid {
    int width, height;
    std::array<Bits, 64> rows{};
};

inline Grid parse(const Rows& rows, bool tight) {
    if (rows.empty() || rows.size() > 64 || rows.front().empty() || rows.front().size() > 64)
        throw std::invalid_argument("grid dimensions must be 1..64");
    Grid g{int(rows.front().size()), int(rows.size())};
    Bits columns = 0;
    for (int y = 0; y < g.height; ++y) {
        if (int(rows[y].size()) != g.width) throw std::invalid_argument("ragged grid");
        for (int x = 0; x < g.width; ++x) {
            if (rows[y][x] == '#') g.rows[y] |= Bits{1} << x;
            else if (rows[y][x] != '.') throw std::invalid_argument("expected # or .");
        }
        columns |= g.rows[y];
    }
    if (tight && (!g.rows[0] || !g.rows[g.height-1] || !(columns & 1) ||
                  !(columns & (Bits{1} << (g.width-1)))))
        throw std::invalid_argument("remove empty outer rows and columns from item");
    return g;
}

inline bool fits(const Grid& board, const Grid& item, int x, int y) {
    for (int i = 0; i < item.height; ++i)
        if (board.rows[y+i] & (item.rows[i] << x)) return false;
    return true;
}

inline int used_height(const Grid& board) {
    int h = board.height;
    while (h && !board.rows[h-1]) --h;
    return h;
}

// Largest empty rectangle via one monotonic histogram stack per grid row.
inline EmptyRect empty_rectangle(const Grid& grid, int horizon) {
    std::array<int, 65> bars{}, stack{};
    EmptyRect best;
    for (int y = 0; y < horizon; ++y) {
        int top = 0;
        for (int x = 0; x <= grid.width; ++x) {
            if (x < grid.width)
                bars[x] = (grid.rows[y] & (Bits{1} << x)) ? 0 : bars[x]+1;
            while (top && bars[stack[top-1]] > bars[x]) {
                int h = bars[stack[--top]];
                int left = top ? stack[top-1] + 1 : 0;
                if (h*(x-left) > best.area()) best = {left, y+1-h, x-left, h};
            }
            stack[top++] = x;
        }
    }
    return best;
}
inline int free_rectangle(const Grid& grid, int horizon) {
    return empty_rectangle(grid, horizon).area();
}
}  // namespace detail

struct Forecast {
    Rows mask;
    int weight = 1;
};
struct Plan {
    int x, y, used_height, minimum_height, horizon;
    int forecast_score, largest_empty_rectangle;
    std::vector<bool> future_fits;
    Rows board;
};

// Enumerate translations only. Forecast entries are alternative next arrivals.
inline std::optional<Plan> plan(const Rows& board_rows, const Rows& mask,
                                int slack = 0, const std::vector<Forecast>& future = {}) {
    using namespace detail;
    const Grid board = parse(board_rows, false), item = parse(mask, true);
    if (slack < 0 || slack > 64 || future.size() > 16)
        throw std::invalid_argument("slack must be 0..64, forecast count at most 16");
    struct Probe { Grid shape; int weight; std::vector<std::pair<int,int>> origins; };
    std::vector<Probe> probes;
    for (const auto& f : future) {
        if (f.weight < 1 || f.weight > 1000000) throw std::invalid_argument("weight must be 1..1000000");
        probes.push_back({parse(f.mask, true), f.weight, {}});
    }
    int base = used_height(board);
    std::vector<std::pair<int,int>> candidates;
    int minimum = board.height+1;
    for (int y = 0; y+item.height <= board.height; ++y) {
        for (int x = 0; x+item.width <= board.width; ++x) {
            if (!fits(board, item, x, y)) continue;
            minimum = std::min(minimum, std::max(base, y+item.height));
            candidates.emplace_back(x, y);
        }
    }
    if (candidates.empty()) return std::nullopt;
    const int horizon = std::min(board.height, minimum+slack);
    for (auto& p : probes)
        for (int y = 0; y+p.shape.height <= horizon; ++y)
            for (int x = 0; x+p.shape.width <= board.width; ++x)
                if (fits(board, p.shape, x, y)) p.origins.emplace_back(x, y);

    std::optional<Plan> best;
    std::tuple<int,int,int> best_rank;
    for (auto [x,y] : candidates) {
        const int height = std::max(base, y+item.height);
        if (height > horizon) continue;
        Grid placed = board;
        for (int i = 0; i < item.height; ++i) placed.rows[y+i] |= item.rows[i] << x;
        std::vector<bool> future_fits;
        int score = 0;
        for (const auto& p : probes) {
            const bool ok = std::any_of(p.origins.begin(), p.origins.end(), [&](auto pos) {
                return fits(placed, p.shape, pos.first, pos.second);
            });
            future_fits.push_back(ok);
            if (ok) score += p.weight;
        }
        if (best && score < best->forecast_score) continue;
        int rectangle = free_rectangle(placed, horizon);
        auto rank = std::make_tuple(score, rectangle, -height);
        if (!best || rank > best_rank) {
            best_rank = rank;
            best = Plan{x, y, height, minimum, horizon, score, rectangle, future_fits, {}};
        }
    }
    best->board = board_rows;
    for (int y = 0; y < item.height; ++y)
        for (int x = 0; x < item.width; ++x)
            if (mask[y][x] == '#') best->board[best->y+y][best->x+x] = '#';
    return best;
}
}  // namespace orbitatlas
