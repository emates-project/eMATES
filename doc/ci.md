# 回帰試験とCI / Regression testing and CI

[GitHub Actions](../.github/workflows/regression.yml) は Ubuntu 24.04 で GCC を使い、計算専用の Release 版をビルドします。JDK 11 以上が必要です。CI は `short`、`manual`、`viewer` のいずれかが未登録なら失敗します。

[GitHub Actions](../.github/workflows/regression.yml) builds the headless Release configuration with GCC on Ubuntu 24.04. Use JDK 11 or later. CI requires a nonempty CTest group for each of `short`, `manual` and `viewer`.

| 実行契機 / Trigger | 内容 | Coverage |
| --- | --- | --- |
| PR | 短時間試験、掲載例、ビューアーの非GUI試験 | Short regressions, manual examples and headless viewer tests |
| `main` へのプッシュ / Push to `main` | 発生統計を含む全試験 | All registered tests, including generation statistics |
| 毎週日曜 03:23 JST または手動 / Saturday 18:23 UTC or manual dispatch | 全試験、充電の並列試験を最大10回追加、路面電車と歩行者を有効にした別ビルドの掲載例 | Full suite, up to ten additional concurrency runs, and manual tests in a second build with trams and pedestrians |

[README](../README.md) の手順でビルドし、ビルドディレクトリ内で `ctest -N -L viewer` に試験があることを確認します。PR相当は `ctest --output-on-failure -j2 -L '^(short|manual|viewer)$'`、全試験は `ctest --output-on-failure -j2` です。CIと条件を合わせるには `OMP_NUM_THREADS=1`、`OMP_WAIT_POLICY=PASSIVE` を設定します。個別試験が並列度を明示する場合はその指定を使います。

Follow the [build instructions](../README.md) and check from the build directory that `ctest -N -L viewer` lists tests. Run `ctest --output-on-failure -j2 -L '^(short|manual|viewer)$'` for the PR selection or `ctest --output-on-failure -j2` for all tests. Match CI by setting `OMP_NUM_THREADS=1` and `OMP_WAIT_POLICY=PASSIVE`. Individual tests can override the thread count.

## 試験の判定 / Interpreting results

- `charging-estimates` で普通充電の1台当たり電力と経路のコピー代入、`astar-queue` で費用改善後の順序、`station-passage` で急速CSの通過を検査します。充電試験の `Checks::near` は絶対誤差 1e-6 以内の有限値に限ります。整数で表せる経路費用、台数、ID、ミリ秒は完全一致で比較します。
- `charging-estimates` covers normal charging power per EV and route assignment, `astar-queue` checks queue order after cost decreases, and `station-passage` covers driving through fast stations. Charging checks using `Checks::near` require finite values within 1e-6 absolute error. The integer-valued route assignment cost, counts, IDs and millisecond boundaries use exact comparisons.
- `traffic-counter` では1台の通過を含む複数ケースで、明細を切り替えても集計値が不変であることを検証します。`input-validation` はシード131、30秒の Data1 を基準に、発生と通行の結果、終了コード、診断、進行時刻とトリップの有無を照合します。
- `traffic-counter` verifies that aggregates stay unchanged when toggling detailed output, including a single-car case. `input-validation` uses a 30 s Data1 control with seed 131 and checks trips, exit codes, diagnostics and how far simulation progressed.

- `input-validation` では未知・重複CSや未対応の接続形状を計算前に拒否することを検査します。`station-access` は通過型急速CS、`station-policy` は道路端に隣接する急速CSを扱います。
- `input-validation` checks that unknown and duplicate stations and unsupported station topologies fail during setup. `station-access` covers through stations and `station-policy` checks a station next to an endpoint.

`test_known_*` は現在の制約を確認する試験です。休止CSの診断不足（#79）、未定義EVの発生予約の受理（#98）、発生時点まで遅れる起点エラー（#99）を区別します。#98 は未定義車種を生成せずに初期化時の検査だけを試すため、終了時刻より後に予約します。修正後に試験が失敗したら、意図した診断と失敗時点を確認して通常の回帰試験に変更してください。

`test_known_*` captures current gaps. It distinguishes missing diagnostics for inactive stations (#79), acceptance of an undefined EV request (#98), and late origin rejection (#99). The undefined EV is scheduled beyond the horizon to test startup validation without constructing that vehicle. When a fix changes a test result, verify the intended diagnostic and failure stage and convert the case to an ordinary regression test.
