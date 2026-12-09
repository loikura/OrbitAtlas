#pragma once
#include <algorithm>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace atlas {
struct Rect { int x, y, w, h; };
struct Size { int w, h; };
struct Layout {
    std::vector<Rect> slots;
    int height = 0;
};

inline bool contains(Rect a, Rect b) {
    return a.x <= b.x && a.y <= b.y &&
           a.x + a.w >= b.x + b.w && a.y + a.h >= b.y + b.h;
}

// Free rectangles may overlap each other, but must exclude every used slot.
inline void subtract(std::vector<Rect>& free, Rect used) {
    std::vector<Rect> pieces;
    for (auto r : free) {
        int right = r.x + r.w, bottom = r.y + r.h;
        int ur = used.x + used.w, ub = used.y + used.h;
        if (ur <= r.x || right <= used.x || ub <= r.y || bottom <= used.y) {
            pieces.push_back(r);
            continue;
        }
        if (used.x > r.x) pieces.push_back({r.x, r.y, used.x-r.x, r.h});
        if (ur < right) pieces.push_back({ur, r.y, right-ur, r.h});
        if (used.y > r.y) pieces.push_back({r.x, r.y, r.w, used.y-r.y});
        if (ub < bottom) pieces.push_back({r.x, ub, r.w, bottom-ub});
    }
    free.clear();
    for (size_t i = 0; i < pieces.size(); ++i) {
        bool redundant = false;
        for (size_t j = 0; j < pieces.size(); ++j) {
            if (i != j && contains(pieces[j], pieces[i]) &&
                (j < i || !contains(pieces[i], pieces[j]))) {
                redundant = true;
                break;
            }
        }
        if (!redundant) free.push_back(pieces[i]);
    }
}

// Both methods receive the same order and a width that fits every padded item.
inline Layout shelf(int width, const std::vector<Size>& items) {
    Layout out;
    int x = 0, y = 0;
    for (auto s : items) {
        if (x + s.w > width) { x = 0; y = out.height; }
        out.slots.push_back({x, y, s.w, s.h});
        out.height = std::max(out.height, y + s.h);
        x += s.w;
    }
    return out;
}

inline Layout maxrects(int width, const std::vector<Size>& items) {
    int upper = 0;
    for (auto s : items) upper += s.h;
    std::vector<Rect> free{{0, 0, width, upper}};
    Layout out;
    for (auto s : items) {
        const Rect* best = nullptr;
        for (const auto& r : free) {
            if (s.w > r.w || s.h > r.h) continue;
            if (!best || std::tie(r.y, r.x) < std::tie(best->y, best->x)) best = &r;
        }
        if (!best) throw std::logic_error("No free rectangle for item");
        Rect slot{best->x, best->y, s.w, s.h};
        subtract(free, slot);
        out.slots.push_back(slot);
        out.height = std::max(out.height, slot.y + slot.h);
    }
    return out;
}
}
