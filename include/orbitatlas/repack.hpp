#pragma once
#include "planner.hpp"
#include <numeric>
#include <set>

namespace orbitatlas {
struct Position { int x, y; };
struct ExistingItem { std::string id; Rows mask; Position position; };
struct RepackResult {
    EmptyRect before, after;
    std::vector<Position> positions; // Same order as the caller's items.
    Rows board;
    std::uint64_t examined=0;
    bool optimal=true;
};

// Fixed cells and movable item footprints are given separately.
// A zero budget requests an exact result. The incumbent is always feasible.
inline RepackResult repack(const Rows& fixed, const std::vector<ExistingItem>& items,
                           std::uint64_t budget=0) {
    using namespace detail;
    const Grid base=parse(fixed,false);
    Grid initial=base;
    std::vector<Grid> shapes;
    std::vector<int> areas;
    std::set<std::string> ids;
    RepackResult out;
    auto stamp=[](Grid& board, const Grid& shape, Position p) {
        for (int row=0; row<shape.height; ++row)
            board.rows[p.y+row] |= shape.rows[row] << p.x;
    };
    int free_cells=0;
    for (const auto& row:fixed) free_cells+=int(std::count(row.begin(),row.end(),'.'));
    for (const auto& item:items) {
        if (item.id.empty() || !ids.insert(item.id).second) throw std::invalid_argument("item IDs must be unique and nonempty");
        Grid shape=parse(item.mask,true);
        auto p=item.position;
        if (p.x<0 || p.y<0 || p.x>base.width-shape.width || p.y>base.height-shape.height ||
            !fits(initial,shape,p.x,p.y)) throw std::invalid_argument("invalid initial placement: "+item.id);
        stamp(initial,shape,p);
        int area=0;
        for (const auto& row:item.mask) area+=int(std::count(row.begin(),row.end(),'#'));
        free_cells-=area;
        shapes.push_back(shape);
        areas.push_back(area);
        out.positions.push_back(p);
    }
    out.before=out.after=empty_rectangle(initial,base.height);
    // A rectangle must fit both board dimensions and the remaining cell count.
    int upper=0;
    for (int w=1; w<=base.width; ++w)
        upper=std::max(upper,w*std::min(base.height,free_cells/w));
    upper=std::min(upper,free_rectangle(base,base.height));
    std::vector<size_t> order(items.size());
    std::iota(order.begin(),order.end(),size_t{0});
    std::stable_sort(order.begin(),order.end(),[&](size_t a,size_t b){return areas[a]>areas[b];});
    struct Frame { Grid grid; int next=0; };
    std::vector<Frame> stack{{base}};
    auto positions=out.positions;
    while (!stack.empty() && out.after.area()<upper) {
        const size_t depth=stack.size()-1;
        const size_t idx=order.at(depth);
        const auto& shape=shapes[idx];
        auto& frame=stack.back();
        const int columns=base.width-shape.width+1;
        if (frame.next==columns*(base.height-shape.height+1)) {
            stack.pop_back();
            continue;
        }
        if (budget && out.examined>=budget) {out.optimal=false;break;}
        ++out.examined;
        const int slot=frame.next++;
        Position p{slot%columns,slot/columns};
        if (!fits(frame.grid,shape,p.x,p.y)) continue;
        auto candidate=frame.grid;
        stamp(candidate,shape,p);
        const auto empty=empty_rectangle(candidate,base.height);
        if (empty.area()<=out.after.area()) continue;
        positions[idx]=p;
        if (depth+1==items.size()) {
            out.after=empty;
            out.positions=positions;
        } else stack.push_back({candidate});
    }
    out.board=fixed;
    for (size_t i=0;i<items.size();++i) {
        const auto p=out.positions[i];
        for (int y=0;y<shapes[i].height;++y)
            for (int x=0;x<shapes[i].width;++x)
                if (items[i].mask[y][x]=='#') out.board[p.y+y][p.x+x]='#';
    }
    return out;
}
}
