# CS 選択の計測 / Measuring charging-station choice

通常のソルバーには計測コードを組み込まない。試験用ドライバだけが探索・費用評価と同じ処理をカウンタ付きでビルドする。リポジトリ直下で実行する。比較では同じビルド設定、入力、反復数を使い、出力先に新しいディレクトリ名を指定する。

Only the test driver builds the routing and scoring code with measurement enabled. Run from the repository root. Use matching build options, inputs and repetition counts. Each output directory must be new.

```sh
cmake --build build --target cs-benchmark-driver -j4
python3 solver/test/cs_benchmark.py build/solver/cs-benchmark-driver --repeats 20 --output before
# 変更後に再ビルド / Rebuild after a change
cmake --build build --target cs-benchmark-driver -j4
python3 solver/test/cs_benchmark.py build/solver/cs-benchmark-driver --repeats 20 --output after --compare before
```

## 条件 / Conditions

1・10・100 か所の急速 CS が同じ直線上にあり、先頭の CS に先客が 1 台いる。1 台の EV を生成し、1,200 ms の位置、25 kWh の残量、情報時刻、必須経由地 2000 を固定して選択と経路確定を繰り返す。各判断で目標までと目的地までの経路を同じ試算から得る。COST は目標まで、SUM_COST と WAITING_SUM_COST は目的地までの費用を使う。後者だけが待ちを重み 2 で加える。シード 1、1 スレッドで進捗出力先は常に OS のヌルデバイスとする。

Place 1, 10 or 100 fast stations on one corridor, with one occupant at the first. Generate one EV and repeat selection and route commitment with fixed position, 25 kWh remaining, information at 1,200 ms and mandatory stop 2000. Each evaluated route supplies both its prefix and full-trip data. COST scores the prefix. SUM_COST and WAITING_SUM_COST use the full route, and only the latter includes waiting with weight 2. The driver uses seed 1, one thread and the OS null device for progress output throughout.

`cold` はキャッシュ読込を無効化し、`warm` は先の試行で出力した OD 経路を読み込む。個別の CS 試算は OD キャッシュを使わない。出力なし、費用のみ、経路付きの 3 モードで、費用・選択・乱数消費に加え、トリップ・充電訪問・経路観測・最終キャッシュを照合する。別試験で休止中の施設、選択後に実際に充電する場合と直行する場合を検証する。

`cold` disables cache reads. `warm` loads OD routes written by the cold run. Individual CS trials bypass this cache. Off, costs-only and full-path modes must agree on scores, decisions, random draws, trips, charging visits, route observations and the final cache. Separate cases exercise an unavailable station, actual charging and direct travel after commitment.

## 充電前の共通区間 / Shared inbound sections

同じ EV が 1 回の判断で複数の急速 CS を比較するとき、希望ランク 1 の非ランダム戦略では最初の CS までの A* 展開を共有する。進入方向・確定費用・距離が一致した場合に限り後続ノードの列を再利用する。ゴールごとの推定費用・キュー・進入判定は個別に処理する。確率的な通行判定、集約リンクを含む展開、直行、充電後、電池制約による代替探索は共有しない。選択後に共有データは残らない。

For one EV deciding among multiple fast stations, non-random strategies at preferred rank 1 share A* expansions up to the first charging stop. Reuse an ordered successor list only for the same directed approach, accumulated cost and distance. Each target keeps its heuristic, queue and entry rules. Stochastic or aggregated expansions, direct and onward legs and battery-constrained alternatives use individual evaluation. No data survives the decision.

試験用ドライバでは `EMATES_SHARE_ARRIVALS=0` が個別探索の対照条件になる。分岐先 2 施設と孤立した 1 施設、確率規制のある分岐、同じ進入単路で遅い経路だけが遠い CS まで届く条件で、共有の有無による経路・費用・乱数消費・選択の一致を検査する。

The instrumented driver accepts `EMATES_SHARE_ARRIVALS=0` for the individual-search control. The test compares routes, costs, random consumption and selection with both settings. Cases include two reachable branches and an isolated station, a probabilistic restriction and a common approach where only a slower route reaches the farther station.

## 出力 / Outputs

- `build.json`, `summary.csv` — ビルド情報（コンパイラ・フラグは CMake の生成物から取得できる範囲）、反復数、選択の最小・中央値・95 パーセンタイル・最大時間。各条件の入力と `selection.log` も保存する。<br>
  Build metadata (compiler and flags where available from CMake), repetitions and minimum, median, p95 and maximum selection times. Each run retains its inputs and `selection.log`.
- `decisions.csv` — 車両、判断連番、進入区間、区間上の位置 [m]、時刻 [ms]、戦略、選択、確定、車両と道路試算の乱数消費。発生から 1,200 ms までの処理と各判断について、探索呼出し、試算、区間探索、キャッシュ命中、枝刈り後の出リンク展開、リンク費用評価を数える。<br>
  Vehicle, sequence, approach, position [m], time [ms], strategy, selection, commitment and vehicle and trial draw counts. Generation through 1,200 ms and each decision separately count routing requests, trials, leg searches, usable cache hits, expansions reaching the outgoing-link loop and link-cost evaluations.
- `queue_pops` は有効なキュー取り出し回数。枝刈り後の展開要求数 `expansion_requests` は、出リンクを調べて後続候補を生成した `expansions` と、生成済み候補を使った `reused_expansions` の和。探索回数や経過時間とは分けて比較する。<br>
  `queue_pops` counts valid queue removals. After pruning, `expansion_requests` equals `expansions` that enumerate outgoing links to generate successors plus `reused_expansions` that consume existing successors. Compare these separately from search counts and elapsed times.
- `generation_ns`, `selection_ns`, `logging_ns` — 発生を含む初期走行、選択と経路確定、候補の標準出力・整形・順位付け・CSV 書出し [ns] を区別する。初期走行時間は各行に同じ値が入る。判断行自体の書出しは計測外。`peak_rss_kib` は取得可能な環境でのプロセス全体の最大常駐メモリ [KiB]。<br>
  Wall times [ns] separate the initial simulation including generation, selection plus commitment, and candidate logging including stdout, formatting, ranking and CSV output. Initial simulation time is repeated across decisions. Writing the decision row itself is excluded. Where available, `peak_rss_kib` gives process-wide peak resident memory [KiB].
- `candidates.csv` — 同じ車両と判断連番で照合する。実行可能な候補を総費用順（同点は走査順）に並べ、失敗時の費用は空欄とする。目標・終点までの経路費用は通過費用込み。給電・待ち [s] と料金の原値を重み付け後の各項から分離する。`paths` のみ交差点列を保存する。<br>
  Join by vehicle and decision. Rank feasible alternatives by total cost in stable scan order, with blank costs on failure. Target and goal costs include passage charges. Raw service and wait [s] and tariff inputs are separate from their weighted terms. Only `paths` retains intersection IDs.

## 到着状態と上位候補 / Arrival states and finalists

希望量の選択を有効にしたとき、`request_kwh` は予測した電池増分、`forecast_billed_kwh` は交流側の予測課金量。単価 `price_per_kwh` [円/kWh]、現在の支払額 `payment_yen` と後続支払額 `later_payment_yen` [円] を別々に出力する。実績は [evVisits.csv](manual/outputs.md) で照合する。

For quantity plans, `request_kwh` is the predicted battery gain and `forecast_billed_kwh` is the forecast AC input. The tariff `price_per_kwh` [JPY/kWh], current payment `payment_yen` and later payment `later_payment_yen` [JPY] are separate. Compare actuals in [evVisits.csv](manual/outputs.md).

急速 CS の到着予測がある場合、`report_state` は既定の現在値 `live`、有効な配信値 `delivered`、未観測 `no_observation`、未配信 `pending`、受信対象外 `uninformed`、期限切れ `expired`、推定不能 `unavailable` のいずれか。配信済みの観測に限り、観測時刻 `observed_ms` と配信時刻 `delivered_ms` を出力する。

For fast-station arrival forecasts, `report_state` distinguishes the default `live` value, a valid `delivered` report, `no_observation`, `pending`, `uninformed`, `expired` and `unavailable`. Only delivered observations carry timestamps in `observed_ms` and `delivered_ms`.

`summary.csv` の `individual` と `paths` を同じ施設数・戦略・キャッシュ条件で比較すると、経路付きの個別探索と共有探索の展開数・時間・メモリ差を確認できる。各判断で候補行全列の一致を検査する。記録する場合、選択時間には全試算の保持と上位候補の抽出も含む。

Compare `individual` and `paths` in `summary.csv` at equal station count, strategy and cache conditions to measure expansions, time and memory for separate and shared searches with path tracing. Every candidate field must match for every decision. Timed selection includes retaining trials and extracting finalists when recording is enabled.

`road_found` は規制に適合する道路経路が得られたこと、`energy_checked` は予測残量の検査を行ったことを示す。失敗の詳細は `status` と `alternative` で確認する。`approach` は指定した訪問の進入元。到着・出発の時刻 [ms] と残量 [J]、予測した給電・待ち時間 [s] を同じ試算から記録する。無充電の直行なら到着と出発は同じ。採点の給電時間・待ち時間は[設定と戦略](manual/charging-routing.md)により予測値と異なることがある。

`road_found` identifies a legal road path. `energy_checked` indicates that the battery forecast was checked. See `status` and `alternative` for failures. `approach` identifies the incoming intersection at the designated visit. Arrival and departure time [ms], remaining energy [J] and forecast service and waiting [s] come from that trial. Arrival equals departure for a direct trip without charging. Scored service and wait can differ from the forecast according to the [settings and strategy](manual/charging-routing.md).

`delta_road` は各案の終点までの経路費用から通過費用を引き、同じ判断の直行案との差を取った符号付きの値。順位に加算しない。`delta_status` は算出済み `available`、直行未試算 `not_tried`、直行不可 `no_direct`、当該案が無効 `invalid_plan` のいずれか。`finalist` は、この試験で異なる域内急速 CS の上位 2 件（境界同順位全件を含む）または枠外の有効な終端行動に該当することを示す。通常の最小費用選択は従来どおり同点で先に走査した案を採る。

`delta_road` is the signed difference from direct travel at this decision. For each plan subtract passage costs from its route cost to the goal before differencing. This diagnostic leaves the ranking unchanged. `delta_status` reports `available`, `not_tried` for a skipped direct trial, `no_direct` for an infeasible direct trip or `invalid_plan` for a rejected plan. `finalist` marks the two best distinct local fast stations in this benchmark, including every cutoff tie, and feasible terminal actions outside the cutoff. Minimum-cost selection retains the first plan encountered on ties.
