# OrbitAtlas

C++17 异形背包布局库与 PNG 图集工具。在背包已有物品的位置固定时，为新物品选择一个落点。你可以给布局多一行的预算，指定下一件可能到来的物品，让算法比较眼前高度和剩余空间的用途。

## 固定空间重排

`op: "repack"` 允许所有已有物品平移，最大化一个连续、轴对齐的空矩形。下面是一个 6 × 4 的实际运行结果。C 是箱子，L 是弯形物品，R 是短杆。

```text
重排前    重排后
.....R    CCL.R.
L.CC.R    CCLLR.
LLCC..    ......
......    ......
```

两种布局都剩 15 格。最大空矩形从 6 × 1 扩大到 6 × 2；12 格是这个示例的全局最优解。

```powershell
Get-Content -Raw .\example\repack.json | .\orbit-plan.exe
```

[完整示例](example/repack.json) 中，`fixed` 给出固定障碍和背包容量，各物品分别提供唯一 ID、掩码和初始 x/y。最大 64 × 64 格，保持物品形状和朝向。返回值含各 ID 的新坐标、最终占用网格及重排前后空矩形的位置、尺寸与面积。C++ 调用方包含 [repack.hpp](include/orbitatlas/repack.hpp)，调用 `orbitatlas::repack(fixed, items, budget)`。

搜索从原始可行布局出发，按占地面积降序回溯。每增加一个物品，剩余最大空矩形只可能缩小，因此可以提前跳过无法改进当前结果的分支。默认 `budget=0` 求精确解，大实例的搜索量可能随物品数呈组合增长。交互场景可用正整数限制尝试落点的次数；耗尽预算会返回已找到的最好布局，`optimal=false` 表示尚未证明全局最优。测试将 180 组小网格与独立穷举求解器对照，并按返回坐标重建布局。

## 单件增量放置

一个 5 × 4 的背包，前两行已有物品。先放 L 形物品，再放 2 × 2 方块。下图中 `#` 是旧物品，`L` 是本轮新增格，`+` 是下一件方块。

```text
初始状态     严格压低本轮高度     给本轮一行余量
##.#.        ##L#.               ##.#.
.#..#        .#LL#               L#++#
.....        ++...               LL++.
.....        ++...               .....
```

| 本轮策略 | 放入 L 后 | 再放入方块后 |
| --- | ---: | ---: |
| 高度余量 0 行 | 2 行 | 4 行 |
| 高度余量 1 行，预留方块 | 3 行 | 3 行 |

运行 [示例请求](example/request.json) 即可复现。把输出的 `board` 作为下一轮输入，把 `item` 设为 `["##","##"]` 即可验证最终高度。

## 从 agent 或脚本调用

Windows x64 可从 [v1.1.0 Release](https://github.com/loikura/OrbitAtlas/releases/tag/v1.1.0) 下载命令行程序。解压后运行：

```powershell
Get-Content -Raw .\example\request.json | .\orbit-plan.exe
.\orbit-plan.exe mask .\samples\saturn.png 8
```

在其他环境中可从源码构建。每次调用规划器时，向 stdin 写入一个 UTF-8 JSON 对象，从 stdout 读取一个 JSON 对象。可直接通过子进程集成。

```json
{"board":["##.#.",".#..#",".....","....."],"item":["#.","##"],"slack":1,"future":[{"mask":["##","##"],"weight":1}]}
```

- **输入网格**。`board` 给出整个背包容量，`#` 是占用，`.` 是空格。最大 64 × 64 格。物品可凹陷、有孔或由分离区域组成。掩码四周的全空行和列需要先裁掉。坐标原点在左上，x 向右，y 向下。
- **余量与预测**。`slack` 默认 0，范围 0–64 行。`future` 最多 16 个候选，权重默认 1，范围 1–1,000,000。各候选代表“下一件可能是哪一个”，分别测试能否放入同一高度范围；分数是可放候选的权重之和。
- **结果**。`placed` 返回 x/y、完整的新 `board`、实际高度、最低可行高度、评分范围 `horizon`、预测分数、按传入顺序排列的 `future_fits` 以及最大连续空矩形面积（格数）。`no_fit` 表示整个背包都无合法位置。两者退出码均为 0。非法请求退出码为 2，返回 `status: error` 和错误消息。
- **图片输入**。`mask IMAGE.png CELL_PX` 把任一含非透明像素的格子标成占用，裁掉外圈空白。从结果中取 `mask` 作为 `item`。若要绘制原图，像素原点为 `((x-offset_x_cells)*cell_px, (y-offset_y_cells)*cell_px)`。格子越小，轮廓越精确；转换后的整张图片须能落在 64 × 64 格以内。

## 嵌入 C++ 项目

核心算法仅依赖 C++17 标准库。可以直接复制 include/orbitatlas 目录和 MIT 许可，也可以通过 CMake 引入固定版本：

```cmake
include(FetchContent)
FetchContent_Declare(orbitatlas
    GIT_REPOSITORY https://github.com/loikura/OrbitAtlas.git
    GIT_TAG v1.1.0)
FetchContent_MakeAvailable(orbitatlas)
target_link_libraries(your_target PRIVATE OrbitAtlas::planner)
```

```cpp
#include <orbitatlas/planner.hpp>

int main() {
    orbitatlas::Rows board{"##.#.", ".#..#", ".....", "....."};
    auto first = orbitatlas::plan(board, {"#.", "##"}, 1, {{{"##", "##"}, 1}});
    if (!first) return 1;
    auto next = orbitatlas::plan(first->board, {"##", "##"});
    return next && next->used_height == 3 ? 0 : 1;
}
```

## 算法与适用范围

1. 每一行用一个 64 位整数表示。对新物品的所有平移位置逐行做位与，找出合法落点和本轮最低可行高度。
2. 在固定范围 `horizon = min(背包总高, 最低可行高度 + slack)` 内评价所有候选。预测物品也须放进这个范围。所有方案使用相同的评分范围。
3. 依次最大化可放预测权重、最大连续空矩形面积，随后最小化当前高度。若仍相同，按 y、x 升序选点。空矩形通过逐行直方图与单调栈计算，每个布局耗时 O(宽 × 评分高度)。
4. 对给定朝向、现有占用和上述评分，穷举能取得本次插入的最优落点。当前模型仅允许平移；对未知的未来序列，最终高度取决于实际到达顺序。连续空矩形是预测不足时的空间指标。

## PNG 图集导出

独立的 `OrbitAtlas` 命令用于需要按矩形裁切的精灵图集。它比较 Shelf 与 MaxRects 两种布局，选择较矮者，输出透明 PNG 和 CSV 坐标。运行 `.\OrbitAtlas.exe .\samples .\my-atlas 192`，其中输出目录应为新目录。在随附的 12 张素材上，两种算法分别得到 192 × 183 与 192 × 155 的图集。[示例产物](example/atlas.png)

## 构建与测试

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Windows 的 Visual Studio 生成器会将程序放在 `build/Release` 下。矩形布局测试对两种算法各检查 1,000 组输入的尺寸、边界以及重叠。异形规划器另外用 1,000 组小网格与独立的逐格穷举实现对照，检查落点、评分、最小高度和输出棋盘。

项目代码采用 [MIT 许可](LICENSE)。CLI 使用 [nlohmann/json 3.11.3](https://github.com/nlohmann/json/releases/tag/v3.11.3) 和 [LodePNG](https://github.com/lvandeve/lodepng/tree/18105343a86deef4c9f0a2d4892a4573257f11eb)，第三方许可声明保存在 vendor 目录中。
