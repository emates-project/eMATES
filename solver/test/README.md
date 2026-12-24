# 経路探索の回帰試験 / Routing regression tests

リポジトリのルートから実行する。C++の単体試験は明示的にビルドする。走行試験には Python 3 の標準ライブラリを使う。

Run from the repository root. Build the C++ unit test explicitly. The simulation tests use the Python 3 standard library.

```sh
cmake -S . -B build -DPLATFORM=novis -DCMAKE_BUILD_TYPE=Release
cmake --build build --target advmates-calc routing-probability-test -j4
build/solver/routing-probability-test
python3 -B solver/test/routing_probability.py build/solver/advmates-calc -v
```

## 走行条件の追加 / Adding scenarios

`routing_fixture.run_case` は一時ディレクトリに道路網を作り、既定では車種 2-1 の1台を 1 から 2 へ走らせる。直進は 10→11→12→14→13、迂回は 10→21→22→13。シードとスレッド数は1に固定し、経路キャッシュの読み書きとメモリ上の再利用を既定で無効にする。

`routing_fixture.run_case` builds a temporary network. By default, one vehicle of type 2-1 travels from 1 to 2 via 10→11→12→14→13 (direct) or 10→21→22→13 (detour). The seed and thread count are both 1. File cache reads and writes are disabled. In-memory route reuse defaults to zero.

| 引数 / Argument | 入力行 / Input rows |
| --- | --- |
| `vehicles` | `fixedGenerateTable.txt` |
| `probabilities` | `vehicleRoutingProbability.txt` |
| `sections` | `trafficControlSection.txt` |
| `turns` | `trafficControlIntersection.txt` |

```python
from routing_fixture import run_case

trips, passages, log = run_case(
    exe, vehicles=("1000,1,2,2-1,1,14",),
    turns=("1,10,11,-,2-1",), duration_ms=300000,
)
```

通常車の記録上の目的地は `trip.recorded_goal`、未完了は `trip.end_ms is None`。到達の検証には、要求した目的地と車両IDごとの方向別通過順も照合する。

For non-EV trips, `trip.recorded_goal` is the goal in the trip file and `trip.end_ms is None` indicates an unfinished trip. To check arrival, also compare the requested destination with the time-ordered directed passages for each vehicle.
