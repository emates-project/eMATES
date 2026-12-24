# 経路探索の回帰試験 / Routing regression tests

リポジトリのルートから実行する。C++の単体試験は明示的にビルドする。走行試験には Python 3 の標準ライブラリを使う。

Run from the repository root. Build the C++ unit test explicitly. The simulation tests use the Python 3 standard library.

```sh
cmake -S . -B build -DPLATFORM=novis -DCMAKE_BUILD_TYPE=Release
cmake --build build --target advmates-calc routing-probability-test vehicle-restriction-test -j4
build/solver/routing-probability-test
build/solver/vehicle-restriction-test
python3 -B solver/test/routing_probability.py build/solver/advmates-calc -v
python3 -B solver/test/vehicle_restriction.py build/solver/advmates-calc -v
python3 -B solver/test/route_observation.py build/solver/advmates-calc -v
```

車種制限の単体試験では、3つの規則を左右どちらから合成しても個別判定の論理積に一致することを確認する。走行試験では単路同士、転向同士、単路と転向の組合せを調べる。1つの規則の中では許可リストが優先される。

The restriction unit test checks that both groupings of three rules agree with the logical AND of their individual decisions. The simulation covers consecutive sections, consecutive turns and combinations of sections and turns. The allow list takes precedence within a single rule.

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

通常車・EVの記録上の目的地は `trip.recorded_goal`、未完了は `trip.end_ms is None`。到達の検証には、要求した目的地と車両IDごとの方向別通過順も照合する。

For regular vehicles and EVs, `trip.recorded_goal` is the goal in the trip file and `trip.end_ms is None` indicates an unfinished trip. To check arrival, also compare the requested destination with the time-ordered directed passages for each vehicle.

1台が予定経路を正常に完走するケースでは、`RoutingTestCase` を継承して `self.assertSingleTrip(result, route, kind)` を使う。経路探索の失敗・目標変更・規制違反警告も検出する。

For one vehicle expected to finish normally, inherit from `RoutingTestCase` and call `self.assertSingleTrip(result, route, kind)`. This also checks for routing failures, goal changes and traffic regulation warnings.

## 経路観測 / Route observations

`simulate(exe, observe=True)` は従来出力のバイト列、車両ごとの結果、イベントを返す。EVの場合は `ev_capacity_kwh=40` などを指定する。詳細は[経路観測の出力仕様](../route-observations.md)を参照。

`simulate(exe, observe=True)` returns the legacy trip bytes, per-vehicle observations and events. Set `ev_capacity_kwh=40` to enable EVs with a 40 kWh battery. See the [route observation format](../route-observations.md).
