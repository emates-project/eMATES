# 回帰試験とCI / Regression testing and CI

[GitHub Actions](../.github/workflows/regression.yml) は Ubuntu 24.04 で GCC を使い、計算専用の Release 版をビルドします。JDK 11 以上が必要です。CI は `short`、`manual`、`viewer` のいずれかが未登録なら失敗します。

[GitHub Actions](../.github/workflows/regression.yml) builds the headless Release configuration with GCC on Ubuntu 24.04. Use JDK 11 or later. CI requires a nonempty CTest group for each of `short`, `manual` and `viewer`.

経路探索の[手動試験](../solver/test/README.md)も `short` で実行します。ビルドディレクトリで次のコマンドを使うと、登録漏れや厳格モードの試験の重複を検出し、対象の試験を実行できます。登録の照合には CMake 3.14 以上が必要です。

The `short` suite includes the [manual routing regressions](../solver/test/README.md). Run these commands from the build directory to check for missing registrations and duplicate strict routing cases, then run the tests. The inventory check needs CMake 3.14 or newer.

```sh
ctest --output-on-failure -R '^routing-inventory$'
ctest --output-on-failure -L '^routing$'
ctest --output-on-failure -R '^charging-costs$'
```

| 実行契機 / Trigger | 内容 | Coverage |
| --- | --- | --- |
| PR | 短時間試験、掲載例、ビューアーと地図エディターの非GUI試験 | Short regressions, manual examples and headless viewer and map editor tests |
| `main` へのプッシュ / Push to `main` | 発生統計を含む全試験 | All registered tests, including generation statistics |
| 毎週日曜 03:23 JST または手動 / Saturday 18:23 UTC or manual dispatch | 全試験、充電の並列試験を最大10回追加、路面電車と歩行者を有効にした別ビルドの掲載例 | Full suite, up to ten additional concurrency runs, and manual tests in a second build with trams and pedestrians |

[README](../README.md) の手順でビルドし、ビルドディレクトリ内で `ctest -N -L viewer` に試験があることを確認します。PR相当は `ctest --output-on-failure -j2 -L '^(short|manual|viewer)$'`、全試験は `ctest --output-on-failure -j2` です。CIと条件を合わせるには `OMP_NUM_THREADS=1`、`OMP_WAIT_POLICY=PASSIVE` を設定します。個別試験が並列度を明示する場合はその指定を使います。

Follow the [build instructions](../README.md) and check from the build directory that `ctest -N -L viewer` lists tests. Run `ctest --output-on-failure -j2 -L '^(short|manual|viewer)$'` for the PR selection or `ctest --output-on-failure -j2` for all tests. Match CI by setting `OMP_NUM_THREADS=1` and `OMP_WAIT_POLICY=PASSIVE`. Individual tests can override the thread count.

[交通モデルの計測 / Traffic measurements](traffic-benchmarks.md) — `ctest -L '^measurement$' --output-on-failure`

## 試験の判定 / Interpreting results

- `mapedit-open` は地図の読み込み失敗時に編集中の地図、表示設定、元に戻す・やり直す履歴が残ることと、正常時の切り替えを検査します。設定ファイルは先頭行にヘッダーを必須とし、以後の空行は無視します。
- `mapedit-open` checks that a failed open preserves the map, view settings and undo/redo history, and that a valid open replaces the map. The setup header must be on line one. Blank lines after it are ignored.

- `charging-estimates` で普通充電の1台当たり電力と経路のコピー代入、`astar-queue` で費用改善後の順序、`station-passage` で急速CSの通過を検査します。充電試験の `Checks::near` は絶対誤差 1e-6 以内の有限値に限ります。整数で表せる経路費用、台数、ID、ミリ秒は完全一致で比較します。
- `charging-estimates` covers normal charging power per EV and route assignment, `astar-queue` checks queue order after cost decreases, and `station-passage` covers driving through fast stations. Charging checks using `Checks::near` require finite values within 1e-6 absolute error. The integer-valued route assignment cost, counts, IDs and millisecond boundaries use exact comparisons.
- `traffic-counter` では1台の通過を含む複数ケースで、明細を切り替えても集計値が不変であること、感知器・リンク・流入・車列に引数が優先されること、リンクの出力再開時に過去の行を再出力しないことを検証します。`input-validation` はシード131、30秒の Data1 を基準に、発生と通行の結果、終了コード、診断、進行時刻とトリップの有無を照合します。
- `traffic-counter` verifies that aggregates stay unchanged when toggling detailed output, including a single-car case. It checks CLI precedence across counters, links, inflow and convoys and verifies that re-enabling link output does not replay past rows. `input-validation` uses a 30 s Data1 control with seed 131 and checks trips, exit codes, diagnostics and how far simulation progressed.

- `input-validation` では未知・重複CSや未対応の接続形状を計算前に拒否することを検査します。`station-access` は通過型急速CS、`station-policy` は道路端に隣接する急速CSを扱います。
- `input-validation` checks that unknown and duplicate stations and unsupported station topologies fail during setup. `station-access` covers through stations and `station-policy` checks a station next to an endpoint.

- #98 は定時・一般・既定・グループ発生表で未定義EVを計算前に拒否すること、定義済みEVの到着時SoCが有限であること、通常車の代替諸元の警告を確認します。
- #98 checks rejection of undefined EVs before stepping in fixed, ordinary, default and grouped tables, finite arrival SoC for registered EVs, and conventional fallback warnings.

- #99 は発生表とODグループの参照と重みを計算開始前に検査します。Data3・Data5 の旧不正行は一時コピーで再現し、同梱の正常例は `manual-samples` で実行します。
- #99 checks demand references, OD groups and weights before stepping. Historical invalid Data3 and Data5 rows are recreated in temporary copies. `manual-samples` runs the valid bundled examples.
