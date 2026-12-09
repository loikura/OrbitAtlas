#include "orbitatlas/repack.hpp"
#include <iostream>
#include <random>

using namespace orbitatlas;
void check(bool ok) { if (!ok) throw std::logic_error("repack regression"); }

bool place(Rows& b,const Rows& mask,Position p) {
    if (p.y<0 || p.x<0 || p.y+mask.size()>b.size() || p.x+mask[0].size()>b[0].size()) return false;
    for (size_t y=0;y<mask.size();++y) for (size_t x=0;x<mask[y].size();++x) {
        if (mask[y][x]!='#') continue;
        if (b[p.y+y][p.x+x]=='#') return false;
        b[p.y+y][p.x+x]='#';
    }
    return true;
}
int oracle(const Rows& b,const std::vector<ExistingItem>& items,size_t i) {
    int best=0;
    if (i==items.size()) {
        for (size_t top=0;top<b.size();++top) for (size_t x=0;x<b[0].size();++x) {
            size_t width=b[0].size()-x;
            for (size_t y=top;y<b.size();++y) {
                size_t run=0;
                while (run<width && b[y][x+run]=='.') ++run;
                width=run;
                best=std::max(best,int(width*(y-top+1)));
            }
        }
        return best;
    }
    for (int y=0;y<int(b.size());++y) for (int x=0;x<int(b[0].size());++x) {
        auto next=b;
        if (place(next,items[i].mask,{x,y})) best=std::max(best,oracle(next,items,i+1));
    }
    return best;
}
int main() {
    std::mt19937 rng(912);
    std::vector<Rows> masks={{"#"},{"##"},{"#","#"},{"#.","##"},{"##","##"}};
    for (int trial=0;trial<180;++trial) {
        Rows fixed(3+rng()%2,std::string(3+rng()%2,'.'));
        fixed[rng()%fixed.size()][rng()%fixed[0].size()]='#';
        Rows occupied=fixed;
        std::vector<ExistingItem> items;
        for (int n=0;n<3;++n) {
            const auto& mask=masks[rng()%masks.size()];
            Position p{int(rng()%fixed[0].size()),int(rng()%fixed.size())};
            auto next=occupied;
            if (place(next,mask,p)) {
                items.push_back({std::to_string(n),mask,p});
                occupied=next;
            }
        }
        auto exact=repack(fixed,items);
        check(exact.optimal && exact.before.area()==oracle(occupied,{},0));
        check(exact.after.area()==oracle(fixed,items,0));
        for (const auto& r:{exact,repack(fixed,items,1)}) {
            Rows replay=fixed;
            for (size_t i=0;i<items.size();++i) check(place(replay,items[i].mask,r.positions[i]));
            check(replay==r.board && r.after.area()==oracle(replay,{},0));
            check(r.after.area()>=r.before.area());
            for (int y=r.after.y;y<r.after.y+r.after.height;++y)
                for (int x=r.after.x;x<r.after.x+r.after.width;++x) check(replay.at(y).at(x)=='.');
        }
    }
    Rows field(4,std::string(6,'.'));
    std::vector<ExistingItem> items={{"crate",{"##","##"},{2,1}},{"elbow",{"#.","##"},{0,1}},{"rod",{"#","#"},{5,0}}};
    check(!repack(field,items,1).optimal);
    items[1].position=items[0].position;
    try {repack(field,items);check(false);} catch(const std::invalid_argument&) {}
    std::cout<<"Repacking matched 180 exhaustive cases\n";
}
