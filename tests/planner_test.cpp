#include "orbitatlas/planner.hpp"
#include <iostream>
#include <random>

using orbitatlas::Rows;
void check(bool ok) { if (!ok) throw std::logic_error("planner regression"); }

// Deliberately use individual cells and enumerate every empty rectangle here.
// This is independent of the bit operations and histogram stack in the library.
bool stamp(Rows& board, const Rows& shape, int x, int y) {
    if (y+shape.size() > board.size() || x+shape[0].size() > board[0].size()) return false;
    for (size_t j=0; j<shape.size(); ++j) for (size_t i=0; i<shape[j].size(); ++i) {
        if (shape[j][i] == '.') continue;
        if (board[y+j][x+i] == '#') return false;
        board[y+j][x+i] = '#';
    }
    return true;
}
int rectangle(const Rows& b) {
    int largest = 0;
    for (size_t y=0; y<b.size(); ++y) for (size_t x=0; x<b[0].size(); ++x) {
        size_t width = b[0].size()-x;
        for (size_t end=y; end<b.size(); ++end) {
            size_t run = 0;
            while (run<width && b[end][x+run]=='.') ++run;
            width = run;
            largest = std::max(largest,int(width*(end-y+1)));
        }
    }
    return largest;
}
void oracle_test() {
    std::mt19937 rng(4103);
    const std::vector<Rows> masks{{"#"}, {"##"}, {"#.","##"}, {".#","##"}, {"##","##"}};
    for (int trial=0; trial<1000; ++trial) {
        int w=1+rng()%6, h=1+rng()%6, slack=rng()%4;
        Rows board(h,std::string(w,'.'));
        for (auto& row: board) for (char& c: row) if (rng()%5==0) c='#';
        auto item=masks[rng()%masks.size()], future=masks[rng()%masks.size()];
        auto actual=orbitatlas::plan(board,item,slack,{{future,3}});
        int minimum=h+1;
        struct Option {int x,y,used; Rows board;};
        std::vector<Option> opts;
        for (int y=0; y<h; ++y) for (int x=0; x<w; ++x) {
            Rows next=board;
            if (!stamp(next,item,x,y)) continue;
            int used=h;
            while (used && next[used-1].find('#')==std::string::npos) --used;
            minimum=std::min(minimum,used);
            opts.push_back({x,y,used,next});
        }
        check(bool(actual)==!opts.empty());
        if (!actual) continue;
        int horizon=std::min(h,minimum+slack);
        check(actual->minimum_height==minimum && actual->horizon==horizon);
        std::tuple<int,int,int> best{-1,-1,-h};
        const Option* chosen=nullptr;
        for (const auto& o: opts) {
            if (o.used>horizon) continue;
            Rows visible(o.board.begin(),o.board.begin()+horizon);
            bool fit=false;
            for (int y=0; y<horizon && !fit; ++y) for (int x=0; x<w && !fit; ++x) {
                Rows next=visible;
                fit=stamp(next,future,x,y);
            }
            auto rank=std::make_tuple(fit?3:0,rectangle(visible),-o.used);
            if (rank>best) {best=rank; chosen=&o;}
        }
        check(chosen && actual->x==chosen->x && actual->y==chosen->y && actual->board==chosen->board);
        check(best==std::make_tuple(actual->forecast_score,actual->largest_empty_rectangle,-actual->used_height));
    }
}
int main() {
    Rows board{"##.#.",".#..#",".....","....."}, item{"#.","##"};
    std::vector<orbitatlas::Forecast> future{{{"##","##"},1}};
    auto tight=orbitatlas::plan(board,item,0,future), roomy=orbitatlas::plan(board,item,1,future);
    check(tight && tight->used_height==2 && tight->forecast_score==0);
    check(roomy && roomy->used_height==3 && roomy->forecast_score==1);
    auto next=orbitatlas::plan(roomy->board,future[0].mask);
    check(next && next->used_height==3);
    auto edge=orbitatlas::plan({std::string(63,'#')+"."},{"#"});
    check(edge && edge->x==63);
    check(!orbitatlas::plan({"##"},{"#"}));
    oracle_test();
    std::cout<<"1000 oracle comparisons and boundary cases passed\n";
}
