#include "../packing.hpp"
#include <iostream>
#include <random>

void verify(int width, const std::vector<atlas::Size>& items, const atlas::Layout& layout) {
    if (items.size() != layout.slots.size()) throw std::logic_error("missing item");
    int height = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        auto a = layout.slots[i];
        if (a.w != items[i].w || a.h != items[i].h || a.x < 0 || a.y < 0 ||
            a.x + a.w > width) throw std::logic_error("invalid placement");
        height = std::max(height, a.y+a.h);
        for (size_t j = 0; j < i; ++j) {
            auto b = layout.slots[j];
            if (a.x < b.x+b.w && b.x < a.x+a.w && a.y < b.y+b.h && b.y < a.y+a.h)
                throw std::logic_error("overlap");
        }
    }
    if (height != layout.height) throw std::logic_error("wrong height");
}

int main() {
    std::mt19937 random(1977);
    for (int trial = 0; trial < 1000; ++trial) {
        int width = 1 + random()%128;
        int count = random()%41;
        std::vector<atlas::Size> items;
        for (int i = 0; i < count; ++i)
            items.push_back({1+int(random()%width), 1+int(random()%64)});
        verify(width, items, atlas::shelf(width, items));
        verify(width, items, atlas::maxrects(width, items));
    }
    std::cout << "1000 seeded cases passed for both layouts\n";
}
