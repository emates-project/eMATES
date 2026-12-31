# advmates-calc のコマンドライン引数 / Command-line options for advmates-calc

[実行例 / Quick start](quickstart.md) · [設定と既定値 / Settings and defaults](settings.md) · [共通の引数処理 / Shared parser](../../solver/AppMates.cpp) · [計算版 / Batch solver](../../solver/AppCalc.cpp)

この表は引数の定義と処理を照合したものです。`--help` は一部の項目だけを表示します。`—` は値を取らないオプションです。値の欄がある場合は、オプションに続けて値を1つ指定します。大文字と小文字は区別されます。

These tables match the option declarations to their handlers. `--help` lists a subset. A dash (—) means the option takes no value. Otherwise supply one argument after the option. Case matters.

- `calc` は計算版が処理します。`sim` は可視化版のみ、`unused` は定義があっても処理がありません。<br>
  `calc` indicates a batch handler. `sim` applies only to the visualizer. `unused` marks a registered spelling with no handler.
- `USE_MINGW` ビルドで利用できるのは短い形式だけです。未知の引数や値の不足を報告せず計算が進むことがあります。設定値を確認してください。<br>
  Builds with `USE_MINGW` support only short options. Unknown options and missing arguments may pass without a diagnostic. Check the effective settings.
- `-d` と `-q` は `init.txt` の読込前、通常の引数は読込後に処理されます。同じ段階で同じ設定を変更する場合は後の指定が優先されます。<br>
  `-d` and `-q` are processed before `init.txt`. Most other options apply afterward. Within a pass the last assignment to a given setting wins.

## 実行条件 / Run control

| オプション / Option | 引数 / Value | 処理 / Handler | 用途 | Purpose |
|---|---|---|---|---|
| `-h`, `-H`, `--help` | — | calc | 短いヘルプを表示して終了 | Print brief help and exit |
| `-d`, `-D` | `path` | calc | データの入出力ディレクトリ。作業ディレクトリの dataPath.txt より優先 | Data directory for input and output. Overrides dataPath.txt in the working directory |
| `-r`, `-R` | `seed` | calc | 乱数の種を符号なし整数で指定 | Set the random seed to an unsigned integer |
| `-t`, `-T`, `--time` | `ms` | calc | 終了時刻を正の整数 [ms] で指定。既定は 3600000 | Set the end time in positive integer milliseconds. Default 3600000 |
| `-c`, `-C`, `--num-cores` | `threads` | calc | 正の値なら OpenMP のスレッド数を指定。利用可能なプロセッサ数が上限。0 以下なら設定ファイルに従う | A positive OpenMP thread count overrides the file and is capped at the available processor count. Nonpositive values defer to the file |
| `--num-loops` | `runs` | calc | 反復回数を正の整数で指定。初回は result/、以降は result2/ などに出力 | Positive integer loop count. Output goes to result/, result2/ and so on |
| `-Q`, `--verbose` | — | calc | 詳細表示を有効化 | Enable verbose output |
| `-q`, `--no-verbose` | — | calc | 詳細表示を早期に無効化。後から設定で再有効化可能 | Disable verbose output early. Later settings can re-enable it |
| `--more-verbose` | — | calc | 詳細表示と追加情報をともに有効化 | Enable verbose output and additional details |

### ヘルプとの違い / Differences from help

- `-t` は値を取ります。既定の時間刻みは 100 ms です。正確な終了時刻には刻みの倍数を指定します。[実行ループ](../../solver/Simulator.cpp)は指定時刻以上になるまでステップを進めるため、端数は次のステップまで進みます。<br>
  `-t` requires a value. The default time step is 100 ms. Use a multiple of the step for an exact end time. The [run loop](../../solver/Simulator.cpp) advances to the first step at or beyond the requested time.
- 計算版では終了時刻が現在時刻以下（初期時刻では `-t 0`）の場合や車線接続に不整合がある場合、計算は進みません。失敗した反復番号を表示し、後続の反復を行わず終了コード1を返します。可視化版では不整合のある道路網を表示して確認できます。<br>
  In batch mode, a deadline at or before the current time (`-t 0` at startup) or a lane connectivity error prevents stepping. The solver reports the failed loop number, skips all later runs and exits with status 1. The visualizer can still display the inconsistent road network for inspection.
- 種を指定しない場合、`MATES_NDEBUG` が定義されていれば `std::random_device`、それ以外は 2 を使います。`--num-loops` は反復ごとに初期化するため、`-r` の値も毎回同じです。<br>
  Without an explicit seed, the solver uses `std::random_device` when `MATES_NDEBUG` is defined and 2 otherwise. Each loop initializes the solver again and reuses any explicit `-r` value.

### スレッド数と計測 / Threads and measurement

正の `-c`、正の [`NUM_THREAD`](settings.md)、OpenMP ランタイムの順でスレッド数を決めます。例えば `NUM_THREAD=0` で `-c` を省略すると `OMP_NUM_THREADS=1` を維持し、環境変数も省略するとランタイムの既定値に従います。OpenMP 無効時は常に1スレッドです。

A positive `-c` takes priority over a positive [`NUM_THREAD`](settings.md). Otherwise the solver leaves OpenMP in control. With `NUM_THREAD=0` and no `-c`, `OMP_NUM_THREADS=1` is preserved. Without that environment variable the runtime chooses its default. A build without OpenMP always uses one thread.

通常のログでは `thread setting source` が設定元、`number of threads` が設定数、`first action team size` が初回の車両行動処理に参加した実数です。`OMP_THREAD_LIMIT` や動的調整で実数は設定数を下回る場合があり、後続ステップも同数とは限りません。

The standard log reports the source (`thread setting source`), configured maximum (`number of threads`) and first measured action team (`first action team size`). Runtime limits such as `OMP_THREAD_LIMIT` and dynamic adjustment can reduce the actual team. Later steps can use different sizes.

小規模な計算や複数プロセスの同時実行では、まず1スレッドで測定します。並列実行時の `OMP_WAIT_POLICY=PASSIVE` は待機中のCPU消費を抑える場合がありますが、再開時の遅れで経過時間が増える場合もあります。次の例はリポジトリ直下の POSIX シェルで実行します。

For small workloads or concurrent jobs, measure a single thread first. `OMP_WAIT_POLICY=PASSIVE` can reduce idle CPU use during parallel execution. Wake-up delays may increase elapsed time. Run these examples in a POSIX shell from the repository root.

```sh
python3 -B solver/test/benchmark_threads.py build/solver/advmates-calc --copies 1 --repeat 1
```

上の短い例は動作確認用です。[計測スクリプト](../../solver/test/benchmark_threads.py)の `--copies 1 --repeat 1` を省くと、Data1のランダム需要5倍で20秒、独立した同形交差点64か所・固定需要2,048台で40秒をそれぞれ3回計算します。出力先は毎回異なります。単独・2プロセス並行それぞれで、全ジョブ終了までの実時間 `wall_s`、子プロセスの合計CPU時間 `cpu_s`、各ジョブの初回実効数 `first_team` とトリップ件数をJSON Lines形式で記録します。`same_trips` は行順を除いたトリップ出力と同規模の初回1スレッド実行との一致を表します。

The example is a quick check. Omit `--copies 1 --repeat 1` to run the [benchmark](../../solver/test/benchmark_threads.py) three times for each workload. It simulates 20 s of Data1 at five times the random demand, then 40 s with 64 independent copies of the junction and 2,048 scheduled vehicles. Each run uses a fresh directory. For one job and two concurrent jobs, the JSON Lines output reports elapsed time until all jobs finish (`wall_s`), total child CPU time (`cpu_s`), actual first-team sizes (`first_team`) and trip counts. `same_trips` compares trip rows, ignoring order, with the first single-thread run at that size.

## 入力・交通需要・EV / Input, demand and EVs

| オプション / Option | 引数 / Value | 処理 / Handler | 用途 | Purpose |
|---|---|---|---|---|
| `--no-input-signal` | — | calc | 全交差点を無信号扱いにする | Treat all intersections as unsignalized |
| `--no-input-vehicle` | — | calc | 車両発生表の読込を無効化。ランダム発生は独立 | Skip vehicle generation tables. Random generation remains independent |
| `--no-generate-random-vehicle` | — | calc | 需要指定のない区間でランダムに車両を補わない | Disable random demand in unspecified periods |
| `--generate-vehicle-equal-interval` | — | calc | 等間隔で車両を発生 | Generate vehicles at equal intervals |
| `--random-od-factor` | `factor` | calc | ランダム発生交通量の倍率 | Scale random demand |
| `--tabled-od-factor` | `factor` | calc | 表に記載された発生交通量の倍率 | Scale tabulated demand rates |
| `--gen-ev` | — | calc | EV と充電施設を有効化。csList.txt が必要 | Enable EVs and charging stations. Requires csList.txt |
| `--no-input-map` | — | calc | 地図読込を無効化。現状は初期化に失敗 | Skip map input. Initialization currently fails |
| `--no-input` | — | calc | 地図・信号・車両発生表の読込を無効化。現状は初期化に失敗 | Skip the map, signals and vehicle generation tables. Initialization currently fails |

`--no-input-signal` は信号機を設置せず、[無信号交差点として登録](../../solver/io/SignalBuilder.cpp)します。`--no-input-map` と `--no-input` は地図の代わりに使うサンプルシナリオが未実装のため終了します。

`--no-input-signal` [registers unsignalized intersections](../../solver/io/SignalBuilder.cpp) and installs no signals. `--no-input-map` and `--no-input` terminate because the fallback sample scenario is unimplemented.

## 時系列とトリップ / Time series and trips

| オプション / Option | 引数 / Value | 処理 / Handler | 用途 | Purpose |
|---|---|---|---|---|
| `-S`, `--output-timeline` | — | calc | 時系列の詳細と統計を有効化 | Enable detailed and aggregate time series |
| `-s`, `--no-output-timeline` | — | calc | 時系列の詳細と統計を無効化 | Disable detailed and aggregate time series |
| `--output-timeline-d` | — | calc | 車両・歩行者・信号の詳細を有効化 | Enable vehicle, pedestrian and signal details |
| `--no-output-timeline-d` | — | calc | 車両・歩行者・信号の詳細を無効化 | Disable vehicle, pedestrian and signal details |
| `--output-timeline-s` | — | calc | 時系列統計を有効化 | Enable aggregate time series |
| `--no-output-timeline-s` | — | calc | 時系列統計を無効化 | Disable aggregate time series |
| `--output-timeline-vehicle-d` | — | calc | 車両詳細を有効化 | Enable vehicle details |
| `--no-output-timeline-vehicle-d` | — | calc | 車両詳細を無効化 | Disable vehicle details |
| `--output-timeline-pedestrian-d` | — | calc | 歩行者詳細を有効化。歩行者機能使用時 | Enable pedestrian details with pedestrian support |
| `--no-output-timeline-pedestrian-d` | — | calc | 歩行者詳細を無効化 | Disable pedestrian details |
| `--output-timeline-signal-d` | — | calc | 信号詳細を有効化 | Enable signal details |
| `--no-output-timeline-signal-d` | — | calc | 信号詳細を無効化 | Disable signal details |
| `-L`, `--output-tripinfo` | — | calc | トリップ出力を有効化 | Enable trip output |
| `-l`, `--no-output-tripinfo` | — | calc | トリップ出力を無効化 | Disable trip output |
| `--output-cs-interval` | — | calc | CS 別の時系列を有効化 | Write one row per station per step |
| `--no-output-cs-interval` | — | calc | CS 別の時系列を無効化 | Disable station time series |

[CS 別の時系列](outputs.md#csintervalcsv) は `FLAG_OUTPUT_CS_INTERVAL=false` が既定です。`init.txt` より最後の CS 出力オプションが優先し、`-s` と `-m` の影響を受けません。

[Station time series](outputs.md#csintervalcsv) default to off. The last CS output switch overrides `init.txt`, independently of `-s` and `-m`.

経路観測、EV 補機消費内訳、CS 訪問記録は、`init.txt` で `FLAG_OUTPUT_ROUTE_OBSERVATIONS`、`FLAG_OUTPUT_EV_AUXILIARY`、`FLAG_OUTPUT_EV_VISITS` を個別に指定します。`-l` でもこれらの設定は変わりません。

Use `FLAG_OUTPUT_ROUTE_OBSERVATIONS`, `FLAG_OUTPUT_EV_AUXILIARY` and `FLAG_OUTPUT_EV_VISITS` in `init.txt` for route observations, EV auxiliary energy and charging visits. `-l` leaves these settings unchanged.

## 観測器 / Monitors

観測器の出力は項目ごとに、最後に適用される引数、`init.txt`、既定値の順で決まります。たとえば `-m --output-monitor-d` なら車両感知器とリンクの詳細、流入のみを出力します。個別に選ぶには一括指定を外し、[各設定](settings.md)を使います。

For each output the last matching option takes precedence over `init.txt`, followed by the default. For example, `-m --output-monitor-d` writes only counter and link details and inflow records. For finer control, omit the group options and use the [individual flags](settings.md).

| オプション / Option | 引数 / Value | 処理 / Handler | 用途 | Purpose |
|---|---|---|---|---|
| `-M`, `--output-monitor` | — | calc | 下記の詳細と統計を有効化 | Enable both groups below |
| `-m`, `--no-output-monitor` | — | calc | 下記の詳細と統計を無効化 | Disable both groups below |
| `--output-monitor-d` | — | calc | 車両感知器とリンクの詳細、流入を有効化 | Enable counter and link details and inflow |
| `--no-output-monitor-d` | — | calc | 車両感知器とリンクの詳細、流入を無効化 | Disable counter and link details and inflow |
| `--output-monitor-s` | — | calc | 車両感知器とリンクの統計、車列を有効化 | Enable counter and link aggregates and convoys |
| `--no-output-monitor-s` | — | calc | 車両感知器とリンクの統計、車列を無効化 | Disable counter and link aggregates and convoys |

### 変更履歴 / Change log

[#111](https://github.com/emates-project/eMATES/issues/111) の修正により、`-m` は従来の車両感知器に加えてリンク・流入・車列のデータ行も停止します。これまで `-m` を付けて流入等を集計していた場合は、引数を外し、不要な項目だけ `init.txt` で無効にしてください。

Since the fix for [#111](https://github.com/emates-project/eMATES/issues/111), `-m` suppresses link, inflow and convoy data rows as well as traffic counter records. If your analysis previously relied on those rows with `-m`, remove the switch and disable only the unwanted outputs in `init.txt`.

## 経路キャッシュとデバッグ / Route cache and debugging

| オプション / Option | 引数 / Value | 処理 / Handler | 用途 | Purpose |
|---|---|---|---|---|
| `--cache-routing-read` | — | calc | 経路キャッシュファイルを読み込む | Read the route cache file |
| `--no-cache-routing-read` | — | calc | 経路キャッシュファイルの読込を無効化 | Skip reading the route cache file |
| `--cache-routing-write` | — | calc | 経路キャッシュファイルを保存 | Save the route cache file |
| `--no-cache-routing-write` | — | calc | 経路キャッシュファイルの保存を無効化 | Skip writing the route cache file |
| `--cache-routing-size` | `entries` | calc | 経路キャッシュの保持件数を指定 | Set route cache capacity in entries |
| `--cache-routing-probability` | `p` | calc | 経路キャッシュを利用する確率 [0, 1] | Set route cache lookup probability [0, 1] |
| `--debug-ignore-yielding` | — | calc | 交差点での譲り合いを無効化 | Disable yielding at intersections |
| `--debug-all-section-single-lane-each-side` | — | calc | すべての単路を片側1車線にする | Force one lane per direction on all sections |
| `--debug-generate-fixed-vehicle-all-at-once` | — | calc | 発生時刻指定の車両を初回ステップにまとめて発生 | Generate all fixed-time vehicles at the first step |

## 計算版で効果がない項目 / Options with no effect in the batch solver

次の項目は引数一覧に登録されています。`-g` はヘルプの説明に対応する処理がありません。表示用の引数は[可視化版](../../solver/AppSim.cpp)で処理されます。

The following spellings are registered. The action described for `-g` in help has no handler. Display options are handled by the [visualizer](../../solver/AppSim.cpp).

| オプション / Option | 引数 / Value | 処理 / Handler | 用途 | Purpose |
|---|---|---|---|---|
| `-g`, `-G` | — | unused | 発生台数の出力は切り替わらない | No change to generation counter output |
| `--view-size` | `size` | sim | 表示の大きさ | View size |
| `--view-center` | `position` | sim | 表示の中心 | View center |
| `--view-direction` | `vector` | sim | 視線の方向 | View direction |
| `--view-upvector` | `vector` | sim | 表示の上方向 | Up vector |
| `--show-analog-clock` | `HHMM` | sim | アナログ時計の表示と開始時刻の指定 | Request analog clock display and a start time |
