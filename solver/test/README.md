# 経路探索と充電の回帰試験 / Routing and charging regression tests

リポジトリのルートから実行する。C++の単体試験は明示的にビルドする。走行試験には Python 3 の標準ライブラリを使う。

Run from the repository root. Build the C++ unit tests explicitly. The simulation tests use the Python 3 standard library.

### 先読み車線選択 / Look-ahead lane choice

`ctest -R '^lane-(preference|lookahead)$' --output-on-failure` は目標に届く経路、代替経路、候補なしの順序と必要車線変更回数を検査する。左右折、区間長11.5・21.5・49.5 m、通常車とEV、シード1・2・131・132を組み合わせ、指定先への退出と車線変更中の交差点進入警告を別々に調べる。車線変更の安全判定は経路評価とは独立している。

The two tests above check lane-change counts for exact, fallback and absent routes. The simulations cover both turn directions, clear lengths of 11.5, 21.5 and 49.5 m, regular vehicles and EVs, and seeds 1, 2, 131 and 132. They check the actual exit separately from warnings about entering a junction mid-change. Route preference does not override gap acceptance.

ビルド先で `ctest -R '^lane-turn-benchmark$' --output-on-failure` を実行する。赤信号中に75台を発生させ、途中の交差点で車線順を保つ場合と両側の車線を選べる場合（`fanout`）を比べる。通常車・EV、2シードで、分岐での直接接続優先（`direct`）を切り替える。計16条件の車線変更開始数、進路逸脱数、再通過車数、平均旅行時間 [s] は `solver/lane-turn-benchmark.json` に出力する。旅行時間は合否判定に使わない。

Run `ctest -R '^lane-turn-benchmark$' --output-on-failure` in the build directory. Generate 75 vehicles during red and compare lane-preserving connectors with a junction offering either outgoing lane (`fanout`). Two vehicle families and two seeds exercise the preference for direct connectors (`direct`) both on and off. The 16 records in `solver/lane-turn-benchmark.json` include lane-change starts by section, missed movements, vehicles repeating a section and mean travel time [s]. Travel time is descriptive only.

### 出力先の検証 / Output streams

ビルド先で `ctest -L output --output-on-failure` を実行する。`routing-link-output` は初期リンクとランク1の集約リンクについて、指定先と標準出力を個別に検査する。`routing-link-diagnostic` は交差点未設定時の終了値と標準エラーを子プロセスで検査する。`settings-signal-output` は設定一覧と信号の各周期が指定先に届くことを確認する。

Run `ctest -L output --output-on-failure` in the build directory. `routing-link-output` checks the requested stream and stdout separately for a new link and a rank-1 aggregate. `routing-link-diagnostic` checks a child process’s exit status and stderr when its intersection is missing. `settings-signal-output` verifies the destination of the settings list and every signal cycle.

### バッチの異常終了と道路網の表示 / Batch failure and road inspection

`batch-status` は終了時刻が計算済み時刻の前・同時・後の各場合を確認する。POSIX 環境では毎回の `init.txt` 読込みを名前付きパイプで同期し、3回の反復のうち1回だけ接続不整合の道路網を与える。初回・途中・最終回のどこで失敗しても、後続の計算を開始しないことを検査する。

`batch-status` checks deadlines before, at and after the current simulation time. On POSIX systems a FIFO synchronizes each read of `init.txt` so that exactly one of three runs receives the disconnected map. A failure in the first, middle or last run must stop the batch.

`lane-inspection` は `software` 構成専用で、同じ不整合のある道路網を AutoGL で描画し、計算を進めずに道路の画像が得られることを確認する。Linux での例では背景画像描画のリンクに OpenGL 開発ライブラリを使う。

The optional `lane-inspection` test uses the `software` backend to render the same inconsistent map with AutoGL and check the image without advancing the clock. This Linux example links the background renderer with the OpenGL development library.

```sh
cmake -S . -B build-software -DPLATFORM=software -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_CXX_STANDARD_LIBRARIES=-lGL
cmake --build build-software --target lane-inspection-driver -j4
(cd build-software && ctest -R '^lane-inspection$' --output-on-failure)
```

### CS 選択の計測 / Measuring charging-station choice

[実行と比較手順 / How to run and compare](../../doc/cs-benchmark.md)

```sh
cmake --build build --target cs-benchmark-driver -j4
(cd build && ctest -R '^cs-benchmark$' --output-on-failure)
```

### A* の優先度更新 / A* priority changes

`ctest -R '^(astar-queue|routing-ranks|charging-routes)$' --output-on-failure` をビルド先で実行する。`astar-queue` は通常版と階層版の実際のキュー更新で、10・20・30・40の20を5に下げた直後に5を取り出す。連続改善・同順位の登録順・古い要素の破棄・階層間の引継ぎも検査する。道路網上の比較には `routing-ranks` と `charging-routes` で物理経路から独立に計算した期待費用を使う。

Run `ctest -R '^(astar-queue|routing-ranks|charging-routes)$' --output-on-failure` from the build directory. In plain and hierarchical A*, `astar-queue` lowers 20 to 5 among 10, 20, 30, 40 and expects 5 first. It exercises repeated decreases, FIFO ties, obsolete entries and transfers between ranks. The two network tests compare path costs with independent physical measurements.

### EVの電池収支 / EV energy balance

[#258 駆動・回生特性 / Drivetrain maps](../../doc/ev-drivetrain.md) — ビルド先で `ctest -R '^(ev-energy|ev-wltc|ev-downhill|charging-routes)$' --output-on-failure` を実行する。合成表の節点・補間・端点、回生電力制限と電池上下限、補機相殺、経路の到達判定を検証する。WLTC相当走行では各刻みの内訳を独立に計算する。降坂試験は #53 の平坦路と3勾配を再現する。

Run the four tests above from the build directory. They check knots, interpolation, clamping, recovery limits, battery bounds, auxiliary supply and route feasibility. The WLTC replay compares each component against independent equations at every step. The downhill test repeats the flat and three graded profiles from #53. All optional tables are synthetic.

[#256 利用可能容量 / Usable capacity](../../doc/ev-battery.md) — `ev-energy` は上下限と20→80%の充電、`ev-wltc` は公称60 kWh・利用可能54 kWhでのSoC、`charging-routes` は予備量を含む到達判定の前後1 Jと走行結果を検査する。

Run `ctest -R '^(ev-energy|ev-wltc|charging-routes)$' --output-on-failure` to check both bounds, 20–80% charging, WLTC SoC with 54 of 60 kWh usable, route feasibility at ±1 J around the reserve and trip output.

[#254 補機設定 / Auxiliary power](../../doc/ev-auxiliary.md) — `ev-wltc` は設定の優先順位・異なる車種・0 W・不正行・200 Wでの1周を検証する。`charging-routes` は走行時と同じ電力で、単路と交差点を含む経路の必要量の前後1 Jを試す。

`ev-wltc` checks precedence, mixed types, explicit zero, invalid rows and a 200 W cycle. `charging-routes` brackets the energy required for two sections and a junction by ±1 J using the driving load.

#255 の試験は `ctest -R '^(ev-energy|ev-wltc|charging-routes)$' --output-on-failure` でまとめて実行できる。基礎200 Wと冷暖房0/800/1,800 W、停止中の内訳、CS内の対象外ステップ、合計指定との等価性、任意のCSV出力を検査する。

Run the three tests above for #255 to check a 200 W baseline with 0/800/1,800 W HVAC, the stopped subset, excluded station steps, equivalence with combined power and optional CSV output.

ビルド先で `ctest -R '^ev-wltc$' --output-on-failure` を実行する。#253 の合成EV（1,780 kg、60 kWh、初期SoC 80%）で日本向けWLTC相当の市街地・郊外・高速道路を平坦な車線で1周する。1秒ごとの車速を線形補間し、実際の走行処理で得た電池差と独立にSI単位で計算した値を各ステップで照合する。2 kWの互換条件で総合電費は100 msで181.156 Wh/km、200 msで182.104 Wh/km。どちらの補機積算も820.556 Wh。走行時の電池消費と再充電時の交流入力は別々に検証する。認証航続距離は合否に用いない。

Run `ctest -R '^ev-wltc$' --output-on-failure` in the build directory. The synthetic EV in #253 (1,780 kg, 60 kWh, initially 80% charged) follows one flat Japanese WLTC-style Low, Medium and High cycle. The test linearly interpolates one-second speeds and checks the production actor against an independent SI calculation at each step. At the 2 kW compatibility setting the battery uses 181.156 Wh/km at 100 ms and 182.104 Wh/km at 200 ms, including 820.556 Wh of auxiliaries in either case. Driving and AC recharge have separate checks. Certified range is outside this test.

[#257 充電効率 / Charging efficiency](../../doc/ev-charging.md) — `ev-wltc` は1周後に開始時の80%まで再充電する。普通・急速の電力量と最終刻みは `ev-energy`、ファイル設定は `normal-charging`・`fast-charging`・`station-policy`、待ち行列と時間帯別の到達判定は `charging-timeline`・`charging-feasibility` で確認する。

Run `ctest -R '^(ev-energy|ev-wltc|normal-charging|fast-charging|station-policy|charging-timeline|charging-feasibility)$' --output-on-failure` to check step energy, restoring 80% after the cycle, both station types, valid and invalid inputs, FIFO waits and a time-dependent onward route.

速度データ / Speed data — [国土交通省「道路運送車両の保安基準の細目を定める告示」別添42](https://www.mlit.go.jp/jidosha/content/B042.pdf#page=65)（2024-09-20）表1・4・5の数値を時刻順に並べた。`wltc_kmh.txt` contains only the numerical speed samples from tables 1, 4 and 5 of MLIT Annex 42, reordered by second (Class 3b, 0–1,477 s, km/h). [国交省の利用条件 / MLIT terms](https://www.mlit.go.jp/link.html) · [公共データ利用規約 / PDL 1.0](https://www.digital.go.jp/resources/open_data/public_data_license_v1.0)

ビルド後に `ctest -R '^ev-energy$' --output-on-failure` をビルドディレクトリで実行する。100/200 msでの100 m走行、平坦路の加減速、上り・下りと停止の車輪仕事をJで検証する。充電費用試験では、選択直前の各車の残量から2口の解放時刻と後続車の待ち時間を算出する。

Run `ctest -R '^ev-energy$' --output-on-failure` in the build directory. The test checks wheel work in joules for 100 m at 100/200 ms, acceleration, braking, grades and rest. The charging-cost test derives release times for both ports and the following EV's wait from battery levels immediately before selection.

同じ試験で50 kWhの電池の上限と下限、SoC再読取り、充電口からの実受入量、補機負荷と回生の収支も照合する。補機の既定負荷2,000 Wは、従来の100 msあたり200 Jを維持するための換算値で、実車の定格を示す値ではない。走行中のステップごとに計上し、CS待機中と充電中は従来どおり対象外とする。車輪仕事が負の場合だけ回生を計算する。回生効率表を省略すると、加速度0で回生率は0となる。

The same test checks both limits of a 50 kWh battery, repeated SoC reads, accepted station energy and the balance of accessories and regeneration. The default 2,000 W preserves the former 200 J per 100 ms. It applies to driving steps, excluding queuing and charging as before. Recovery applies only to negative wheel work. Without a recovery efficiency table, the rate at zero acceleration is zero.

### 充電の一括試験 / Charging suite

Python 3.7以上を用意し、リポジトリのルートから実行する。通常のビルドでは `BUILD_TESTING` は無効。以下の設定では推定値・費用・道路観測・急速CSの通過と到着・同時入退庫・実績時刻を検証する。

Run from the repository root with Python 3.7 or later. `BUILD_TESTING` is off by default. The suite checks estimates, costs, road observations, fast-station passage and arrival, concurrent access and actual charging times.

```sh
cmake -S . -B build-tests -DPLATFORM=novis -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-tests -j4
(cd build-tests && ctest -L charging --output-on-failure)
python3 -B solver/test/charging_timeline.py build-tests/solver/charging-timeline-driver -v
python3 -B solver/test/station_passage.py build-tests/solver/advmates-calc -v
```

`charging-timeline` は50 kWhのEV 5台を8秒間隔で発生させ、交差点12の60 kWの2口を使う。初期不足量は順に1、0.75、0.25、0.5、0.75 kWh。走行中の消費を含め、各車の入庫ステップで行動前に確定した待ちと、到着残量から求めた給電秒数を保存する。経路探索時の予測は到着までの交通状態で変化するため、この試験での比較時点は入庫時とする。

`charging-timeline` generates five 50 kWh EVs eight seconds apart for two 60 kW ports at node 12. Their initial deficits are 1, 0.75, 0.25, 0.5 and 0.75 kWh. Compare each pre-action wait on its admission step and service estimate at arrival energy with the trip record. This accounts for energy consumed on approach and avoids assuming the queue seen earlier during routing is unchanged.

実際の入列・割当・出庫時刻は `vehicleTrip.txt` の第6〜8列（ms）を使う。先行車の実際の出庫順に基づき先着順の割当時刻を厳密に検証する。給電予測との差には切替と整数刻みへの切上げで最大2刻み、待ちには行動前の観測1刻みと先行待機車1台につき最大2刻みを許容する。200 ms、100 ms、先頭2台の必要量入替え、全車到着後の5秒停止・復帰を比較する。停止時間は最初の2台の給電時間、後続3台の待ち時間からのみ差し引いて誤差を求める。

Use columns 6–8 of `vehicleTrip.txt` for entry, allocation and departure (ms). Verify exact FIFO start times from actual port releases. Allow two steps for handoff and rounding of service, and one pre-action step plus two per preceding queued EV for waiting. Cases cover 200 ms, 100 ms, swapped initial needs on the first two ports and a five-second outage after all arrivals. When comparing forecasts, subtract that outage from service for the first two EVs and from waiting for the other three.

### 発生予定と実出発 / Scheduled demand and departures

`BUILD_TESTING=ON` のビルド先で `ctest -L generation -V` を実行する。`generation-schedule` は Data1 の流入検出器で発生ステップと実出発を区別し、300・600・700・900台/時の初回半間隔と全予定時刻を検証する。短い発生窓では終了時刻ちょうどの予定、同じステップの複数台、固定表と出発待ちも確認する。

Run `ctest -L generation -V` in a build with `BUILD_TESTING=ON`. The short `generation-schedule` test distinguishes generation from road entry using the Data1 inflow monitor. It checks the first half gap and every scheduled step at 300, 600, 700 and 900 veh/h. Short windows cover an inclusive end, multiple vehicles per step, fixed departures and origin queues.

別枠の `generation-statistics` は100・200 ms刻みで300・900・1800台/時の各条件につき128シード、各1時間分の発生予定を集計する。道路への流入制約は含めず、ポアソン平均の99.9%信頼区間（正規近似）を表示する。

The separate `generation-statistics` test samples 128 one-hour schedules per condition at 100 and 200 ms for 300, 900 and 1800 veh/h. It excludes road capacity constraints and reports approximate 99.9% confidence intervals for the Poisson mean using a normal approximation.

### 充電先と必須経由地 / Charging stops and mandatory waypoints

`charging-test` は O→W→D に充電先Aを追加し、次の交差点YでBに変更すると Y→B→W→D、取消時は Y→W→D になることを確認する。必須のCS訪問、同一地点への再訪、通過済みの経由地を区別する。提案の作成は当初のOD、通過位置、走行中の経路を変更しない。

`charging-test` adds A to O→W→D. Switching to B at Y gives Y→B→W→D and cancelling gives Y→W→D. It distinguishes required station visits, repeated visits and completed stops. Building a proposal preserves the original OD, progress and active route.

`station-flow` は走行中の必須経由地列を監視する。`station-passage` と `normal_charging.py` でもトリップ出力の第14・15列を当初のEVの出発地・目的地と照合する。

`station-flow` monitors mandatory gates throughout each run. `station-passage` and `normal_charging.py` also compare EV trip columns 14 and 15 with the requested origin and destination.

### 充電候補の経路試算 / Charging route trials

`charging-routes` は走行中の1→10から、12または21で充電する案と直行案を、必須経由地13と終点2まで試算する。規制、探索確率0、直行案だけが13から先に進めない場合、発車後の終点進入禁止、希望階層0を区別する。候補の棄却で目的地・経由地・通過位置・充電先・車両の乱数状態が変わらないことを検査する。

`charging-routes` starts on 1→10 and checks proposals via 12, via 21 and direct, all through mandatory waypoint 13 to destination 2. Cases cover restrictions, zero search probability, a trapped approach to 13 on the direct proposal alone, a final approach closed after departure and invalid rank zero. Rejection must preserve the destination, gates, progress, target and vehicle random state.

試算ではキャッシュを読み書きせず、全区間を1回で探索する。`COST` は候補までの累積費用、合計費用の戦略は終点までの費用を使う。経路探索に失敗しただけでは電池不足と判定しない。

Each proposal searches all legs in one pass without reading or writing the route cache. `COST` uses the prefix cost to the candidate and sum strategies use the cost to the destination. A failed route search alone cannot establish battery infeasibility.

```sh
(cd build-tests && ctest -R 'charging-routes|terminal-section|ev-energy|charging-feasibility' --output-on-failure)
```

`charging-feasibility` は0.4 kWhの合成条件で、2→3の直行と2→21→19→22→3の充電経路を比較する。終点10を2,600 mに置くとCS 19での実給電と終点への流出が必要になる。2,100 mでは既定で直行し、予備量2%で充電に切り替わる。初回とキャッシュ再読込み、情報受信後の再選択、経路上のCSの通過と給電、同額、休止、全案不可、給電後に変わる制限速度を検査する。試算時の給電時間は到着予測残量で求める。従来の費用項は選択時残量を使う。

`charging-feasibility` uses a synthetic 0.4 kWh battery to compare 2→3 with 2→21→19→22→3. With destination 10 at 2,600 m, verify actual service at 19 and exit at 10. At 2,100 m, verify direct travel by default and service with a 2% reserve. Cover cold and cached routes, reselection with information, passage versus service, ties, unavailable stations, no feasible plan and a speed limit change affecting onward travel. Feasibility predicts service duration from arrival energy. The existing cost term uses decision-time energy.

`ev-energy` は区間ごとの予備量境界、容量上限、後続の回生を先取りしないことを検証する。`charging-routes` では、残量変更後の古い試算の確定を拒否し、棄却時に乱数・必須経由地・元の経路を保つこと、予測不能と電池不足を区別することを確認する。

`ev-energy` checks reserve boundaries, capacity clipping and rejection before a later descent. `charging-routes` rejects a stale proposal after a battery change, checks that rejected proposals preserve random draws, mandatory waypoints and the active route, and distinguishes unknown forecasts from insufficient energy.

`terminal-section` はData3の単路3→4だけを350 m延ばし、候補4の距離費用の差と候補19の費用が変わらないことを確認する。通常の経路探索ではファイルキャッシュも再読込する。`charging-routes` はA*・階層型A*・Dijkstraで経由地13への進入方向を比較し、起点の残距離と各区間の累積費用を単路長・交差点内距離から検算する。終端は交差点進入までとし、転向は次の区間で一度だけ扱う。

`terminal-section` extends only section 3→4 in Data3 by 350 m. Check the change at candidate 4 and the unchanged cost to 19, including a file cache reload for ordinary routing. `charging-routes` compares approaches to waypoint 13 in A*, hierarchical A* and Dijkstra. It checks remaining and cumulative distances against section and junction lengths. Each leg ends before entering the junction. The next leg includes the turn once.

### 階層間の移動費用 / Movement costs across ranks

`routing-ranks` は経路 1→10→11→15→12→14→13→2 の6交差点で、直進・左折・右折1回につきそれぞれ2・7・13を距離費用に加える。11・12・14の相対方向を直進3回、左折3回、右折3回、左・右・左に変え、加算額12・27・45・33を検査する。階層の昇降は0回とし、ランク1・2で実際に集約リンクを通ることを確認する。旧方式のキャッシュは読み飛ばし、再探索する。

`routing-ranks` charges 2 per straight movement, 7 per left turn and 13 per right turn at the six junctions on 1→10→11→15→12→14→13→2. Set the directions at 11, 12 and 14 to three straight movements, three lefts, three rights or left–right–left. The respective additions to distance cost are 12, 27, 45 and 33. Rank changes are free. The test verifies that the chosen path uses aggregates at ranks 1 and 2. Routes saved under the old cost convention are skipped and recomputed.

### 充電経路の確定と実入庫 / Committing and driving a charging detour

`charging-routes` で、失敗した試算や必須経由地が変わった試算の確定を拒否し、変更・再選択・取消で経路の継ぎ足しや再抽選がないことを確認する。

`charging-routes` checks that failed or stale proposals cannot be committed and that changing, repeating or cancelling a stop replaces the path without another routing draw.

`station-detour` はData3の0→4で、19を必須経由地に指定せずに実行する。単一の急速CSと `RANDOM` を使い、情報取得率0・1の両方で選択先を19に固定する。初期SoCは20%、充電完了まで観測するため出力は1,200 kWとする。3→16→19→16→3→4の5感知器、入庫記録、施設の充電完了台数、実際の退場地点を照合する。`COST` の自由選択と19→16を禁止した場合も別々に試す。

`station-detour` uses Data3 from 0 to 4 without a mandatory visit to 19. A single fast station and `RANDOM` pin selection to 19 at information rates 0 and 1. The test driver sets initial SoC to 20% and uses 1,200 kW to observe completion in a short run. It compares five detectors along 3→16→19→16→3→4, admission records, completed service count and actual exit. Separate runs cover free `COST` choice and a prohibited return from 19 to 16.

```sh
(cd build-tests && ctest -R 'charging-routes|station-detour' --output-on-failure)
```

### 急速CSの入出庫と道路観測 / Fast-station visits and road observations

独立したビルドで `BUILD_TESTING` を有効にする。Data3の交差点19で、充電なしの通過、通過型・行き止まり型の急速CSへの入庫、待機あり・なしを比較する。30秒の観測窓ごとに、上流単路の走行を残し、構内の待ち・給電が方向別の通過台数と旅行時間に入らないことを検証する。

Enable `BUILD_TESTING` in a separate build. At node 19 on Data3, compare a through movement without a station with queued and unqueued visits to both through and dead-end fast stations. Check each 30 s window for approach traffic, directional counts and travel times. On-site waiting and service appear only in the trip's charging records.

`station-passage` は通常車と非充電EVの往復をCSの有無で比較し、3感知器と実際の退場地点を照合する。19が目的地の場合と、厳密モードで唯一の進路を禁止した場合も確認する。`station-flow` は終点で充電する場合も検証する。

`station-passage` compares ordinary vehicles and non-charging EVs in both directions with and without a station. It checks three detectors and the actual exit, including trips ending at 19 and a blocked sole movement in strict mode. `station-flow` also tests charging at the destination.

```sh
cmake -S . -B build-tests -DPLATFORM=novis -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-tests --target station-flow-driver -j4
(cd build-tests && ctest -R '^station-flow$' --output-on-failure)
```

### 入退庫と探索の並列試験 / Concurrent station access

普通・急速CSで入退庫と充電を並行に行い、待機列、接続、先着順の繰上げ、処理台数、同じ刻みでの電池増分とCS合計を照合する。集計は試験側で刻みごとに初期化する。他車の残量更新中に10万回探索しても待ちの公開値は60秒で、次の更新時に30秒になる。生の充電器ポインタは並列処理の終了後にのみ検査する。

Run simultaneous admissions, departures and charging at normal and fast stations. Check membership, port assignments, FIFO promotion, service counts and battery gains against the station total after a test-side reset each step. Across 100,000 routing evaluations during another EV's update the published wait stays at 60 s, then changes to 30 s on refresh. Inspect raw port pointers only after joining the workers.

```sh
cmake --build build-tests --target charging-concurrency-test -j4
(cd build-tests && ctest -R '^charging-concurrency$' --output-on-failure)
# Linux, GCC, ThreadSanitizer
cmake -S . -B build-tsan -DPLATFORM=novis -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread -no-pie"
cmake --build build-tsan --target charging-concurrency-test -j4
(cd build-tsan && TSAN_OPTIONS=halt_on_error=1 ctest -R '^charging-concurrency$' --output-on-failure)
```

### 経路探索 / Routing

```sh
cmake -S . -B build -DPLATFORM=novis -DCMAKE_BUILD_TYPE=Release
cmake --build build --target advmates-calc routing-probability-test vehicle-restriction-test horizontal-expansion-test cache-approach-test -j4
cmake --build build --target strict-routing-driver -j4
build/solver/routing-probability-test
build/solver/vehicle-restriction-test
build/solver/horizontal-expansion-test
build/solver/cache-approach-test
python3 -B solver/test/routing_probability.py build/solver/advmates-calc -v
python3 -B solver/test/vehicle_restriction.py build/solver/advmates-calc -v
python3 -B solver/test/route_observation.py build/solver/advmates-calc -v
python3 -B solver/test/base_rank.py build/solver/advmates-calc -v
python3 -B solver/test/goal_approach.py build/solver/advmates-calc -v
python3 -B solver/test/cache_approach.py build/solver/advmates-calc -v
python3 -B solver/test/strict_routing.py build/solver/advmates-calc -v
```

車種制限の単体試験では、3つの規則を左右どちらから合成しても個別判定の論理積に一致することを確認する。走行試験では単路同士、転向同士、単路と転向の組合せを調べる。1つの規則の中では許可リストが優先される。

The restriction unit test checks that both groupings of three rules agree with the logical AND of their individual decisions. The simulation covers consecutive sections, consecutive turns and combinations of sections and turns. The allow list takes precedence within a single rule.

### 最下層の水平展開 / Base-rank horizontal expansion

`horizontal-expansion-test` は階層A*、通常A*、Dijkstraの展開判定と乱数呼出回数を検査する。最下層で両端に上位ノードがある場合、両A*は上位に委譲し、Dijkstraは最下層で判定する。出辺がないゴールでも進入単路の費用を計上する。進入時の抽選を引き継がない通常の水平展開では、通行規制を確認したうえで、最下層では探索確率が0と1の間の場合だけ1回、上位層では従来どおり1回抽選する。

`horizontal-expansion-test` checks the expansion decision and draw count for hierarchical A*, A* and Dijkstra. At rank zero both A* variants delegate links with two upper endpoints. Dijkstra evaluates them at rank zero. Even an isolated goal includes the terminal section cost. For ordinary horizontal expansion without a prior approach draw, check permissions and draw once at rank zero only for probabilities strictly between zero and one. Higher ranks retain one draw for permitted candidates.

`base_rank.py` は既定の階層A*で経由地14の有無を比較する。11→12を避けて14を経由する場合、13→14から12→11を逆向きに戻り、10→21→22→13を合計2回通る。全方向の通過順と実退出先を照合する。

`base_rank.py` runs the default hierarchical A* with and without waypoint 14. Avoiding 11→12 while visiting 14 requires entering via 13→14, returning via 12→11 and traversing 10→21→22→13 twice in total. The test checks the full sequence of directed passages and the actual exit.

### 経由地と終点への進入 / Approaching waypoints and destinations

通常探索では、到達したゴール候補の進入単路について車種規制と探索確率を調べる。禁止または確率0なら棄却し、通行可能で確率1なら採用できる。どちらもゴール判定に乱数を使わない。中間確率では向き付き単路ごとに1回抽選する。同じ単路を別の階層で見るときや、採用した単路を次区間の始点として水平展開するときは、抽選値を再利用する。転向の通行規制を確認し、単路とリンクの確率の最小値を同じ乱数と比較する。

In a fresh search, check the vehicle type and routing probability on the incoming section when evaluating a goal. Reject prohibited or zero-probability approaches. Permit an accessible approach at probability one. These goal checks consume no random numbers. For intermediate probabilities, draw once per directed approach. Reuse that draw across ranks and when the selected approach starts the next leg. Check turn permissions and compare the same draw with the lower of the section and link probabilities.

`horizontal-expansion-test` は3方式で抽選回数、再訪、次のリンクにより厳しい確率がある場合、始点と終点が同じで出辺がない場合を検査する。`goal_approach.py` は経由地13の片側・両側規制、終点2への唯一の進入路、経由地の再訪を調べる。進入候補が全滅したときは探索失敗イベントと失敗区間のログを照合する。車両がその後に選ぶ代替行動とキャッシュヒット時の判定は対象外。

`horizontal-expansion-test` checks draw counts, revisits, a stricter outgoing probability and an isolated start that is also the goal in all three routers. `goal_approach.py` exercises one or both approaches to waypoint 13, the only approach to destination 2 and a repeated waypoint. When all candidates fail, compare the search failure event with the failed leg in the log. These tests exclude subsequent vehicle fallback decisions and checks on cache hits.

### 終端での到着判定 / Terminal outcomes

`ctest -R '^(unintended-terminal|terminal-branch)$' --output-on-failure` をビルドディレクトリで実行する。前者は Data1 で走行経路を一時的に差し替え、復帰できる場合と進路確定後の退出を区別する。後者は通常のソルバーで、連続する無信号交差点の間隔・シード・車種を変えて右折を要求する。どちらも1台の流入記録を旧トリップ形式、実退出先と集計結果に照合する。

Run `ctest -R '^(unintended-terminal|terminal-branch)$' --output-on-failure` in the build directory. The first test injects a stale path in Data1 before and after the exit direction is committed. The second uses the standard solver and varies the spacing between two unsignalized junctions, seed and vehicle class for a requested right turn. Both reconcile one inflow record with the legacy trip, physical exit and summary counts.

`route-deviation` は Data3 の 1→2 に流出した直後の大域経路、再探索回数、次車線を通常車とEVで確認する。通常流出では追加探索0回、逸脱では1回。経路の後半に同じ単路が再登場する場合と必須経由地がある場合も試す。充電中継を予定したEVでは到達可能な施設19を維持し、進入禁止時は終点への直行を再選択する。いずれも指定先4での退出まで追跡する。

`route-deviation` checks the global path, search count and next lane immediately after a car or EV enters 1→2 in Data3. Normal exits cause no additional search and deviations cause one, including repeated links and mandatory waypoints. An EV keeps its planned stop at station 19 when feasible and selects a direct route to the goal when access closes. Every trip is followed to exit 4.

`local-rerouting` は1秒・5秒の流入時刻、100 ms・200 msの刻みで通常車とEVの周期要求と実行回数を照合する。`station-flow` では待ちと給電それぞれの10秒境界で周期要求と局所探索が0回であることを確認する。`traffic-counter` の Data1 の1→3は両車種とも24,000 msで退出し、感知器を外しても同じ走行記録になる。

`local-rerouting` compares periodic requests and executed searches for both vehicle classes with insertion at 1 or 5 s and steps of 100 or 200 ms. `station-flow` checks that waiting and charging EVs neither request nor execute a local search at 10 s boundaries. In the Data1 counter test for 1→3, both classes exit at 24,000 ms with identical trip records for each vehicle type with and without detectors.

### A* の状態初期化 / A* state reset

`astar-reset` は Data1、Data3 の通常・階層 A* を同じ探索器で繰り返し使い、単路内、複数単路、到達不能、失敗後の再利用で、経路、費用、初期化後の全状態を照合する。Data3 の直進4単路だけを取り出した全域探索と、シード823で順序を変えた状態配列の試験も行う。階層伝播だけで変更された状態は `astar-queue` で検査する。

`astar-reset` reuses each base and hierarchical A* router on Data1 and Data3 for a single section, a longer trip, a failure, then another trip. It checks path, cost and clean state. It also scans a four-section directed corridor extracted from Data3 and exercises shuffled states with seed 823. `astar-queue` covers labels changed by hierarchy propagation alone.

```sh
cmake --build build --target astar-reset-driver astar-queue-test
python3 -B solver/test/astar_reset.py build/solver/astar-reset-driver --benchmark
```

旧版と比較するには、別の作業ツリーの `solver/test` に同じ `astar_reset_driver.cpp` を置き、`solver/CMakeLists.txt` に既存の `add_solver_scenario(speed-limits)` と並べて `add_solver_scenario(astar-reset)` を記載する。両方を novis Release・BUILD_TESTING=ON でビルドし、上のコマンドに `--reference /path/to/old/astar-reset-driver` を追加する。各経路の全ノードIDと17桁の費用を比較する。

For a baseline, copy the same `astar_reset_driver.cpp` into `solver/test` in a separate older checkout. Add `add_solver_scenario(astar-reset)` alongside `add_solver_scenario(speed-limits)` in its `solver/CMakeLists.txt`. Build both with novis Release and BUILD_TESTING=ON and append `--reference /path/to/old/astar-reset-driver` to compare every path ID and the costs at 17-digit precision.

GCC 9.3、1スレッド、a14af39 → 変更後。実経路は1組1,000回、状態配列は1組6回、各7組の中央値を3実行で再度中央値にした。状態配列はキューへの登録と初期化のみ。常駐メモリは Linux のプロセス単位の最大値。処理時間は環境依存で、CTest の合否には使わない。

GCC 9.3, one thread, a14af39 → revised. Medians across three runs, each reporting the median of seven batches of 1,000 searches or six synthetic sweeps. Synthetic totals cover queue insertion and reset only. Memory is process peak RSS on Linux. Timings vary by machine and do not gate CTest.

| 条件 / Case | 変更数 / Total states touched | 初期化 / Reset µs | 合計 / Total µs | Peak KiB |
|---|---:|---:|---:|---:|
| Data1 A* | 5/24 | 0.937 → 0.434 | 2.743 → 1.984 | 3272 → 3268 |
| Data1 階層 / Hierarchy | 9/24 | 0.993 → 0.535 | 4.736 → 4.175 | 3288 → 3280 |
| Data3 A* | 19/84 | 2.260 → 0.648 | 8.240 → 6.383 | 3632 → 3628 |
| Data3 階層 / Hierarchy | 25/84 | 2.403 → 0.787 | 11.957 → 10.376 | 3664 → 3656 |
| Data3 到達不能 / Unreachable | 3/84 | 2.373 → 0.449 | 3.549 → 1.599 | 3664 → 3656 |
| 全域 / Full corridor | 4/4 | 0.520 → 0.469 | 2.270 → 2.146 | 3664 → 3656 |
| 状態 / Synthetic 1% | 1000/100000 | 7027 → 15 | 7331 → 89 | 31096 → 31112 |
| 状態 / Synthetic 10% | 10000/100000 | 7558 → 1183 | 10175 → 3855 | 31672 → 31844 |
| 状態 / Synthetic 100% | 100000/100000 | 7515 → 7187 | 43183 → 36975 | 36472 → 37024 |

### キャッシュの再利用 / Route cache reuse

メモリ上の経路とファイルから復元した経路に、通常探索と同じ進入方向の候補を使う。次の経由地側からの進入を除外し、A→B→Aの例外を維持する。車種規制・確率0で進入できない候補を利用回数による抽選の前に外す。始点単路や通行可能な進入候補に中間確率があれば、その探索区間はキャッシュを読み書きしない。確率1の迂回路だけを再利用して他の候補の抽選を省いたり、経由地で引き継いだ乱数を無視したりするのを防ぐ。ヒット時は最下層のリンクと終端単路から費用を再計算する。

In-memory and reloaded routes use the same approach directions as a fresh search. Exclude the direction from the next gate, preserving the A→B→A exception. Filter vehicle restrictions and zero probabilities before sampling by use count. If the starting section or any permitted approach has an intermediate probability, bypass lookup and storage for that leg. This keeps a deterministic detour from suppressing another candidate's draw and preserves the draw carried across a waypoint. On a hit, recompute the cost from base-rank links and the terminal section.

経路キーの重みは完全一致で比較するため、ファイルには元の値に戻せる桁数で保存する。`charging-routes` は車両発生前に探索回数を数え、再読込時に再探索がないこと、経由地12・13を含む場合も総費用が一致することを確認する。全重み0と小数重みも検査する。`terminal-section` は急速CS設定を欠く旧ヘッダを棄却した後も、候補費用と選択先が一致することを確認する。

Cache keys compare weights exactly, so the file preserves enough digits to recover each weight. Before any vehicle departs, `charging-routes` counts fresh searches and checks that a reload needs none. It compares total costs with and without waypoints 12 and 13 and covers zero and fractional weights. `terminal-section` verifies candidate costs and the selected station after rejecting a legacy header without fast-station settings.

`cache-approach-test` は3方式で候補の選別と利用回数を検査する。`cache_approach.py` では1台目に経由地13、2台目に13・14を指定する。2台目は再利用の有無にかかわらず22→13から進入する。指定を逆にすると2台目は通常探索で14→13、再利用時には合法な22→13を通る。別プロセスから読み込んだ経路でも通過順・探索失敗・保存後の利用回数を照合する。

`cache-approach-test` checks filtering and use counts in all three routers. In `cache_approach.py`, the first vehicle visits 13 and the second visits 13 then 14. The second vehicle must enter via 22→13 with or without reuse. Reverse the requests and it takes 14→13 on a fresh search but reuses the legal 22→13 detour on a hit. Reload tests check directed passages, search failures and saved counts across solver processes.

`cache-approach-test` は同一車両の複数候補、同じキー・経路の重複集約、更新時の車両ID順と同一ID内の登録順も検査する。1・2・4・8スレッドで同一のキャッシュを検索し、使用回数の補正や重複登録を含めて、各経路の保存回数が実際の選択・登録数と一致することを確認する。並列検索ではロック取得順に抽選するため、同じシードでも各車両が受け取る乱数は変わり得る。

`cache-approach-test` also checks multiple candidates per vehicle, duplicate key/route pairs and renewal order by vehicle ID then registration order. With 1, 2, 4 and 8 threads querying one cache, saved counts must match actual selections and registrations for each route after rescaling. Concurrent draws follow lock acquisition order, so a fixed seed alone does not determine which vehicle receives each draw.

## 走行条件の追加 / Adding scenarios

`routing_fixture.run_case` は一時ディレクトリに道路網を作り、既定では車種 2-1 の1台を 1 から 2 へ走らせる。直進は 10→11→12→14→13、迂回は 10→21→22→13。シードは1、スレッド数は既定で1とし、経路キャッシュの読み書きとメモリ上の再利用を既定で無効にする。

`routing_fixture.run_case` builds a temporary network. By default, one vehicle of type 2-1 travels from 1 to 2 via 10→11→12→14→13 (direct) or 10→21→22→13 (detour). The seed is 1 and the thread count defaults to 1. File cache reads and writes are disabled. In-memory route reuse defaults to zero.

| 引数 / Argument | 入力行 / Input rows |
| --- | --- |
| `vehicles` | `fixedGenerateTable.txt` |
| `probabilities` | `vehicleRoutingProbability.txt` |
| `sections` | `trafficControlSection.txt` |
| `turns` | `trafficControlIntersection.txt` |
| `stations` | `csList.txt`（指定時は充電施設を生成 / Enables charging stations when provided） |
| `cache_probability` | メモリ上の再利用確率 / In-memory reuse probability |
| `threads`, `loops`, `expected_exit` | スレッド数、反復数、期待終了コード / Thread count, loop count and expected process exit code |
| `cache_input`, `write_cache` | `cache/route.txt` の入力バイト列と出力フラグ。出力は `simulate(...).cache` / Input bytes and output flag for `cache/route.txt`. Access output via `simulate(...).cache`. |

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

## 厳格モード / Strict routing

`strict_routing.py` は初回探索、キャッシュ、反復計算を通常の計算用実行ファイルで確認する。走行中の試験だけは同じディレクトリに置いた試験専用の `strict-routing-driver` を使い、ステップ間で規制を追加するか、到達できない経由地を追加して再探索を要求する。急速充電の試験では充電先を11に固定し、入庫後に11→12の出庫を禁止する場合と許可する場合を比較する。試験用の条件変更は通常の実行ファイルには含まれない。

`strict_routing.py` checks initial searches, cache reuse and repeated runs with the normal batch executable. Only the moving-vehicle tests use the adjacent `strict-routing-driver` to add a restriction or request a reroute via an unreachable waypoint between steps. The fast charging test fixes the charging stop at 11 and compares permitting and blocking 11→12 after arrival. These interventions are confined to the test executable.

## 充電 / Charging

```sh
cmake --build build --target advmates-calc charging-test strict-routing-driver -j4
OMP_NUM_THREADS=1 build/solver/charging-test
python3 -B solver/test/normal_charging.py build/solver/advmates-calc -v
python3 -B solver/test/fast_charging.py build/solver/advmates-calc -v
python3 -B solver/test/strict_routing.py build/solver/advmates-calc -v \
  StrictRoutingTest.test_published_station_wait StrictRoutingTest.test_station_time_weights
```

普通CSの定格と制御指令は1台あたりのkWで、収容台数は同時に充電できる台数を表す。指令がなければ定格を使い、指令があれば定格以下に制限する。目標80%までの予測は秒で返す。目標達成済みは0秒、未達で給電できない場合は正の無限大となる。費用を計算する戦略は重みを掛ける前に給電不能の候補を外す。普通CSが目的地なら、給電できなくても通常の到着処理を行う。

Normal station ratings and commands are in kW per EV. Capacity limits the number of simultaneous users. The rating applies by default and caps an explicit command. The estimate to 80% is in seconds. It returns zero for a met target and positive infinity when energy is needed but unavailable. Cost-based strategies reject unavailable charging before applying weights. An EV can still finish its trip at a normal station without charging.

`charging_fixture.hpp` の `configure` は普通・急速CSに共通で、`EV::prepare` に容量と残量をkWhで渡す。実際に接続する車だけを `addEV` で登録する。`chargeStepJ` は1回の給電による電池増分をJで返す。急速CSで目標に達すると出庫に車線が必要になるため、道路網のない単体試験では目標未満に留める。急速CSの対照は2口各60 kW、残り9 kWhと1 kWhの2台で、待ち時間・所要時間・費用の試験にも利用できる。

Use `configure` in `charging_fixture.hpp` for either station type. Pass capacity and current energy in kWh to `EV::prepare`. Register only actual users with `addEV`. The `chargeStepJ` helper returns the battery gain in joules from one charging step. Stay below the target in isolated fast-port tests because departure needs a lane. The fast control uses two 60 kW ports and EVs needing 9 and 1 kWh. Reuse this setup for duration, waiting and cost tests.

`FastPorts::fill(reverse)` で2台の順序を変え、`enqueue()` で待機車を1台追加できる。自車が1 kWhまたは9 kWhを必要とする場合、空き・満車・待機車ありのいずれも給電は60秒または540秒となる。100・200・1,000 msの時間刻みで検査し、待ち時間は別に扱う。経路探索では現在の残量を充電開始時の残量と仮定する。

Use `FastPorts::fill(reverse)` to change the order of the two jobs and `enqueue()` to add a waiter. Requesters needing 1 or 9 kWh require 60 or 540 seconds of service with idle ports, full ports or a queue. Tests cover 100, 200 and 1,000 ms steps and keep waiting time separate. Routing uses current energy as the estimate at service start.

急速CSの待ちは、現時点の列の末尾に加わった車が給電を開始するまでの秒数。各口が空くまでの時間を求め、待機中の車だけを先着順に最も早く空く口へ仮に割り当てる。出力一定、切替時間ゼロとし、走行中の列の変化は予測しない。空きがあれば0秒、充電口がない場合や全口停止時は正の無限大とする。

The fast-station wait is the time in seconds until a new arrival at the back of the current queue can start charging. Assign each waiter in FIFO order to the earliest available port in the prediction. Assume constant power, zero changeover time and no forecast of queue changes during travel. A free port gives zero seconds. No ports or disabled power gives positive infinity.

| 2口各60 kW、充電中の残り9・1 kWh / Two 60 kW ports, 9 and 1 kWh left | 待ち [s] / Wait [s] |
| --- | ---: |
| 待機なし / No waiters | 60 |
| 待機1 kWh / Queued 1 kWh | 120 |
| 待機1、8 kWh / Queued 1, 8 kWh | 540 |
| 待機1、8、2 kWh / Queued 1, 8, 2 kWh | 600 |

`publishedWait` は並列行動中に残量と列が変化しても更新前の60秒を読み、次の更新で90秒となることを確認する。`test_published_station_wait` では試験用ドライバが30秒おきに発生する50 kWhのEV 4台の残量をステップ間で設定する。先行3台の充電先を12に固定し、4台目が `WAITING_SUM_COST` で参照する `Wait` [s] を1・2スレッドで比較する。

`publishedWait` checks that readers see 60 s during parallel actions and 90 s after refreshing both energy and queue state. In `test_published_station_wait`, the driver sets the energy of four 50 kWh EVs between steps, with arrivals at the origin 30 s apart. Direct the first three to station 12 and compare the fourth EV's `WAITING_SUM_COST` log term `Wait` [s] with one and two threads.

`CSNodeBase::chargingDurationSeconds(capacityJ, startJ, targetJ, powerKW)` で、車両を変更せず目標を比較できる。60 kWで10 kWhから15・40・15 kWhへの試算は順に300・1,800・300秒となる。

Use `CSNodeBase::chargingDurationSeconds(capacityJ, startJ, targetJ, powerKW)` to compare targets without changing a vehicle. From 10 kWh at 60 kW, trials with targets of 15, 40 and 15 kWh take 300, 1,800 and 300 seconds respectively.

`normal_charging.py` はData1の1→3で収容1・100・200台を比較する。走行消費を含め600秒以内に充電完了を確認できるよう、試験用に電池を1 kWhとする。滞在時間はトリップ出力の第4列から第6列を引いた値で、入出庫処理を含む。給電できない場合は、実際の入庫がなく目的地に到着することを確認する。

`normal_charging.py` compares capacities of 1, 100 and 200 on Data1 from 1 to 3. A 1 kWh battery allows completion within 600 seconds including energy used on approach. Dwell time is trip column 4 minus column 6, including entry and exit processing. With no service, verify arrival without a charging visit.

`fast_charging.py` はData3の16と10の間に急速CS 19を追加する。0→4、シード107、COST戦略で最初の選択を調べる。60 kWの空き口があるとき、充電時間の重みが0・1なら19、6なら直行となる。出力0なら重み0でも直行する。ログの `ChgTime` は重みを掛けた後の値である。

`fast_charging.py` inserts fast station 19 between 16 and 10 on Data3. Check the first COST decision from 0 to 4 with seed 107. With a free 60 kW port, weights of 0 and 1 select station 19 and a weight of 6 selects the direct trip. At zero power even a zero weight selects the direct trip. The logged `ChgTime` includes the weight.

### CS選択の費用内訳 / Station choice costs

`vehicleRoutingParam.txt` は7列と8列を混在できる。2列目の `TIME` は道路走行、6列目の `CS_TIME` は給電、任意の8列目 `CS_WAIT_TIME` は待ちの重み [cost/s]。7列目の `CS_YEN` は設定価格への重み。7列の場合は給電の重みにかかわらず待ちの重みを1とする。設定ファイルがない場合や有効行がない場合も、距離重視・時間重視の両方で待ちの重みは1、給電と価格の重みは0。8列目には0以上の有限値を指定する。道路経路のキャッシュは先頭7列を使う。

`vehicleRoutingParam.txt` accepts a mix of seven- and eight-column rows. Columns 2 (`TIME`), 6 (`CS_TIME`) and 8 (optional `CS_WAIT_TIME`) weight road travel, service and waiting in cost/s. Column 7 (`CS_YEN`) weights the supplied price. Seven-column rows always use a wait weight of 1. With no file or no valid row, both the distance and travel-time defaults weight waiting at 1 and service and price at 0. Column 8 accepts finite nonnegative values. The road route cache uses the first seven columns.

| 設定例 / Row | 給電60秒 / 60 s service | 待ち60秒 / 60 s wait |
| --- | ---: | ---: |
| `0,1,0,0,0,0,0` | 0 | 60 |
| `0,1,0,0,0,0.5,0` | 30 | 60 |
| `0,1,0,0,0,0.5,0,0` | 30 | 0 |
| `0,1,0,0,0,0.5,0,2` | 30 | 120 |

| 戦略 / Strategy | 道路経路 / Road route | 給電・価格 / Service and price | 待ち / Wait |
| --- | --- | --- | --- |
| `COST` | 候補まで / To candidate | ✓ | — |
| `SUM_COST` | 候補経由で目的地まで / Via candidate to destination | ✓ | — |
| `WAITING_SUM_COST` | 候補経由で目的地まで / Via candidate to destination | ✓ | ✓ |

費用を比較する3戦略では `cost = Route + ChgTime + Yen + WaitCost`、`Route = Road + PassCost`。重み付け前の秒数は `ChargeSeconds` と `Wait` に残す。待ちを評価しない場合の `Wait` は0。各項の費用単位は経路の重みに従う。

For the three cost strategies, `cost = Route + ChgTime + Yen + WaitCost` and `Route = Road + PassCost`. Raw durations are `ChargeSeconds` and `Wait` in seconds. Strategies that skip waiting report zero for `Wait`. Cost units follow the routing weights.

| 事象 / Event | 計上位置 / Boundary | PassCount | PassCost [cost] | 充電関連項 / Service terms |
| --- | --- | ---: | ---: | --- |
| 通常の目的地へ直行 / Ordinary destination | 到着 / Arrival | 0 | 0 | なし / None |
| 選択した急速CSで充電 / Selected fast stop | 入庫と直後の出発 / Visit and departure | 0 | 0 | 給電・価格・対象時の待ちを1回 / Service, price and applicable wait once |
| 許可された非充電通過 / Permitted unserved pass | その交差点を出る移動 / Outgoing movement | 1 | m × DISTANCE + s × TIME | なし / None |
| 普通・急速CSが充電先兼終点 / Charging destination | 到着 / Arrival | 0 | 0 | 給電・価格・対象時の待ちを1回 / Service, price and applicable wait once |

表は各事象の増分。直行でも途中で急速CSを通過すれば加算する。`COST` は候補への到着まで、合計費用の2戦略は終点までの通過を数える。階層の切替、単なるゲート分割では加算しない。追加距離・秒数の既定値は両方0で、通過回数は費用0でも数える。

Each row is an increment. A direct trip can still cross a fast station. `COST` counts passes up to arrival at the candidate. The two sum strategies continue to the destination. Rank changes and leg splits add nothing. Extra metres and seconds default to zero. A free crossing still counts.

[`csList.txt` の設定例 / Configuration examples](../../README.md) を参照。`station-access` は通常車・非充電EVを一本道と迂回路で比較する。`station-policy` は行き止まり判定、終点、必須経由、設定変更時のキャッシュ再読込、不正入力を検査する。急速CSのある網ではキャッシュ先頭行にID、通過可否、追加距離、追加秒数を記録する。旧形式や設定の違うファイルは読み飛ばす。

`station-access` compares regular vehicles and non-charging EVs with and without a bypass. `station-policy` checks dead ends, final arrivals, mandatory stops, changed policies and invalid input. On maps with fast stations, the cache header includes each station ID, effective permission, extra metres and seconds. The reader skips older files and files with mismatched policies.

`station-boundaries` はData3で3戦略と4種類の終点を検査する。`charging-routes` は経路を固定し、急速CSが0・1・2箇所の場合について、一括探索、経由地での分割、充電指定、キャッシュ再読込を照合する。

`station-boundaries` checks three strategies and four destination cases on Data3. `charging-routes` fixes the physical path with zero, one or two fast stations and compares one leg, split legs, a service stop and a cache reload.

`routing-ranks` では11・12・14に最大3施設を置く。15の支線を片側1車線と2車線に切り替え、ランク2での再集約と直接・集約リンクの混在をそれぞれ検査する。非充電で3施設を通る場合、距離・時間の加算分は117 m・148 s相当で、重み2・3なら追加費用は678。終点到着と指定した充電訪問には加算しない。

`routing-ranks` places up to three stations at 11, 12 and 14. Varying the spur at 15 between one and two lanes per direction exercises nested aggregation and mixed direct and aggregate links at rank 2. Passing all three without charging adds the equivalents of 117 m and 148 s, or 678 cost units at weights 2 and 3. Arrivals and nominated charging visits are exempt.

`stationCosts` は100・200・1,000 ms刻みで費用と順位を照合する。6列目と8列目をともに20/60円毎秒とすると、給電300秒は100円、待ち60秒は20円になる。`test_station_time_weights` は4台の走行試験で各戦略の換算式と選択先を100・200 ms刻みで比較する。`test_legacy_and_explicit_wait_weights` は7列と8列の待ち費用を比較し、`test_wait_weight_preserves_legacy_cache` は8列目を変えても既存経路を再利用できることを検証する。

`stationCosts` checks scores and ranking at 100, 200 and 1,000 ms. Setting both columns 6 and 8 to 20/60 JPY/s gives JPY 100 for 300 s of service and JPY 20 for 60 s of waiting. `test_station_time_weights` checks each strategy’s conversion and selected candidate in the four-EV simulation at 100 and 200 ms. `test_legacy_and_explicit_wait_weights` compares seven- and eight-column costs. `test_wait_weight_preserves_legacy_cache` checks reuse of an existing route across wait weights.
