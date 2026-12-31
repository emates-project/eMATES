# 設定ファイルと既定値 / Settings and defaults

[最初の実行 / Quick start](quickstart.md) · [既定値 / Defaults](../../solver/GVInitializer.cpp) · [読込処理 / Parser](../../solver/io/GVReader.cpp) · [起動処理 / Startup](../../solver/AppMates.cpp)

## 設定が決まる順序 / How settings are resolved

1. データディレクトリは作業ディレクトリ `./` が初期値です。作業ディレクトリの `dataPath.txt` に `DATA_DIRECTORY=...` があればそれを使い、`-d` があればそちらを優先します。末尾に `/` が補われます。<br>
   The data directory starts at `./`. A `DATA_DIRECTORY=...` entry in the working directory's `dataPath.txt` overrides it. The `-d` argument takes precedence. A trailing `/` is added as needed.
2. 既定値を登録し、データディレクトリ直下の `init.txt` があれば読み込みます。`-q` は先に処理されるため、`FLAG_VERBOSE=true` で詳細表示に戻る場合があります。<br>
   The solver registers defaults and reads `init.txt` in the data directory if present. It handles `-q` early, so `FLAG_VERBOSE=true` can restore verbose output.
3. 通常のコマンドライン引数がファイルの値を上書きします。たとえば `--gen-ev` は EV と充電施設の両方を有効にします。観測器の一括指定には後述の制限があります。<br>
   Most command-line options then override file values. For example, `--gen-ev` enables both EVs and charging stations. See the monitor limitations below.

## init.txt の書式 / File syntax

- 1行に `KEY=value` を1件書きます。キーの大文字・小文字を区別します。`#` 以降と空白・タブは取り除かれます。値を引用符で囲まず、空白や `=` を含むパスは避けてください。<br>
  Write one `KEY=value` per line. Keys are case-sensitive. Comments starting with `#`, spaces and tabs are removed. Leave values unquoted and avoid paths containing spaces or `=`.
- `Flag` は `true` / `false` を使います。真偽値の大文字・小文字は問いません。`Numeric` は単位記号を付けずに書き、`String` は文字列をそのまま書きます。同じキーと型なら後の行が有効です。<br>
  Use `true` or `false` for a `Flag` (case-insensitive), a number without units for `Numeric` and plain text for `String`. The last entry for the same key **and type** wins.
- 登録型に従って検査します。真偽値の `1` / `0`、`30km` など単位付きの数値、非有限値と数値の範囲外は計算前に拒否します。文字列なら `001` や `true` も文字列のままです。未知キーはファイル名・行番号とともに警告し読み飛ばします。表示用・ビルド依存の設定も型を確認しますが、対応機能が無効なら使われません。<br>
  Settings use their registered types. Numeric flags (`1` or `0`), unit suffixes such as `30km`, nonfinite numbers and numeric overflow stop startup. String fields preserve literal text such as `001` or `true`. Unknown keys produce a file and line warning and are skipped. Display and build-specific settings are type-checked even when their features are inactive.
- `MAX_TIME` はミリ秒単位の符号なし整数です。`EV_ROUTING_RESERVE_SOC` は値全体が区間 [0, 1] の有限数でなければエラーで終了します。その他の値も表の単位・範囲を守ってください。<br>
  Use unsigned integer milliseconds for `MAX_TIME`. The entire `EV_ROUTING_RESERVE_SOC` value must parse as a finite number in [0, 1] or the run terminates. Observe the units and ranges below even where the parser does not enforce them.

## 表の見方 / Reading the tables

- 通常の `a / b` は計算版と可視化版の順です。`NUM_THREAD` だけは OpenMP 有効時と無効時の順です。`†` は既定値の登録がある一方、現在のソルバーにそのキーの直接の読取箇所を確認できない項目です。<br>
  Paired values `a / b` refer to the batch solver and visualizer, respectively. For `NUM_THREAD` they mean builds with and without OpenMP. A `†` marks a registered setting for which no direct reader of that key was found in the solver.
- `D/` はデータディレクトリ、`R/` は初回が `D/result/`、2回目以降は `D/result2/`、`D/result3/` … です。これらは表記用の略号です。パスを上書きしても `D/` は自動で付きません。`stripDataDir` を使う読込処理では、パスの先頭がデータディレクトリの文字列と一致しないと終了します。<br>
  `D/` denotes the data directory. `R/` denotes `D/result/` on the first run and `D/result2/`, `D/result3/` and so on for subsequent loops. These abbreviations are for the tables only. File overrides receive no automatic prefix. Readers using `stripDataDir` require the exact data directory prefix or they abort.
- キーに `DIRECTORY` が含まれる行は `init.txt` では無視されます。`GV_INIT_FILE` も読込開始後に変更しても再読込されません。<br>
  `init.txt` ignores keys containing `DIRECTORY`. Changing `GV_INIT_FILE` inside it does not trigger a second read.

## 実行と需要 / Run and demand

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `DATA_DIRECTORY` | String | `D/` | データの基準ディレクトリ。起動時に選択 | Data directory selected at startup |
| `GV_INIT_FILE` | String | `D/init.txt` | 初期設定ファイル | Startup settings file |
| `MAX_TIME` | uint | `3600000 / 60000` | 終了時刻 [ms] | End time [ms] |
| `NUM_LOOPS` | Numeric | `1` | 計算版の反復回数。正の整数 | Batch run count, positive integer |
| `NUM_THREAD` | Numeric | `0 / 1` | 非負整数。0 なら OpenMP の指定を維持。正の `-c` が最優先 | Nonnegative integer. Zero keeps the OpenMP runtime setting. A positive `-c` takes precedence |
| `FLAG_VERBOSE` | Flag | `true` | 進行状況や設定の表示 | Print status and settings |
| `FLAG_MORE_VERBOSE` | Flag | `false` | 詳細表示時に追加情報も表示 | Print extra details in verbose mode |
| `FLAG_INPUT_MAP` | Flag | `true` | 地図読込。false の場合はサンプル未実装のため終了 | Read the map. Setting false exits because the sample scenario is unavailable |
| `FLAG_INPUT_SIGNAL` | Flag | `true` | 信号の設置 | Install traffic signals |
| `FLAG_INPUT_VEHICLE` | Flag | `true` | 車両発生表を読み込む。ランダム発生の設定は独立 | Read generation tables. Random demand is controlled separately |
| `FLAG_GEN_RAND_VEHICLE` | Flag | `true` | 発生交通量の指定がない区間をランダム発生で補う | Fill unspecified OD demand periods with random generation |
| `FLAG_GEN_VEHICLE_EQUAL_INTERVAL` | Flag | `false` | 等間隔で車両を発生させる | Generate vehicles at equal intervals |
| `RANDOM_OD_FACTOR` | Numeric | `1.0` | ランダム発生交通量の倍率 | Multiplier for random demand |
| `TABLED_OD_FACTOR` | Numeric | `1.0` | 表で指定した発生交通量の倍率 | Multiplier for tabulated demand rates |
| `DEFAULT_TRAFFIC_VOLUME_WIDE` | Numeric | `660` | 3車線以上の標準発生交通量 [台/h] | Default volume for at least three lanes [vehicles/h] |
| `DEFAULT_TRAFFIC_VOLUME_NORMAL` | Numeric | `440` | 2車線の標準発生交通量 [台/h] | Default volume for two lanes [vehicles/h] |
| `DEFAULT_TRAFFIC_VOLUME_NARROW` | Numeric | `125` | 1車線の標準発生交通量 [台/h] | Default volume for one lane [vehicles/h] |

## EV と充電施設 / EVs and charging stations

`--gen-ev` を使う場合は `csList.txt` を用意します。施設がなければ空ファイルで構いません。EV の発生には対応する車種と発生需要も必要です。長いオプションを使えない `USE_MINGW` ビルドでは、`init.txt` に `FLAG_GEN_EV=true` と `FLAG_GEN_CS=true` を別々の行に書くと同じ設定になります。

Supply `csList.txt` when using `--gen-ev`. It may be empty if there are no stations. Generating EVs also requires the corresponding vehicle types and demand. Builds with `USE_MINGW` lack long options. Set `FLAG_GEN_EV=true` and `FLAG_GEN_CS=true` on separate lines in `init.txt` for the same effect.

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `FLAG_GEN_EV` | Flag | `false` | EV 車種の登録と EV としての生成を有効化 | Enable EV type registration and EV generation |
| `FLAG_GEN_CS` | Flag | `false` | 充電施設を配置し、施設一覧を読み込む | Load the station list and place charging stations |
| `CS_LIST_FILE` | String | `D/csList.txt` | 充電施設一覧。施設を配置する場合に必須 | Station definitions, required when station placement is enabled |
| `RECEIVE_WAITING_INFO_RATE` | Numeric | `0.00` | 待ち情報を受け取る EV の確率 [0, 1] | Probability that an EV receives queue information [0, 1] |
| `CS_SELECTION_RULE` | String | `ARGMIN` | 最小費用選択または `TOP_K_LOGIT` | Minimum cost or `TOP_K_LOGIT` |
| `CS_LOGIT_K` | Numeric | `3` | 急速 CS の上位件数、正の整数 | Positive integer number of fast stations |
| `CS_LOGIT_TEMPERATURE` | Numeric | `1.0` | 正の温度、一般化費用と同じ単位 | Positive temperature in generalized cost units |
| `FLAG_KEEP_CHARGING_TARGET` | Flag | `false` | 再評価時も到達可能な目標を保持 | Keep an existing feasible target on re-evaluation |
| `FLAG_COMPARE_CHARGING_ACTIONS` | Flag | `false` | 域内・域外・目的地・無充電の選択を円建てにする | Compare local, external, destination and no-charge plans in JPY |
| `EV_ACTION_YEN_PER_SECOND` | Numeric | `0` | 時間価値 [円/s] | Value of time [JPY/s] |
| `EV_ACTION_TERMINAL_SOC` | Numeric | `0` | 域内終点の希望残量比 [0,1] | Desired final SOC for an internal destination [0,1] |
| `EV_ACTION_SHORTFALL_YEN_PER_KWH` | Numeric | `0` | 終端不足の費用 [円/kWh] | Residual shortfall cost [JPY/kWh] |
| `EV_ACTION_ACTIVITY_SECONDS` | Numeric | `0` | 目的地給電と重なる活動時間 [s] | Activity overlapping destination service [s] |
| `FLAG_DELAYED_CS_WAIT_INFO` | Flag | `false` | 急速 CS の観測・配信と受信資格を明示的に適用 | Apply observation, delivery and eligibility rules to fast-station waits |
| `CS_WAIT_OBSERVATION_INTERVAL_MS` | Numeric | `0` | 観測周期 [ms]。0 は毎刻み | Observation period [ms]. Zero samples every step |
| `CS_WAIT_DELIVERY_DELAY_MS` | Numeric | `0` | 観測から配信までの遅延 [ms] | Delay from observation to delivery [ms] |
| `CS_WAIT_MAX_AGE_MS` | Numeric | `0` | 観測からの有効期間 [ms]。0 は無期限 | Maximum age from observation [ms]. Zero disables expiry |
| `CS_WAIT_FALLBACK_SECONDS` | Numeric | `0` | 未受信・情報欠損時の仮定待ち時間 [秒] | Assumed wait for missing or unusable information [s] |
| `CS_RESELECT_PERIOD_MS` | Numeric | `0` | 充電先の周期再評価 [ms]、0 は周期なし | Periodic station review [ms], zero disables the timer |
| `CS_RESELECT_MIN_INTERVAL_MS` | Numeric | `0` | 通常の再評価の最小間隔 [ms] | Minimum interval between ordinary decisions [ms] |
| `FLAG_GATE_CS_RESELECTION` | Flag | `false` | 周期が正のとき情報受信車の通常判断を期限まで待つ | With a positive period, replace ordinary receiver checks with deadlines |
| `FLAG_STAGGER_CS_RESELECTION` | Flag | `false` | 車両 ID で周期の位相を分散 | Offset deadlines deterministically by vehicle ID |
| `FLAG_CS_RESELECT_ON_INFO` | Flag | `false` | 現目標の待ち情報の新たな配信を再評価の契機にする | Request a review on a fresh delivered wait for the current station |
| `CS_SWITCH_MIN_GAIN` | Numeric | `0` | 現目標からの切替に必要な改善幅 [一般化費用] | Minimum improvement in generalized cost to change station |
| `CS_SWITCH_MIN_INTERVAL_MS` | Numeric | `0` | 前回の目標変更からの切替禁止期間 [ms] | Hold period [ms] since the last committed target change |
| `FLAG_PROACTIVE_CHARGING` | Flag | `false` | 残量閾値を待たず、出発時に充電計画を比較 | Compare charging plans at departure before the low-SoC trigger |
| `EV_CHARGING_TRIGGER_SOC` | Numeric | `0.2` | 走行中に充電探索を要求する SoC の閾値 (0, 1]。閾値未満で要求 | On-road search trigger in (0, 1]. Request strictly below this SoC |
| `CS_DEFER_POINTS` | String | `""` | 再判断できる交差点 ID のカンマ区切り一覧 | Comma-separated intersection IDs for a later review |
| `CS_DEFER_MAX_MS` | Numeric | `1800000` | 先送りの期限 [ms]、0 で先送りなし | Review deadline from deferral [ms], zero disables deferral |
| `CS_SEARCH_STRATEGY_RECV_INFO` | String | `WAITING_SUM_COST` | 情報を受け取る EV の施設選択方式 | Station strategy for EVs receiving information |
| `CS_SEARCH_STRATEGY_ORDINAL` | String | `WAITING_SUM_COST` | その他の EV の施設選択方式 | Station strategy for other EVs |
| `FLAG_CHECK_EV_ROUTE_ENERGY` | Flag | `true` | 充電経路の比較・再評価時に予測残量を検査 | Check predicted battery energy when comparing and rechecking charging plans |
| `FLAG_FORECAST_EV_ACCELERATION` | Flag | `false` | 予測の最初の単路で現在速度からの加速を考慮 | Include acceleration from the current speed on the first forecast section |
| `FLAG_SCORE_CS_AT_ARRIVAL` | Flag | `false` | 予測が有効なとき到着時の残量で給電時間を採点 | Use forecast arrival energy to score service time when available |
| `FLAG_SELECT_CS_QUANTITY` | Flag | `false` | 急速 CS での希望充電量を選択し、経路の残量検査を有効化 | Choose a fast-station purchase and require route energy checks |
| `CS_QUANTITY_PRICE_PER_KWH` | Numeric | `0` | 現在の急速 CS の交流側単価 [円/kWh] | Current AC energy price [JPY/kWh] |
| `CS_QUANTITY_LATER_PRICE_PER_KWH` | Numeric | `0` | 後続補給の電池側単価 [円/kWh] | Later battery energy price [JPY/kWh] |
| `CS_QUANTITY_TARGET_SOC` | Numeric | `0.8` | 希望量の候補に含める出発時 SoC [0,1] | Include this departure SoC as a candidate [0,1] |
| `CS_QUANTITY_FINAL_SOC` | Numeric | `0` | 後続補給で満たす終端 SoC [0,1] | Final SoC after later replenishment [0,1] |
| `CS_QUANTITY_LIMIT_SECONDS` | Numeric | `0` | 1訪問の給電時間上限 [秒]。0 は無制限 | Service limit per visit [s]. Zero disables the limit |
| `CS_QUANTITY_BUDGET_YEN` | Numeric | `0` | 1訪問の予算上限 [円]。0 は無制限 | Budget per visit [JPY]. Zero disables the limit |
| `CS_QUANTITY_YEN_PER_SECOND` | Numeric | `0` | 同じ施設で希望量を比較する時間価値 [円/秒] | Value of time when comparing quantities at one station [JPY/s] |
| `FLAG_USE_EV_LINK_ENERGY` | Flag | `false` | 残量予測に方向別の確定済み消費実績を使う | Use closed directional observations in EV route energy forecasts |
| `FLAG_USE_EV_EXTERNAL_CS` | Flag | `false` | 明示した出口からの域外旅程を評価 | Evaluate continuations beyond designated exits |
| `EV_EXTERNAL_CS_PURPOSE` | String | `DEFAULT` | シナリオで評価する移動目的 | Trip purpose for this scenario |
| `EV_LINK_ENERGY_MIN_SAMPLES` | Numeric | `3` | 実績平均だけを使う最小の完走件数。正の整数 | Positive integer number of traversals required for a fully observed estimate |
| `EV_ROUTING_RESERVE_SOC` | Numeric | `0.0` | 使用可能容量に対する予備量の比率 [0, 1]。閾値方式の残量検査では探索閾値未満 | Reserve fraction of usable capacity [0, 1]. Below the trigger for threshold-based energy checks |
| `EV_COMM_PREDICTION_TIME_SLOT` | Numeric | `3` | 充電施設の履歴スロット数。現在分を含み、1 以上で int に収まる整数。範囲外や小数は起動時に拒否 | Station history slots including the current slot. Must be a positive integer representable as int. Fractional or out-of-range values fail at startup |
| `EV_AUXILIARY_FILE` | String | `D/evAuxiliary.txt` | 車種別の補機電力設定。任意 | Optional auxiliary loads by vehicle type |
| `EV_EXTERNAL_CS_FILE` | String | `D/evExternalCS.txt` | 域外旅程の設定 | External trip profiles |
| `EV_BATTERY_FILE` | String | `D/evBattery.txt` | 車種別の電池設定。任意 | Optional battery settings by vehicle type |
| `CS_SITE_POWER_FILE` | String | `""` | 施設合計の電力上限。空なら制限なし。相対パスは作業ディレクトリ基準 | Site power limits. Empty disables the cap. Relative paths start in the working directory |
| `EV_CHARGING_CURVE_FILE` | String | `D/chargingCurve.txt` | 車種・SoC別の受電上限。任意 | Optional battery-side charging limits by EV type and SoC |
| `EV_DRIVETRAIN_FILE` | String | `D/evDrivetrain.txt` | 車種別の駆動・回生設定。任意 | Optional propulsion and regeneration settings by vehicle type |

### 充電先の選択 / Choosing a station

EV 生成と残量検査が有効な閾値方式では `EV_ROUTING_RESERVE_SOC` を `EV_CHARGING_TRIGGER_SOC`（既定 0.2）より小さくします。希望量選択でも残量を検査します。`init.txt` と `--gen-ev` を反映してから検査し、矛盾があれば計算開始前に終了します。`FLAG_PROACTIVE_CHARGING=true` で出発時に判断する場合は予備量に [0, 1] を指定できます。実際の到達可否は[区間ごとの予測残量](charging-routing.md)で判定します。

With EV generation and energy checks enabled, threshold-based search requires `0 <= EV_ROUTING_RESERVE_SOC < EV_CHARGING_TRIGGER_SOC` (default trigger 0.2). Quantity selection also enables energy checks. The solver validates the final settings after applying `init.txt` and `--gen-ev`. Departure decisions with `FLAG_PROACTIVE_CHARGING=true` allow reserves in [0, 1]. Each route still has to satisfy the [section energy checks](charging-routing.md).

`FLAG_CHECK_EV_ROUTE_ENERGY` と `FLAG_SELECT_CS_QUANTITY` が両方とも `false` の場合、予備量は [0, 1] の範囲だけを検査し、予測残量による棄却と再探索を省きます。通行規制、実走行の電力消費、充電、電欠の処理は有効です。希望充電量を選択する場合は常に残量検査を行います。

When both `FLAG_CHECK_EV_ROUTE_ENERGY` and `FLAG_SELECT_CS_QUANTITY` are `false`, only the [0, 1] range check applies. The solver skips rejections and alternative searches based on predicted energy. Road restrictions, actual energy consumption, charging and physical depletion still apply. Quantity selection always requires energy checks.

情報を受け取る EV は交差点から単路へ進む際に充電先を再評価します。その他の EV も目標がない場合や経路を維持できない場合に選び直します。両群とも既定で `WAITING_SUM_COST` を使うため、`RECEIVE_WAITING_INFO_RATE=0` でも待ち時間は評価対象です。

An EV seeking charge that receives queue information re-evaluates its choice on leaving an intersection. Other EVs also reconsider when they have no target or cannot keep their route. Both groups default to `WAITING_SUM_COST`, so the ranking still considers waiting at `RECEIVE_WAITING_INFO_RATE=0`.

#### 上位 k 施設の多項ロジット / Top-k multinomial logit

```ini
CS_SELECTION_RULE=TOP_K_LOGIT
CS_LOGIT_K=2
CS_LOGIT_TEMPERATURE=1
FLAG_KEEP_CHARGING_TARGET=true
```

費用を決める戦略は変えず、実行可能な急速 CS を安い順に k 件まで選びます。直行または目的地 CS は枠外に 1 件だけ残します。最小費用との差 ΔC に対して重みは exp(−ΔC/T) です。同額の境界候補は残り枠を均等に分けます。急速 CS だけで費用が 10、11、15 なら上例で約 73.1%、26.9%、0% です。T は費用と同じ単位なので重み付けを変えるときは T も調整してください。候補なしなら現経路を再検査し、1 件だけなら抽選しません。`RANDOM` 戦略は従来通りです。

Keep the scoring strategy and take up to k feasible fast stations by cost, plus one direct or destination option if feasible. Weights are exp(−ΔC/T) relative to the cheapest option. Equal-cost stations at the cutoff split the remaining slots uniformly. With only fast stations costing 10, 11 and 15, the example gives approximately 73.1%, 26.9% and 0%. Scale T with the generalized cost weights. No option triggers a check of the current route. A single option needs no draw. The legacy `RANDOM` strategy is unchanged.

車両ごとの抽選は道路の通行可否の乱数を進めません。保持を有効にすると再評価後も実行可能な目標を維持します。分散の効果は待ち情報、再評価の頻度、需要に依存します。<br>
Each EV draws independently of road availability. With retention enabled, a feasible target survives re-evaluation. Dispersion depends on queue information, re-evaluation frequency and demand.

#### 充電行動を比較する / Comparing charging actions

```ini
FLAG_COMPARE_CHARGING_ACTIONS=true
FLAG_CHECK_EV_ROUTE_ENERGY=true
EV_ACTION_YEN_PER_SECOND=0.333333333333
EV_ACTION_TERMINAL_SOC=0.6
EV_ACTION_SHORTFALL_YEN_PER_KWH=40
EV_ACTION_ACTIVITY_SECONDS=1800
```

任意の実験設定です。例の単価・時間は較正値ではありません。電力予測を有効にし、RANDOM 以外の戦略で使います。現在の道路経路を試算した後、目的地直行と比較した追加時間に時間価値を掛け、施設料金と終端の不足費用を加えます。直行できない場合は共通の判断時刻を基準にします。通過費用は経路試算で扱い、時間価値に加算し直しません。途中給電と待ちは出発予測に含まれます。目的地の普通充電では活動と重なる時間だけ評価から引きます。物理的な給電時間は変わりません。

These are illustrative, uncalibrated inputs. Enable energy forecasting and use a non-RANDOM strategy. After routing, convert additional travel time relative to direct travel to JPY. When direct travel is infeasible, start all clocks at the decision. Add site charges and the price of any remaining terminal energy deficit. Passage costs affect routing only. En-route service and waits are already in the clock. Exclude the overlapping part of destination service from time valuation without shortening actual service.

域内の通常の終点では希望残量を設定できます。仮想 CS を設定した出口では、該当する域外行程の終端目標と料金を使います。無充電も NONE 行で明示してください。域外の設定が欠ける場合、暗黙に無料の無充電を追加しません。域内の急速 CS は施設ごとの最安の継続案だけを残します。TOP_K_LOGIT の温度と切替閾値は円単位です。

For an internal destination, set the desired final SOC. At an external boundary use the matching continuation's terminal energy target and price. Specify a NONE row to allow no charging there. Missing information does not imply a free alternative. Each local fast station contributes only its cheapest feasible continuation. The logit temperature and switching threshold are in JPY in this mode.

標準出力の `charging action selected` と `charging action committed` は判断と経路確定を表します。給電は訪問の開始・終了と残量で確認してください。域外案の選択だけでは域内電力量は増えません。<br>
The stdout records `charging action selected` and `charging action committed` identify a decision and route commitment. Check visit times and SOC changes for actual charging. Planning to charge outside the network adds no internal load.

- `RANDOM` は到達可能な急速充電施設から無作為に選びます。ほかの方式では終点も候補に加えます。<br>
  `RANDOM` samples feasible fast stations. Other strategies also consider the destination.
- `EUCLID` は現在地から候補中心までの直線距離を使います。<br>
  `EUCLID` uses straight-line distance from the vehicle to the candidate's center.
- `COST` は候補まで、`SUM_COST` は終点までの経路費用を使い、施設では給電時間と価格の重み付き費用を加えます。<br>
  `COST` scores the route to the candidate and `SUM_COST` the entire route to the destination. Both add weighted service time and price at a station.
- `WAITING_SUM_COST` は `SUM_COST` に推定待ち時間の重み付き費用も加えます。起動時に両群の設定を検査し、未知名は拒否します。未実装の `FUTURE_WAITING_SUM_COST` は警告後に `WAITING_SUM_COST` として扱います。<br>
  `WAITING_SUM_COST` also adds weighted estimated waiting time to `SUM_COST`. Both groups are validated at startup. Unknown names are rejected. The unimplemented `FUTURE_WAITING_SUM_COST` triggers a warning and selects `WAITING_SUM_COST`.

`CS_TIME`（給電・第6列）、`CS_YEN`（価格・第7列）、`CS_WAIT_TIME`（待ち・第8列）は `vehicleRoutingParam.txt` の重みです。`init.txt` にこれらの名前を書いても重みは変わりません。給電と待ちは秒単位で独立に評価し、7列の場合の待ち重みは 1 です。

Set `CS_TIME` (service, column 6), `CS_YEN` (price, column 7) and `CS_WAIT_TIME` (waiting, column 8) in `vehicleRoutingParam.txt`. Entries with those names in `init.txt` have no effect on these weights. Service and waiting use separate weights per second. Seven-column records inherit a wait weight of 1.

## 経路探索とキャッシュ / Routing and cache

現在の経路と試算した全候補が予測電力量の不足だけで棄却された場合、既定の `FLAG_STRICT_ROUTING=false` では当該EVだけを除去し、他車の計算を続けます。`true` では計算全体を停止します。利用できる案がなく、通行禁止、予測欠損、経路異常などを伴う場合はどちらの設定でも停止します。[充電計画の判定](charging-routing.md)と[出力の読み方](outputs.md)を参照してください。

通常モードでは、分岐も折返しもない終点手前で、すでに通過して戻れない任意の急速CSを除いて電力量不足を判定できる場合があります。厳格モードではこの例外を適用しません。

Normal mode can exclude unreachable optional fast stations already passed on the unbranched final approach. Strict routing keeps the original stop condition.

If the current route and all tested candidates fail solely for insufficient predicted energy, the default `FLAG_STRICT_ROUTING=false` removes only the affected EV. Setting it to `true` stops the entire run. Both modes stop if no usable plan remains and a restriction, missing forecast or invalid route is involved. See [charging decisions](charging-routing.md) and [output interpretation](outputs.md).

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `FLAG_STRICT_ROUTING` | Flag | `false` | 目的地変更や規制緩和の前に計算を停止。予測電力量不足による充電計画の不成立でも停止 | Stop before changing goals or relaxing restrictions, and on charging plan failure due to predicted energy shortfall |
| `FLAG_CACHE_ROUTING_READ` | Flag | `true` | 保存済み経路キャッシュを読み込む | Read the persisted route cache |
| `FLAG_CACHE_ROUTING_WRITE` | Flag | `false` | 経路キャッシュを保存する | Write the route cache |
| `VEHICLE_CACHE_ROUTING_SIZE` | Numeric | `10000` | 経路キャッシュの保持件数 | Route cache capacity in entries |
| `VEHICLE_CACHE_ROUTING_PROBABILITY` | Numeric | `1.0` | 経路キャッシュを利用する確率 [0, 1] | Probability of using the route cache [0, 1] |
| `CACHE_INOUT_DIRECTORY` | String | `D/cache/` | キャッシュの基準ディレクトリ † | Cache directory † |
| `CACHE_ROUTING_FILE` | String | `D/cache/route.txt` | 経路キャッシュの入出力先 | Route cache file for reads and writes |
| `VEHICLE_ROUTE_PARAM_FILE` | String | `D/vehicleRoutingParam.txt` | 経路費用と充電施設の評価重み | Weights for routing and station choice |
| `VEHICLE_ROUTE_PREFRANK_FILE` | String | `D/vehicleRoutingPrefRank.txt` | 優先する道路階層 | Preferred routing rank |
| `ROUTING_PROBABILITY_FILE` | String | `D/vehicleRoutingProbability.txt` | 道路の通行確率 | Road traversal probabilities |
| `INTERVAL_RENEW_LINK_FLOW` | Numeric | `120` | 無信号交差点でのリンク交通流更新間隔 [s]。正の値 | Link flow update interval at unsignalized intersections [s], positive |

## 観測と出力 / Measurement and output

観測器は対応する定義ファイルも用意します。現行の一括オプション `-m` / `-M` では車両感知器の設定が切り替わります。リンク交通流、流入、車列の設定は一括で切り替わらないため、下表のキーで個別に指定してください。出力先を設定しただけでは記録は始まりません。

Provide definitions for each monitor. The current `-m` / `-M` switches toggle traffic counter output. For link flow, inflow and convoy outputs, set the individual flags below because those switches do not update them. Selecting an output path alone does not enable recording.

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `FLAG_OUTPUT_COMMENT_IN_FILE` | Flag | `false` | 対応する出力にコメントを付加 | Include comments in supported output files |
| `FLAG_OUTPUT_TIMELINE_VEHICLE_D` | Flag | `true / false` | 車両の詳細時系列を出力 | Write individual vehicle time series |
| `FLAG_OUTPUT_TIMELINE_PEDESTRIAN_D` | Flag | `true / false` | 歩行者の詳細時系列を出力。歩行者機能使用時 | Write pedestrian details when pedestrian support is enabled |
| `FLAG_OUTPUT_TIMELINE_SIGNAL_D` | Flag | `true / false` | 信号の詳細時系列を出力 | Write detailed signal time series |
| `FLAG_OUTPUT_TIMELINE_S` | Flag | `true / false` | 時系列統計を出力 | Write aggregate time series |
| `FLAG_OUTPUT_TRAFFIC_COUNTER_D` | Flag | `true` | 車両感知器の詳細を出力 | Write detailed traffic counter records |
| `FLAG_OUTPUT_TRAFFIC_COUNTER_S` | Flag | `true` | 車両感知器の統計を出力 | Write aggregate traffic counter records |
| `FLAG_OUTPUT_LINK_FLOW_MONITOR_D` | Flag | `true` | リンク交通流の詳細を出力 | Write detailed link flow observations |
| `FLAG_OUTPUT_LINK_FLOW_MONITOR_S` | Flag | `true` | リンク交通流の統計を出力 | Write aggregate link flow observations |
| `FLAG_OUTPUT_INFLOW_MONITOR` | Flag | `true / false` | 流入観測結果を出力 | Write inflow measurements |
| `FLAG_OUTPUT_CONVOY_MONITOR` | Flag | `true / false` | 車列最後尾を出力 | Write queue tail observations |
| `FLAG_OUTPUT_LANE_QUEUES` | Flag | `false` | 車線別の停止列・上流交差点閉塞を出力 | Write lane queues and upstream blockage |
| `INTERVAL_CONVOY_MONITOR` | Numeric | `30` | 車列最後尾の出力間隔 [s]。正の整数 | Queue tail output interval [s], positive integer |
| `FLAG_OUTPUT_TRIP_INFO` | Flag | `true / false` | トリップの距離・時間を出力 | Write trip distance and time |
| `FLAG_OUTPUT_RUN_INFO` | Flag | `true` | 完了ステップと刻み幅を進捗ファイルに出力 | Write the completed step and step duration to the progress file |
| `RUN_INFO_INTERVAL_MS` | Numeric | `0` | 進捗の更新間隔 [ms]。0は毎ステップ。0～4294967295の整数 | Progress interval in simulation ms. Integer from 0 to 4294967295. Zero updates every step |
| `FLAG_OUTPUT_STOP_CAUSES` | Flag | `false` | 車両ごとの路上停止区間と主理由 | Report road stop intervals and primary causes by vehicle |
| `FLAG_OUTPUT_MOTION_DIAGNOSTICS` | Flag | `false` | 移動制限と制動超過の診断 | Record movement limits and excess braking |
| `MOTION_TRACE_VEHICLE` | String | `-` | 診断時に全走行刻みも出す車両ID。全車は `all` | Also trace all driving ticks of this exact padded ID or `all` cars when diagnostics are enabled |
| `FLAG_OUTPUT_ROUTE_OBSERVATIONS` | Flag | `false` | 要求経路・実走行・イベントの記録。トリップ出力から独立 | Record requested and actual routes and events independently of trip output |
| `FLAG_OUTPUT_EV_AUXILIARY` | Flag | `false` | EV ごとの補機消費内訳を独立に出力 | Write an independent auxiliary energy breakdown per EV |
| `FLAG_OUTPUT_CS_INTERVAL` | Flag | `false` | 施設ごとの充電実績を毎ステップ出力 | Write charging station observations each step |
| `FLAG_OUTPUT_EV_VISITS` | Flag | `false` | EV の CS 訪問記録を独立に出力 | Write EV station visits independently of trip output |
| `FLAG_OUTPUT_EV_LINK_ENERGY` | Flag | `false` | 単路・交差点の方向別 EV 消費実績を出力 | Report EV energy by directed section and junction movement |
| `NO_OUTPUT_LENGTH_FROM_ORIGIN_NODE` | Numeric | `5` | 車両時系列の出力と停止計測を始める起点からの走行距離 [m] | Distance traveled from the origin before vehicle time series and stop measurements begin [m] |
| `ADDITIONAL_VEHICLE_DATA_LEVEL` | Numeric | `0` | 車両詳細の追加項目。0 はなし、1 は方向指示、2 は仮想先行車情報も出力 | Extra detail level. 0 for none, 1 adds indicators, 2 also adds virtual leaders |

## 入力先 / Input locations

車両・信号・歩行者・路面電車のファイルは各機能の利用時に参照されます。EV と経路探索のファイルは上の各節にまとめています。歩行者と路面電車の項目はそれぞれ `INCLUDE_PEDESTRIANS` と `INCLUDE_TRAMS` を有効にしたビルドで使用します。

Vehicle, signal, pedestrian and tram inputs depend on the enabled features. See the EV and routing sections above for their files. Pedestrian and tram support depend on builds with `INCLUDE_PEDESTRIANS` and `INCLUDE_TRAMS`, respectively.

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `MAP_POSITION_FILE` | String | `D/mapPosition.txt` | 交差点の座標 | Intersection coordinates |
| `MAP_NETWORK_FILE` | String | `D/network.txt` | 道路網の接続と車線数 | Network connectivity and lane counts |
| `OD_NODE_EXCLUSION_FILE` | String | `D/odNodeExclusion.txt` | 発生・集中の対象から除外する OD ノード | OD nodes excluded as origins or destinations |
| `TRAFFIC_CONTROL_SECTION_FILE` | String | `D/trafficControlSection.txt` | 単路部の交通規制 | Section traffic restrictions |
| `TRAFFIC_CONTROL_INTERSECTION_FILE` | String | `D/trafficControlIntersection.txt` | 交差点の交通規制 | Intersection traffic restrictions |
| `SPEED_LIMIT_FILE` | String | `D/speedLimit.txt` | 単路部の速度規制 | Section speed limits |
| `INTERSECTION_ATTRIBUTE_DIRECTORY` | String | `D/intersection/` | 交差点別属性ファイルのディレクトリ | Directory for per-intersection attributes |
| `INTERSECTION_STRUCT_FILE` | String | `D/intersectionStruct.txt` | 交差点の構造 | Intersection geometry |
| `SECTION_STRUCT_FILE` | String | `D/sectionStruct.txt` | 単路部の構造 | Section geometry |
| `SIGNAL_CONTROL_DIRECTORY` | String | `D/signals/` | 信号設定のディレクトリ | Directory for signal settings |
| `SIGNAL_CONTROL_FILE_DEFAULT` | String | `default` | 既定の信号制御ファイルの拡張子を除く名前 | Default signal control filename stem |
| `SIGNAL_ASPECT_FILE_DEFAULT_PREFIX` | String | `defaultInter` | 既定の信号現示ファイル名の接頭辞 | Default signal aspect filename prefix |
| `CONTROL_FILE_EXTENSION` | String | `.msf` | 信号制御ファイルの拡張子 | Signal control file extension |
| `ASPECT_FILE_EXTENSION` | String | `.msa` | 信号現示ファイルの拡張子 | Signal aspect file extension |
| `UNSIGNALIZED_INTERSECTION_FILE` | String | `D/unsignalizedIntersection.txt` | 無信号とする交差点 | Unsignalized intersections |
| `GENERATE_TABLE` | String | `D/generateTable.txt` | 車両発生表 | Vehicle generation table |
| `DEFAULT_GENERATE_TABLE` | String | `D/defaultGenerateTable.txt` | 既定の車両発生表 | Default vehicle generation table |
| `FIXED_GENERATE_TABLE` | String | `D/fixedGenerateTable.txt` | 発生時刻指定の車両発生表 | Fixed-time vehicle generation table |
| `GROUPED_GENERATE_TABLE` | String | `D/groupedGenerateTable.txt` | OD グループを使う車両発生表 | Generation table using OD groups |
| `OD_GROUP_FILE` | String | `D/odGroup.txt` | OD グループの定義 | OD group definitions |
| `VEHICLE_FAMILY_FILE` | String | `D/vehicleFamily.txt` | 車種別の車体・性能などの定義 | Vehicle type dimensions and performance |
| `TRAFFIC_COUNTER_FILE` | String | `D/trafficCounter.txt` | 車両感知器の定義 | Traffic counter definitions |
| `LINK_FLOW_MONITOR_FILE` | String | `D/linkFlowMonitor.txt` | リンク交通流観測器の定義 | Link flow monitor definitions |
| `INFLOW_MONITOR_FILE` | String | `D/inflowMonitor.txt` | 流入観測器の定義 | Inflow monitor definitions |
| `CONVOY_MONITOR_FILE` | String | `D/convoyMonitor.txt` | 車列観測器の定義 | Queue tail monitor definitions |
| `PEDESTRIAN_INFLOW_MONITOR_FILE` | String | `D/pedestrianInflowMonitor.txt` | 歩行者流入観測器の定義 | Pedestrian inflow monitors |
| `TRAM_LINE_FILE` | String | `D/tramLine.txt` | 路面電車の路線 | Tram lines |
| `GENERATE_PEDESTRIAN_FILE` | String | `D/pedestrianGenerateTable.txt` | 歩行者発生表 | Pedestrian generation table |

## 出力先とファイル名 / Output locations and names

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `RESULT_OUTPUT_DIRECTORY` | String | `R/` | 反復ごとの出力ディレクトリ | Result directory for this loop |
| `RESULT_TIMELINE_DIRECTORY` | String | `R/timeline/` | 時系列出力ディレクトリ | Time series directory |
| `RESULT_IMG_DIRECTORY` | String | `R/img/` | 可視化画像のディレクトリ | Visualizer image directory |
| `RESULT_INSTRUMENT_DIRECTORY` | String | `R/inst/` | 観測器出力のディレクトリ | Monitor output directory |
| `RESULT_TRAFFIC_COUNTER_D_PREFIX` | String | `trcd` | 感知器詳細の接頭辞 | Detailed counter prefix |
| `RESULT_TRAFFIC_COUNTER_S_PREFIX` | String | `trcs` | 感知器統計の接頭辞 | Aggregate counter prefix |
| `RESULT_LINK_FLOW_MONITOR_D_PREFIX` | String | `lnfd` | リンク交通流詳細の接頭辞 | Detailed link flow prefix |
| `RESULT_LINK_FLOW_MONITOR_S_PREFIX` | String | `lnfs` | リンク交通流統計の接頭辞 | Aggregate link flow prefix |
| `RESULT_INFLOW_MONITOR_PREFIX` | String | `iflw` | 流入観測結果の接頭辞 | Inflow measurement prefix |
| `RESULT_CONVOY_MONITOR_PREFIX` | String | `cnvy` | 車列観測結果の接頭辞 | Queue tail prefix |
| `RESULT_RUN_INFO_FILE` | String | `R/runInfo.txt` | 実行情報 | Run information |
| `RESULT_NODE_SHAPE_FILE` | String | `R/nodeShape.txt` | ノード形状 | Node geometry |
| `RESULT_LINK_SHAPE_FILE` | String | `R/linkShape.txt` | リンク形状 | Link geometry |
| `RESULT_SIGNAL_COUNT_FILE` | String | `R/signalCount.txt` | 信号交差点数と信号機数 | Counts of signalized intersections and signal heads |
| `RESULT_VEHICLE_ATTRIBUTE_FILE` | String | `R/vehicleAttribute.txt` | 車両属性 | Vehicle attributes |
| `RESULT_VEHICLE_TRIP_FILE` | String | `R/vehicleTrip.txt` | 車両別トリップ | Vehicle trips |
| `RESULT_STOP_CAUSES_FILE` | String | `R/stopCauses.csv` | 路上停止の内訳 | Road stops by cause |
| `RESULT_MOTION_DIAGNOSTICS_FILE` | String | `R/motionDiagnostics.csv` | 移動制限と制動超過 | Motion diagnostics |
| `RESULT_ROUTE_OBSERVATIONS_FILE` | String | `R/routeObservations.csv` | 経路観測記録 | Route observations |
| `RESULT_ROUTE_EVENTS_FILE` | String | `R/routeEvents.csv` | 経路イベント | Route events |
| `RESULT_EV_AUXILIARY_FILE` | String | `R/evAuxiliary.csv` | EV 補機消費内訳 | EV auxiliary energy details |
| `RESULT_CS_INTERVAL_FILE` | String | `R/csInterval.csv` | 施設ごとの時系列 | Charging station time series |
| `RESULT_EV_VISITS_FILE` | String | `R/evVisits.csv` | EV の CS 訪問別記録 | EV charging visits |
| `RESULT_EV_LINK_ENERGY_FILE` | String | `R/evLinkEnergy.csv` | EV の方向別消費実績 [Wh] | EV energy observations by direction [Wh] |
| `RESULT_EV_EXTERNAL_CS_FILE` | String | `R/evExternalCS.csv` | 実退出と域外予測 | Actual exits and external forecasts |
| `RESULT_VEHICLE_COUNT_FILE` | String | `R/vehicleCount.txt` | 車両数の時系列 | Vehicle counts over time |
| `RESULT_PEDESTRIAN_INFLOW_MONITOR_PREFIX` | String | `piflw` | 歩行者流入観測結果の接頭辞 | Pedestrian inflow prefix |
| `RESULT_PEDESTRIAN_COUNT_FILE` | String | `R/pedestrianCount.txt` | 歩行者数の時系列 | Pedestrian counts over time |
| `LOG_OUTPUT_DIRECTORY` | String | `D/log/` | ログの出力ディレクトリ | Log directory |
| `LOG_FILE_EXTENSION` | String | `.log` | ログの拡張子 | Log extension |

## 車両の挙動と諸元 / Vehicle behavior and properties

車体寸法と加減速度は標準車種の値です。個別車種の設定は `vehicleFamily.txt` で確認してください。バスの車間距離は `JAM_DISTANCE_BUS` が参照されます。

Body dimensions and acceleration limits describe the built-in types. Check `vehicleFamily.txt` for individual types. Bus standstill spacing uses `JAM_DISTANCE_BUS`.

単路上の局所経路は、通常車・EVとも流入後5秒ごと（同じレーンを走り続けるステップ）と、シミュレーション時刻の10秒ごとに再検討します。刻みが該当時刻に一致したときに要求し、同じステップの要求は1回にまとめます。例えば1秒に流入した車両では6、10、11、16、20、21秒が該当します。車線変更の実行が決まったとき・変更中・充電待ち・充電中は周期要求を抑制します。車線変更開始や完了に伴う進路更新は別に行います。これらの周期は広域経路や充電先の再選択には適用しません。

Regular vehicles and EVs reconsider their local path on a section every 5 s after entering the network (on steps remaining on the same lane) and every 10 s of simulation time. A tick must coincide with a simulation step. Simultaneous requests trigger a single search. For entry at 1 s the ticks include 6, 10, 11, 16, 20 and 21 s. Periodic requests are suppressed during an executable or active lane change and while queued or charging. Starting or completing a lane change can still trigger a path update. These clocks do not schedule global rerouting or charging station selection.

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `REACTION_TIME_VEHICLE` | Numeric | `0.74` | 車両の反応遅れ [s] † | Vehicle reaction delay [s] † |
| `GAP_ACCEPTANCE_VEHICLE_CROSS` | Numeric | `3.0` | 転向時の許容時間差 [s]。低速右折発進時は対向直進車と同じ交錯点で比較 | Accepted gap when turning [s]. Slow right-turn restarts compare arrivals at a common conflict point with oncoming through traffic |
| `LMRS_DISTANCE_M` | Numeric | `300.0` | 経路効用の先読み距離 [m] | Anticipation distance [m] |
| `LMRS_TIME_S` | Numeric | `67.0` | 経路効用の先読み時間 [s] | Anticipation time [s] |
| `LMRS_MIN_HEADWAY_S` | Numeric | `0.7` | 割込み時の最小車頭時間 [s] | Minimum gap time [s] |
| `LMRS_MAX_HEADWAY_S` | Numeric | `1.4` | 通常車頭時間の基準 [s] | Nominal headway [s] |
| `LMRS_RELAXATION_S` | Numeric | `20.0` | 車頭時間の緩和時定数 [s] | Headway relaxation time [s] |
| `LMRS_SYNC` | Numeric | `0.5` | 速度同期の閾値 [0,1] | Synchronization threshold [0,1] |
| `LMRS_COOP` | Numeric | `0.75` | 協調の閾値 [0,1] | Cooperation threshold [0,1] |
| `DRIVER_HEADWAY_SPREAD_S` | Numeric | `0.0` | 通常車頭時間の一様分布の半幅 [s]（既定の範囲は0〜0.7） | Uniform half-width around nominal headway [s], 0 to 0.7 with default bounds |
| `DRIVER_START_DELAY_MAX_S` | Numeric | `0.0` | 赤で停止した先頭車の青再発進遅れの上限 [s]（0以上、整数刻みに切り下げ） | Maximum green-start delay of a lane leader stopped at red [s], nonnegative, rounded down to whole ticks |
| `FLAG_YELLOW_LOGIT` | Flag | `false` | 黄信号で停止・通過を確率選択 | Enable a binary stop/go logit on yellow |
| `FLAG_YELLOW_CLEARANCE` | Flag | `false` | 追従時の黄の再評価と停止不能な直進車の全赤時の退出判定 | Recheck following on yellow and allow bounded clearance into all-red |
| `YELLOW_LOGIT_BETA` | Numeric | `0.25` | 停止判断距離との差に対する感度 [1/m]（0以上） | Sensitivity to distance from the stopping threshold [1/m], nonnegative |
| `YELLOW_REACTION_TIME` | Numeric | `1.0` | 黄信号の停止判断と矢印終了予見に使う反応時間 [s]（0以上） | Reaction time for yellow decisions and arrow expiry [s], nonnegative |
| `YELLOW_NORMAL_DECELERATION` | Numeric | `3.0` | 黄信号と矢印終了予見に使う通常制動の大きさ [m/s²]（正） | Normal braking magnitude for yellow and arrow expiry [m/s²], positive |
| `THRESHOLD_VEHICLE_LANESHIFT` | Numeric | `50` | 従来方式で車線変更可能とみなす距離の閾値 [m] | Distance threshold for the legacy lookahead [m] |
| `FLAG_PREFER_DIRECT_TURN_LANES` | Flag | `false` | 分岐で次の進路まで横移動不要な入口を優先 | Favor a branch serving the next movement without a lane change |
| `FLAG_DYNAMIC_LANE_LOOKAHEAD` | Flag | `false` | 必要な横移動と利用可能な距離を下流から評価 | Plan upstream using the required moves and available distance downstream |
| `LANE_LOOKAHEAD_GAP_SECONDS` | Numeric | `2` | 横移動1回の車間待ち見込み [s]、0以上 | Expected wait for a gap per move [s], nonnegative |
| `FLAG_TRACE_LANE_LOOKAHEAD` | Flag | `false` | 下流の判定と車線変更位置を標準出力へ記録 | Trace downstream decisions and lane changes to stdout |
| `ERROR_VELOCITY` | Numeric | `10.0` | 車線変更中に目標車線の中心へ近づく横方向速度 [km/h] | Lateral speed toward the target lane center during a lane change [km/h] |
| `STRICT_COLLISION_CHECK` | Flag | `true` | 交差点内の交錯を厳密に判定 | Apply strict conflict checks at intersections |
| `VEHICLE_VELOCITY_HISTORY_RECORD` | Flag | `true` | 速度比の履歴を保持 | Keep a speed ratio history |
| `VEHICLE_VELOCITY_HISTORY_SIZE` | Numeric | `180` | 保持する速度比の標本数。正の整数 | Speed ratio history capacity in samples, positive integer |
| `VEHICLE_VELOCITY_HISTORY_INTERVAL` | Numeric | `10` | 速度比の記録間隔 [ステップ]。正の整数 | Speed ratio sampling interval [steps], positive integer |
| `MAX_ACCELERATION_PASSENGER` | Numeric | `3.0` | 普通車の最大加速度 [m/s²] | Passenger car maximum acceleration [m/s²] |
| `MAX_DECELERATION_PASSENGER` | Numeric | `-5.0` | 普通車の最大減速度を負値で指定 [m/s²] | Passenger car maximum braking, negative [m/s²] |
| `JAM_DISTANCE_PASSENGER` | Numeric | `2.0` | 普通車などの停止車間距離 [m] | Standstill gap for passenger cars and other default types [m] |
| `VEHICLE_LENGTH_PASSENGER` | Numeric | `4.400` | 普通車の全長 [m] | Passenger car length [m] |
| `VEHICLE_WIDTH_PASSENGER` | Numeric | `1.830` | 普通車の全幅 [m] | Passenger car width [m] |
| `VEHICLE_HEIGHT_PASSENGER` | Numeric | `1.315` | 普通車の全高 [m] | Passenger car height [m] |
| `MAX_ACCELERATION_BUS` | Numeric | `3.0` | バスの最大加速度 [m/s²] † | Bus maximum acceleration [m/s²] † |
| `MAX_DECELERATION_BUS` | Numeric | `-5.0` | バスの最大減速度、負値 [m/s²] † | Bus maximum braking, negative [m/s²] † |
| `JAM_DISTANCE_BUS` | Numeric | `4.0` | バスの停止車間距離 [m] | Bus standstill gap [m] |
| `VEHICLE_LENGTH_BUS` | Numeric | `8.465` | バスの全長 [m] † | Bus length [m] † |
| `VEHICLE_WIDTH_BUS` | Numeric | `2.230` | バスの全幅 [m] † | Bus width [m] † |
| `VEHICLE_HEIGHT_BUS` | Numeric | `3.420` | バスの全高 [m] † | Bus height [m] † |
| `MAX_ACCELERATION_TRUCK` | Numeric | `3.0` | 大型車の最大加速度 [m/s²] | Truck maximum acceleration [m/s²] |
| `MAX_DECELERATION_TRUCK` | Numeric | `-5.0` | 大型車の最大減速度を負値で指定 [m/s²] | Truck maximum braking, negative [m/s²] |
| `JAM_DISTANCE_TRUCK` | Numeric | `4.0` | 大型車の停止車間距離 [m] | Truck standstill gap [m] |
| `VEHICLE_LENGTH_TRUCK` | Numeric | `8.465` | 大型車の全長 [m] | Truck length [m] |
| `VEHICLE_WIDTH_TRUCK` | Numeric | `2.230` | 大型車の全幅 [m] | Truck width [m] |
| `VEHICLE_HEIGHT_TRUCK` | Numeric | `3.420` | 大型車の全高 [m] | Truck height [m] |

### 必須車線変更の先読み / Looking ahead for mandatory lane changes

`FLAG_DYNAMIC_LANE_LOOKAHEAD=true` で通常車・EVは進路に沿って下流を最大8単路先まで調べます。横移動1回の目安は、入口の制限速度 [m/s] ×（車線幅 [m] ÷ 横方向速度 [m/s] ＋ 反応時間 [s] ＋ 車間待ち見込み [s]）です。停止時も制限速度を使います。幅3.5 m、制限速度60 km/h、他は既定値なら約66.7 mです。横移動できる重複区間と低速・減速車の後端までの距離を調べ、下流で準備できないときは手前から車線を選びます。空きがなければ実行時の安全判定を優先します。

次の単路に複数の入口があり、現在車線から横移動せずに入れる候補の中に、その単路でも車線変更せずに予定方向へ進める入口があれば優先します。この優先判定では直前の交差点と手前の単路の接続を最大512回の取り出しで確認します。該当する接続を確認できないときは、下流で横移動できる入口も候補に残します。

既定・動的の両方式で、現在車線から予定方向へ進めず、車線変更の方向も未定の車両は、同じ車線を進んで新たな隣接車線が使えるようになった時点で局所経路を再探索します。車線変更の開始には、引き続き安全な車間と十分な残距離が必要です。

両方式とも、予定方向へ進むために隣の車線へ移る必要があり、直進すると指定外の終端または規制区間へ進む場合は、手前から進入速度を調整します。直進して合法的に迂回できる短い単路でも、入口から隣接車線が使えて途中に分岐がない場合は、横移動を完了できるよう進入速度を調整します。入口から連続して複数の車線変更が必要な場合は、直進できる場合も全回の横移動に必要な距離を見込みます。途中から現れる隣接車線はこの速度計画に含みません。合法な別の流出先からは目的地を維持して復帰を試みます。回復できない場合は `mandatory_turn_unreachable` を記録し、通常モードでは当該車だけを走行失敗として終了します。厳格モードまたは実際の通行規制に抵触する場合は計算を停止します。

どちらの方式でも、安全な車間を確認した時点で両車線の残距離を再検査します。最初のステップから移動方向に応じた横速度を使い、横移動が完了する前にいずれかの車線で単路の終端に達する可能性があれば開始を見送ります（`lane_shift` の `defer`）。縦移動の見積もりには初回の決定加速度と以降の最大加速度を使います。

`FLAG_PREFER_DIRECT_TURN_LANES=true` にすると、従来方式の通常車・EVは、現在車線から複数の入口を選べる分岐で、次の交差点とその先の交差点を横移動なしで通れる入口を優先します。現車線からその入口に届かない場合は従来の候補を保ちます。車線変更の安全判定や進入規制は変わりません。既定は無効です。動的方式ではこの設定を使いません。

従来の50 m判定は既定モードで使います。動的方式では目的地・充電先、入口が1車線の区間、規制、経路の循環などで先読みを打ち切ります。単路ごとに逆探索の取り出しは最大512回です。予算超過や適切な入口がない場合は直近の合法な進路を優先します。車間待ちは校正用の仮定です。実行時の車間条件は変わりません。

`FLAG_TRACE_LANE_LOOKAHEAD=true` で動的方式の `lane_lookahead` に下流の単路・深さ・必要回数・距離・判定理由を記録します。距離は最も余裕が小さい入口での見積もりです。両方式の `lane_shift` には開始・完了・中断、車線、単路上の位置 [m] と時刻 [ms] を記録します。退出時または計算終了時には、[車線変更の要求と区間の再通過](../../solver/route-observations.md)を `lane_opportunity` と `lane_traversal` に出力します。出力が多いため短い比較に使ってください。

With `FLAG_DYNAMIC_LANE_LOOKAHEAD=true`, regular vehicles and EVs inspect up to eight downstream sections. Each move requires an estimated entry speed limit [m/s] × (lane width [m] / lateral speed [m/s] + reaction [s] + assumed gap wait [s]). This uses the limit even at rest. At 60 km/h with 3.5 m lanes and other defaults the estimate is 66.7 m. Overlap and the rear of a slow or braking queue limit usable space. The planner can prepare upstream while actual moves still require safe gaps.

If the current lane can feed multiple entries, dynamic mode favors an entry that also permits the planned exit from the next section without a lane change. A separate check follows connectors back through the immediate junction and approach for up to 512 queue pops. If it cannot confirm a direct connection, feasible entries requiring a downstream change remain available.

In both default and dynamic modes, a vehicle can retry local routing before the next periodic update. This happens when a new adjacent lane becomes available while the vehicle stays on its lane, the current lane cannot serve the planned movement and no shift direction has been chosen. Starting a shift still requires a safe gap and sufficient remaining distance.

Both planners limit the approach speed when the selected entry requires one immediate shift to reach the intended turn and continuing straight would enter a prohibited section or an unintended terminal. On a short section with a legal detour, the same speed planning applies to a single required shift if the lanes are adjacent at entry and neither splits along the way. For consecutive shifts across lanes available at entry, reserve space for all shifts even if a straight exit is legal. This speed plan excludes lanes that open farther downstream. Recovery through a legal exit keeps the destination. If recovery fails, `mandatory_turn_unreachable` indicates that the vehicle ended its trip unsuccessfully. Strict mode or an actual entry restriction stops the simulation.

Once a gap is safe, both planners recheck the remaining distance on both lanes. It uses the signed lateral speed from the first step and defers the move (`lane_shift` event `defer`) if either lane could reach the section boundary before lateral completion. The forward estimate uses the decided acceleration for the first step and maximum acceleration thereafter.

With `FLAG_PREFER_DIRECT_TURN_LANES=true`, regular vehicles and EVs using the legacy planner favor a branch that serves the upcoming junction and the following movement without a lane change. The preference applies only when the current lane offers several entries and can directly reach such a branch. Otherwise the existing choices remain available. Gap checks and entry restrictions still apply. The option defaults to off. Dynamic lookahead ignores this flag.

The default legacy planner keeps its 50 m threshold. Dynamic lookahead stops at destinations, charging stops, single entries, restrictions and repeated sections. If the reverse search exceeds 512 queue pops per section or no suitable entry exists, the immediate legal movement takes precedence. The gap wait is a planning assumption, separate from gap acceptance.

For short diagnostics enable `FLAG_TRACE_LANE_LOOKAHEAD=true`. Dynamic `lane_lookahead` records include section, depth, required moves, estimated distances for the tightest entry and reason. Both modes emit `lane_shift` records with start, finish or abort, lane, distance [m] and time [ms]. See [lane change requests and repeated links](../../solver/route-observations.md) for `lane_opportunity` and `lane_traversal` records emitted on exit or shutdown.

### 追従と車線変更時の車間判定 / Following and lane-change gaps

後車の速度を `v`、認知した速度上限を `vMax`、希望車間を `s*`、車体間の空き距離を `g` とします。正の車間では `x = (v/vMax)^4`、`y = (s*/g)^2` を使います。加速度は最大加速度 `a > 0`、符号付き最大減速度 `b < 0` と同じ単位です（内部では m/ms²）。

For the follower, let `v` denote speed, `vMax` the perceived speed limit, `s*` desired gap and `g` bumper clearance. For positive gaps use `x = (v/vMax)^4` and `y = (s*/g)^2`. Accelerations use the same units as maximum acceleration `a > 0` and signed braking limit `b < 0` (internally m/ms²).

| 用途 / Use | 加速度 / Acceleration |
| --- | --- |
| 追従候補 / Following candidate | `max(b, a × min(1 − x, 1 − y))` |
| 車線変更後の予測 / Lane-change prediction | `a × (1 − x − y)` |

追従では厳しい方の制約を使い、さらに他の先行車や信号なども考慮します。車線変更では新たに割り込む際の余裕を取るため、速度と車間の負荷を同時に差し引きます。減速度を制限する前の追従候補より `a × min(x, y)` だけ低い値です。予測を `b` で丸めると制動限界を超える要求も効用1で通るため、丸めません。

変更要求車の対象車線の効用を `U` とし、予測値が `b × U` 以上ならその車間を受容します。前方では変更要求車、後方では変更先の後続車が予測対象の後車です。例えば速度比と車間比がともに0.8なら、追従候補は `0.36a`、予測は `−0.0496a` です。`b = −2a` なら `U = 0.02` で拒否し、`U = 0.03` で受容します。車線変更開始には前後両方の車間と完了可能な残距離が必要です。

`g ≤ 10⁻¹² m` または負の希望車間では変更を認めません。この確認後、変更先の後続車が停止中（速度が `10⁻⁶ m/ms` 未満）なら後方の車間を受容します。

Following uses the tighter constraint and also considers other leaders and signals. To leave a margin for cutting in, the lane-change check charges both penalties. Its prediction is lower than the unclipped following candidate by `a × min(x, y)`. Clipping to `b` would accept excessive braking demand at utility one.

The gap passes when the prediction is at least `b × U`, where `U` is the target lane utility of the requesting vehicle. The follower is the requester for the front gap and the vehicle behind on the target lane for the rear gap. With both ratios equal to 0.8, following gives `0.36a` and prediction gives `−0.0496a`. For `b = −2a`, the gap fails at `U = 0.02` and passes at `U = 0.03`. Starting a move also requires the other gap and enough distance to finish.

Reject `g ≤ 10⁻¹² m` or a negative desired gap first. After those checks a stopped rear vehicle on the target lane (speed below `10⁻⁶ m/ms`) yields the rear gap.

## 道路と速度 / Roads and speeds

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `RIGHT_TURN_LANE_LENGTH` | Numeric | `30` | 右折専用車線の標準長 [m] | Default right-turn lane length [m] |
| `SPEED_LIMIT_SECTION` | Numeric | `60` | 単路部の標準制限速度 [km/h] | Default section speed limit [km/h] |
| `SPEED_LIMIT_INTERSECTION` | Numeric | `60` | 交差点の標準制限速度 [km/h]。右左折は下記参照 | Default intersection speed limit [km/h]. See turning speeds below |
| `VELOCITY_CREEP` | Numeric | `10` | 徐行速度 [km/h] | Creep speed [km/h] |
| `VELOCITY_AT_TURNING_RIGHT` | Numeric | `20` | 右折速度 [km/h] | Right-turn speed [km/h] |
| `VELOCITY_AT_TURNING_LEFT` | Numeric | `20` | 左折速度 [km/h] | Left-turn speed [km/h] |
| `GENERATE_VELOCITY_LIMIT` | Numeric | `-1` | 発生時の速度上限 [km/h]。負値で追加制限なし | Initial speed cap [km/h]. Negative disables this extra limit |
| `MIN_HEADWAY_AT_TURNING` | Numeric | `1.7` | 右左折時の最小車頭時間 [s] | Minimum turning headway [s] |
| `DEFAULT_LANE_WIDTH` | Numeric | `3.5` | 標準車線幅 [m] | Default lane width [m] |
| `DEFAULT_SIDEWALK_WIDTH` | Numeric | `5.0` | 標準歩道幅 [m] | Default sidewalk width [m] |
| `DEFAULT_CROSSWALK_WIDTH` | Numeric | `5.0` | 標準横断歩道幅 [m] | Default crosswalk width [m] |
| `DEFAULT_ROADSIDE_WIDTH` | Numeric | `1.0` | 標準路肩幅 [m] | Default shoulder width [m] |
| `AUTO_SIDEWALK_SECTION_LANE` | Numeric | `-1` | 歩道を自動設置する合計車線数の下限。負値で無効 | Minimum total lane count for automatic sidewalks. Negative disables |
| `ROAD_ENTITY_STRICT_JUDGE_INSIDE` | Flag | `true` | 道路領域の内外を非凸形状にも対応して判定 | Use a strict point-in-region check supporting nonconvex shapes |
| `INTERSECTION_SIZE_LIMIT` | Numeric | `20` | 交差点中心からの大きさの上限 [m] | Intersection size limit from center [m] |
| `TRAM_SPEED_LIMIT` | Numeric | `30` | 路面電車の制限速度 [km/h]。路面電車機能使用時 | Tram speed limit [km/h] when tram support is enabled |

## デバッグ / Debugging

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `DEBUG_FLAG_ALL_SECTION_SINGLE_LANE_EACH_SIDE` | Flag | `false` | すべての単路を片側1車線にする | Force one lane per direction on all sections |
| `DEBUG_FLAG_GEN_FIXED_VEHICLE_ALL_AT_ONCE` | Flag | `false` | 時刻指定の車両を初回ステップにまとめて発生 | Generate fixed-time vehicles together at the first step |
| `DEBUG_FLAG_IGNORE_YIELDING` | Flag | `false` | 交差点での譲り合いを無効化 | Disable yielding at intersections |

## 可視化版の初期値 / Visualizer defaults

[AppSim](../../solver/AppSim.cpp) は地図作成後、まだ設定されていない表示項目の初期値を登録します。`xmin`、`xmax`、`ymin`、`ymax` は地図の境界、`xdiff` と `ydiff` は幅と高さです。`""` は空文字列を示します。

After building the map, [AppSim](../../solver/AppSim.cpp) fills unset display settings. `xmin`, `xmax`, `ymin` and `ymax` are map bounds. `xdiff` and `ydiff` are the width and height. `""` denotes the empty string.

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `VIS_VIEW_SIZE` | Numeric | `xdiff / 2 or ydiff / 2` | 表示中心から端までの距離。地図の長辺の半分 [m] | Center-to-edge distance, half the longer map dimension [m] |
| `VIS_VIEW_CENTER_X` | Numeric | `(xmax + xmin) / 2.0` | 表示中心の X 座標 [m] | View center X [m] |
| `VIS_VIEW_CENTER_Y` | Numeric | `(ymax + ymin) / 2.0` | 表示中心の Y 座標 [m] | View center Y [m] |
| `VIS_VIEW_CENTER_Z` | Numeric | `0` | 表示中心の Z 座標 [m] | View center Z [m] |
| `VIS_VIEW_DIRECTION_X` | Numeric | `0` | 視線方向の X 成分 | View direction X |
| `VIS_VIEW_DIRECTION_Y` | Numeric | `0` | 視線方向の Y 成分 | View direction Y |
| `VIS_VIEW_DIRECTION_Z` | Numeric | `1` | 視線方向の Z 成分 | View direction Z |
| `VIS_VIEW_UPVECTOR_X` | Numeric | `0` | 上方向ベクトルの X 成分 | Up vector X |
| `VIS_VIEW_UPVECTOR_Y` | Numeric | `1` | 上方向ベクトルの Y 成分 | Up vector Y |
| `VIS_VIEW_UPVECTOR_Z` | Numeric | `0` | 上方向ベクトルの Z 成分 | Up vector Z |
| `VIS_SHOW_ANALOG_CLOCK` | Flag | `false` | アナログ時計の表示 | Show analog clock |
| `VIS_CLOCK_START_HOUR` | Numeric | `0` | 時計の開始時刻の時 † | Clock start hour † |
| `VIS_CLOCK_START_MINUTE` | Numeric | `0` | 時計の開始時刻の分 † | Clock start minute † |
| `VIS_TEXTURE_DIR` | String | `D/texture/` | 背景画像のディレクトリ | Background image directory |
| `VIS_BACKGROUND_TEXTURE_FILE` | String | `map.jpg` | 背景画像のファイル名 | Background image filename |
| `VIS_BACKGROUND_TEXTURE_XMIN` | Numeric | `-100.0` | 背景画像の最小 X 座標 [m] | Minimum background X [m] |
| `VIS_BACKGROUND_TEXTURE_XMAX` | Numeric | `100.0` | 背景画像の最大 X 座標 [m] | Maximum background X [m] |
| `VIS_BACKGROUND_TEXTURE_YMIN` | Numeric | `-100.0` | 背景画像の最小 Y 座標 [m] | Minimum background Y [m] |
| `VIS_BACKGROUND_TEXTURE_YMAX` | Numeric | `100.0` | 背景画像の最大 Y 座標 [m] | Maximum background Y [m] |
| `VIS_BACKGROUND_CREDIT_STRING` | String | `""` | 背景画像の出典表示 | Background credit text |

### GUI が管理する項目 / GUI-managed values

次の項目は描画時に参照され、GUI の操作で設定されます。`GUI` は表示側が値を管理する印です。`init.txt` での指定は保証されません。

Drawing code reads the following values from the GUI controls. `GUI` marks values managed by those controls. Overrides through `init.txt` are unreliable.

| キー / Key | 型 / Type | 既定値 / Default | 用途 | Purpose |
|---|---|---|---|---|
| `VIS_SIMPLE_MAP` | Flag | `GUI` | 簡略地図表示 | Show simplified map |
| `VIS_NO_MAP` | Flag | `GUI` | 地図を非表示 | Hide map |
| `VIS_SIGNAL` | Flag | `GUI` | 信号表示 | Show signals |
| `VIS_INTER_ID` | Flag | `GUI` | 交差点 ID 表示 | Show intersection IDs |
| `VIS_LANE_INTER` | Flag | `GUI` | 交差点内車線の表示 | Show intersection lanes |
| `VIS_LANE_SECTION` | Flag | `GUI` | 単路部車線の表示 | Show section lanes |
| `VIS_LANE_ID` | Flag | `GUI` | 車線 ID 表示 | Show lane IDs |
| `VIS_CONNECTOR_ID_MODE` | Numeric | `GUI` | コネクタ ID の表示方法 | Connector ID display mode |
| `VIS_CS_ID` | Flag | `GUI` | 充電施設 ID 表示 | Show station IDs |
| `VIS_CS_VALUE` | Flag | `GUI` | 充電施設の瞬時充電量表示 | Show instantaneous charge at stations |
| `VIS_VEHICLE_ID` | Flag | `GUI` | 車両 ID 表示 | Show vehicle IDs |
| `VIS_VEHICLE_SOC` | Flag | `GUI` | 車両の充電率表示 | Show vehicle state of charge |
| `VIS_VEHICLE_COLOR_MODE` | Numeric | `GUI` | 車両の色分け方法 | Vehicle coloring mode |
| `VIS_VELOCITY_COLOR_MODE` | Numeric | `GUI` | 速度による色分け方法 | Speed coloring mode |
| `VIS_VELOCITY_RATE_THRESHOLD` | Numeric | `GUI` | 速度比の色分け閾値 | Speed ratio color threshold |
| `VIS_ROUTING_LINK_PROP_MODE` | Numeric | `GUI` | 経路探索リンクの属性表示方法 | Routing link property display mode |
| `VIS_ROUTING_NODE_PROP_MODE` | Numeric | `GUI` | 経路探索ノードの属性表示方法 | Routing node property display mode |
| `VIS_PEDESTRIAN_ID` | Flag | `GUI` | 歩行者 ID 表示 | Show pedestrian IDs |
| `VIS_PEDESTRIAN_VELOCITY` | Flag | `GUI` | 歩行者速度表示 | Show pedestrian speed |
| `VIS_SUBNETWORK` | Flag | `GUI` | 歩行者用サブネットワーク表示 | Show pedestrian subnetwork |
| `VIS_SUBSECTION_ID` | Flag | `GUI` | サブセクション ID 表示 | Show subsection IDs |
| `VIS_SUBSECTION_SHAPE` | Flag | `GUI` | サブセクションの形状表示 | Show subsection geometry |
