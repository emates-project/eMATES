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
