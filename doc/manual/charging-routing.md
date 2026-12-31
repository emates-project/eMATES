# 充電先の選択と旧設定の移行 / Station choice and migration

[EV 1台の実行例 / Single-EV quick start](quickstart.md) · [経路観測 / Route observations](../../solver/route-observations.md)

## 経路重み / Routing weights

Data5・Data6 は7列の `0,1,0,0,0,0,0` を使い、走行時間と待ち時間の重みを各1にします。旧例題と同じく待ちを除外する場合は8列目に `0` を明記してください。不正行にはファイル名・行番号・列数を表示します。ファイルを開けて有効行がない場合は既定2組への切替も警告します。ファイル省略時にこの警告は出ません。

Data5 and Data6 use seven fields (`0,1,0,0,0,0,0`) to weight travel and waiting at 1 each. Append an eighth field of `0` to ignore waiting as in the previous examples. Invalid rows report file, line and column count. An existing file with no valid rows also warns about fallback to the two defaults. Omitting the file does not trigger this warning.

`vehicleRoutingParam.txt` は件数行なしで1行に1組を書きます。順に距離 [m]、走行時間 [s]、直進・左折・右折の各回数、給電時間 [s]、価格、待ち時間 [s] に掛ける係数です。7列の入力には8列目 `CS_WAIT_TIME=1` を補います。給電時間の重みが0でも、待ちは別に評価できます。

Use one profile per line in `vehicleRoutingParam.txt` without a count header. Weights apply in order to distance [m], travel time [s], counts of straight moves, left and right turns, service [s], price and waiting [s]. Seven fields imply an eighth weight `CS_WAIT_TIME=1`, even with a zero service weight.

| 設定 / Profile | 時間費用の対象 / Time terms in `WAITING_SUM_COST` |
| --- | --- |
| `0,1,0,0,0,0,0,0` | 走行のみ / Travel only |
| `0,1,0,0,0,0,0` | 走行と待ち / Travel and wait |
| `0,1,0,0,0,1,0,1` | 走行・給電・待ち / Travel, service and wait |

5列の旧設定や先頭の件数行は読み飛ばされます。有効な行がない場合、距離重視・時間重視の既定2組から車両ごとに抽選されます。旧データを比較する前に重みを明示し、同じシード・計算刻みでキャッシュを無効にして到着先、待ち時間、最終SoCを確認してください。

The reader skips old five-field rows and count headers. With no valid rows, each vehicle samples one of the two built-in distance or time profiles. When migrating data, specify the weights, fix the seed and time step, disable the route cache, and compare destinations, waiting times and final SoC.

## 候補の比較 / Ranking feasible stations

`init.txt` の `CS_SEARCH_STRATEGY_RECV_INFO` と `CS_SEARCH_STRATEGY_ORDINAL` はともに `WAITING_SUM_COST` が既定です。`RECEIVE_WAITING_INFO_RATE=0` でも待ちを評価します。費用比較では各項に重みを掛けて合算します。通過費用は道路経路の費用に含まれます。

Both `CS_SEARCH_STRATEGY_RECV_INFO` and `CS_SEARCH_STRATEGY_ORDINAL` in `init.txt` default to `WAITING_SUM_COST`. Waiting therefore counts even with `RECEIVE_WAITING_INFO_RATE=0`. Cost strategies sum weighted components and include passage costs in the road term.

### 待ち時間の観測と配信 / Observing and delivering queue estimates

既定の `FLAG_DELAYED_CS_WAIT_INFO=false` では、受信資格にかかわらず直近の待ち時間を参照します。急速 CS の情報が遅れる実験では、次の例のように `init.txt` に[設定](settings.md)を追加します。

With the default `FLAG_DELAYED_CS_WAIT_INFO=false`, all EVs use the current published wait regardless of eligibility. For delayed information about fast stations, add [settings](settings.md) like these to `init.txt`.

```text
FLAG_DELAYED_CS_WAIT_INFO=true
RECEIVE_WAITING_INFO_RATE=0.5
CS_WAIT_OBSERVATION_INTERVAL_MS=60000
CS_WAIT_DELIVERY_DELAY_MS=30000
CS_WAIT_MAX_AGE_MS=120000
CS_WAIT_FALLBACK_SECONDS=5
```

観測は時刻 0 を基準に各周期の最初の計算刻みで行います。判断時刻までに配信された最新の値を使います。例えば有効な前回値が 10 秒で、60 秒時点に 120 秒を観測した場合、受信車の評価は 89 秒に 10 秒、90 秒に 120 秒です。観測からの経過時間が有効期間を超えたら期限切れです。観測周期・遅延・有効期間は 0〜4,294,967,295 の整数 [ms]、代替待ち時間は有限の非負値 [秒] です。

Observations use the first simulation step of each period measured from time zero. Each decision uses the most recent report delivered by then. If the previous 10 s report is still valid and the station observes 120 s at time 60 s, an eligible EV uses 10 s at 89 s and 120 s at 90 s. A report expires when its age since observation exceeds the configured limit. Period, delay and maximum age are integer milliseconds from 0 to 4,294,967,295. The fallback is finite and nonnegative in seconds.

受信対象外、未観測、初回配信前、期限切れ、給電休止中に観測した待ち時間には代替値を使います。判断時点で利用できる情報だけを、待ち費用と充電後の走行予測に共通して用います。走行中に届く予定の情報は参照しません。実際の入庫、充電器の割当、休止中の施設の除外には施設の現況を使います。

An ineligible EV uses the fallback. It also applies before the first observation or delivery, after expiry, or when the reported estimate was unavailable. Wait costs and onward forecasts use the same information available at the decision instant. Reports due en route are excluded. Actual admission, port assignment and exclusion of offline sites still use physical station state.

| 戦略 / Strategy | 比較対象 / Comparison |
| --- | --- |
| `RANDOM` | 候補から抽選 / Random draw |
| `EUCLID` | 直線距離 / Euclidean distance |
| `COST` | 施設までの経路、給電、価格 / Route to the station, service and price |
| `SUM_COST` | 施設経由で終点までの経路、給電、価格 / Route via the station to the goal, service and price |
| `WAITING_SUM_COST` | `SUM_COST` に待ち費用を加算 / Add waiting cost to `SUM_COST` |
| `FUTURE_WAITING_SUM_COST` | 未実装。警告して `WAITING_SUM_COST` を使用 / Not implemented. Warns and uses `WAITING_SUM_COST` |

受信率が 0 や 1 でも両方の設定を起動時に検査します。上記以外の値や空欄はエラーです。

Both settings are checked at startup, even at reception rates of 0 or 1. Empty or unknown names stop the run.

## CS 選択のばらつき / Dispersion in station choice

費用を使う戦略で、実行可能な急速 CS の上位 2 施設を比較する例です。`vehicleRoutingParam.txt` に `0,1,0,0,0,1,0,1` を指定し、`WAITING_SUM_COST` で走行・給電・待ちをそれぞれ秒換算します。次の値を `init.txt` に記入します。

For a cost-based strategy, this example compares the two best feasible fast stations. Use `0,1,0,0,0,1,0,1` in `vehicleRoutingParam.txt` with `WAITING_SUM_COST` to weight driving, charging and waiting equally in seconds. Add the following lines to `init.txt`.

```text
CS_SELECTION_RULE=TOP_K_LOGIT
CS_LOGIT_K=2
CS_LOGIT_TEMPERATURE=43.280851
```

既定は `ARGMIN` です。`TOP_K_LOGIT` の温度 T は一般化費用と同じ単位で、候補 i の重みは `exp(-(C_i - C_min) / T)` です。温度が高いほど費用差に鈍感になります。全費用を同じ倍率で換算するときは、温度と切替改善幅も同じ倍率にします。円建てで比較するときの温度は円です。

The default rule is `ARGMIN`. For `TOP_K_LOGIT`, the weight of option i is `exp(-(C_i - C_min) / T)`, where T has the same units as generalized cost. Higher T reduces sensitivity to cost differences. If you scale all costs by a constant, scale T and the minimum switch gain by the same factor. In a yen-based comparison T is in yen.

初回判断で選択肢がちょうど 2 つ、費用差が Δ > 0 の場合、安い方の確率 p は `1 / (1 + exp(-Δ/T))` です。目標の p が 0.5 より大きく 1 未満なら `T = Δ / ln(p / (1 - p))` で逆算できます。60 秒差で 80% を想定すると T は約 43.28 秒です。等費用ではどの温度でも 50% ずつです。

For an initial choice between exactly two options with cost gap Δ > 0, the cheaper option has probability `p = 1 / (1 + exp(-Δ/T))`. For a target between 0.5 and 1, use `T = Δ / ln(p / (1 - p))`. At a 60 s gap, a target of 80% gives T ≈ 43.28 s. Equal costs give 50% each at every positive temperature.

| 温度 T / Temperature | 60 秒差で低費用側を選ぶ確率 / Probability at a 60 s gap |
|---:|---:|
| 30 | 88.1% |
| 43.280851 | 80.0% |
| 60 | 73.1% |
| 120 | 62.2% |

`K` は急速 CS の枠数です。境界で同額の施設は残り枠を均等に分けます。直行・目的地・域外等の案は別枠なので、K=2 でも選択肢が 3 つ以上になる場合があります。到達不能な候補は抽選されません。目標維持や切替制限がある場合、実入庫の比率は初回確率と異なります。

K limits fast stations. Ties at the cutoff share the remaining slots equally. Direct, destination and external options have separate slots, so K=2 can still yield more than two choices. Unreachable options are excluded. Target retention and switching rules can make admission shares differ from initial probabilities.

実測との比較には、判断時点で利用できた費用と候補集合を使います。まず初回選択で温度を推定し、別の時間帯や OD で選択率、待ち時間の 95 パーセンタイル、目標変更回数、未到達台数を確認します。隣接するシードでは車両別の乱数列が重なることがあります。反復ごとに十分離したシードを記録し、方式間は同じシードで比較してください。

Calibrate T using the choices and costs available at the initial decision. Validate on held-out time periods or OD pairs using choice shares, 95th-percentile waits, target changes and non-arrivals. Adjacent seeds can reuse vehicle-level random streams. Record well-separated seeds for repeated runs and pair the same seeds across methods.

## ステップごとの電池収支 / Battery balance per step

車両の行動後に `VehicleEV::stepEnergy()` で当該ステップの収支 [J] を取得できます。`Road` は信号停止や入庫までの走行を含み、`netRoadJ()` は確定した電池増分の符号を反転した値です。回生超過時は負になります。`Station` は充電時の交流入力・電池受入・損失、`None` は待機・接続準備などで、どちらも道路の標本には含めません。

After a vehicle acts, `VehicleEV::stepEnergy()` returns the step balance [J]. A `Road` step includes signal stops and the approach to station admission. Its `netRoadJ()` is the negative of the committed battery change, so surplus recovery yields negative use. A `Station` step reports AC input, battery gain and loss. Neither a station step nor a `None` step such as queuing or connection preparation supplies a road sample.

受入回生 `acceptedRegenJ()` は、同時に補機に使った分と電池の実増分 `batteryRegenJ()` の合計です。電力上限による制限 `drive.limitedJ()` と電池容量による超過 `change.rejectedJ` は別です。走行時の正味消費は「駆動要求＋補機要求−受入回生−供給不足」です。Wh には J を 3,600 で割って換算します。

`acceptedRegenJ()` includes recovery used directly by auxiliaries and the actual battery gain `batteryRegenJ()`. The power limit (`drive.limitedJ()`) and battery overflow (`change.rejectedJ`) are separate. Net road use equals propulsion plus auxiliary demand, less accepted recovery and unmet load. Divide joules by 3,600 for Wh.

## 方向別の消費実績 / Energy by direction

`FLAG_OUTPUT_EV_LINK_ENERGY=true` で、終了時に `result/evLinkEnergy.csv` を出力します。車種別に `from_id → via_id` の単路と、さらに `to_id` を持つ下流交差点の通過を分けます。境界を越えるステップは開始時点の道路要素に全量を計上し、信号待ちも含めます。CS 入庫は単路の完走です。構内待機・充電・出庫は交差点通過に含めません。

Set `FLAG_OUTPUT_EV_LINK_ENERGY=true` to write `result/evLinkEnergy.csv` at shutdown. The file separates each vehicle type's section (`from_id → via_id`, blank `to_id`) from downstream junction movements (with `to_id`). A boundary step belongs to the element occupied at its start. Signal stops count. Admission finishes a section. Queuing, charging and departure at a station do not count as junction crossings.

旅行時間と同じ観測窓 `[start_ms,end_ms)` を使い、退出した窓に走行全体を帰属させます。最終窓 `closed=0` は最終実行時刻に 1 ステップを足した値を終端とし、参照用のみです。未完走と流出なしは出力しません。1 行の `count` は完走件数、`net_mean_wh` は正味消費の平均 [Wh]、`net_variance_wh2` は母分散 [Wh²]、残りの電力量列は窓内合計 [Wh] です。

Each complete traversal goes to the travel-time window `[start_ms,end_ms)` containing its exit. The final open window (`closed=0`) ends one step after the last simulated timestamp and is for reporting only. Unfinished traversals and bins without exits produce no rows. Each row gives a traversal `count`, net mean `net_mean_wh` [Wh], population variance `net_variance_wh2` [Wh²] and component totals [Wh].
## 再探索の時刻 / Scheduling a new decision

既定では情報受信車が交差点を出るたびに再評価し、その他の車両は目標がない場合か現在の経路を維持できない場合に選択します。次の `init.txt` の例では、充電施設へ向かう車両の通常判断を 30 分周期にまとめ、再評価の間隔を 2 分以上とします。時間は 0〜4294967295 の整数ミリ秒です。

By default, receivers reconsider at every intersection exit. Other EVs choose when they lack a target or cannot keep their route. These `init.txt` settings schedule ordinary decisions for station-bound vehicles every 30 minutes and leave at least 2 minutes between reviews. Use integer milliseconds from 0 to 4294967295.

```ini
CS_RESELECT_PERIOD_MS=1800000
CS_RESELECT_MIN_INTERVAL_MS=120000
FLAG_GATE_CS_RESELECTION=true
```

期限はシミュレーション開始からの周期境界です。刻みが 30 分をまたぎ、次の交差点流出が 30 分 12 秒なら、保留要求や情報更新もまとめてその時点で 1 回だけ選びます。最小間隔内なら次の機会まで要求を保留します。初回・閉鎖・到達不能は間隔の制約を受けません。直行確定後と構内待機・充電中は周期の対象外です。入庫または取消で保留理由を破棄します。

Deadlines are aligned with simulation time. If a step crosses 30 minutes and the next exit is at 30 min 12 s, any deferred requests and updates are coalesced into one decision there. Requests within the minimum interval wait for the next eligible exit. Initial selection, closure and lost reachability bypass the interval. Direct travel, queuing and charging are outside the periodic schedule. Admission and cancellation clear pending reasons.

`FLAG_GATE_CS_RESELECTION=false` なら周期判断を通常判断に追加します。`FLAG_STAGGER_CS_RESELECTION=true` は車両 ID から位相を決め、乱数を消費しません。`FLAG_CS_RESELECT_ON_INFO=true` は遅延配信を有効にした情報受信車について現目標の有効な新着情報を契機にします。詳細出力の `CS decision` は最初の要求時刻・実行時刻 [ms] と理由の和を示します。初回 1、通常 2、周期 4、情報 8、保留 16、閉鎖 32、到達不能 64 です。

With `FLAG_GATE_CS_RESELECTION=false`, periodic checks supplement ordinary decisions. `FLAG_STAGGER_CS_RESELECTION=true` derives each phase from the vehicle ID without random draws. With delayed information enabled, `FLAG_CS_RESELECT_ON_INFO=true` triggers a review on a fresh delivered report for a receiver's current station. The verbose `CS decision` line reports the earliest request and execution times [ms] and a sum of reason flags. Values are initial 1, ordinary 2, periodic 4, information 8, deferred 16, closed 32 and infeasible 64.

## 充電先の切替 / Switching stations

`CS_RESELECT_MIN_INTERVAL_MS` は再評価の頻度を調整します。再評価後の目標変更は別途、次の設定で制限できます。どちらも 0 で制約を解除します。

`CS_RESELECT_MIN_INTERVAL_MS` controls how frequently an EV reconsiders its plan. The following settings separately limit switches after reconsideration. Zero disables each limit.

```ini
CS_SWITCH_MIN_GAIN=2
CS_SWITCH_MIN_INTERVAL_MS=60000
```

最小費用または多項ロジットで選んだ案と現在の充電先を同じ情報時点で比べます。この例では初回の経路確定または前回の目標変更から 60 秒以上が経過し、費用が 2 以上下がると切り替えます。費用が 101 から 100 になるだけなら現目標を維持します。同じ目標の再確定で時計は戻りません。改善幅は非負の有限値で、比較方式に応じた費用の単位です。時間は 0〜4294967295 の整数ミリ秒です。評価に費用を使わない `RANDOM` は対象外です。

Compare the minimum-cost or logit proposal with the current station using the same information at this decision. The example allows a change after at least 60 seconds since initial commitment or the last change, with a reduction of at least 2 cost units. A drop from 101 to 100 keeps the current station. Reaffirming a target leaves the clock unchanged. Specify a finite nonnegative gain in the scoring strategy's units and an integer duration of 0–4294967295 ms. The unscored `RANDOM` strategy is exempt.

`FLAG_KEEP_CHARGING_TARGET=true` は有効な現目標の維持を優先します。閉鎖・通行規制・残量不足などで現目標が実行可能な候補から外れると、これらの制約はすべて解除されます。最小間隔内や保持優先の場合はロジット抽選を省き、改善幅で棄却した場合も引き直しません。

`FLAG_KEEP_CHARGING_TARGET=true` takes precedence for a still-feasible target. Closure, road restrictions or insufficient energy remove an infeasible target from comparison and release all holds. Keeping a target or enforcing the time limit skips the logit draw. Rejecting a proposed switch for insufficient improvement does not trigger another draw.

## 域外の充電機会 / Charging beyond the boundary

`FLAG_USE_EV_EXTERNAL_CS=true` は `FLAG_CHECK_EV_ROUTE_ENERGY=true` と `evExternalCS.txt` を必要とします。既定は無効です。指定した OD 出口だけに、域内最終単路の直後の予測時刻と残量から域外の候補を評価します。評価だけでは域内の経路、CS 選択、入庫、待ち行列、給電量は変わりません。

`FLAG_USE_EV_EXTERNAL_CS=true` requires `FLAG_CHECK_EV_ROUTE_ENERGY=true` and `evExternalCS.txt`. It defaults to off. For designated OD exits, each internal proposal supplies the projected time and energy after its final section. Evaluation alone leaves internal paths, station choices, admissions, queues and delivered energy unchanged.

ヘッダーなしの 14 列です。1 行が 1 候補で、区間は走行順に `距離m:時間s:正味消費kWh` を `|` で連結します。負の消費は回生です。下例は Data3 の 3 → 4 の出口から、無料の施設 B を利用する案と無充電案を比べます。

Each headerless row gives one alternative with 14 fields. Join road legs in travel order with `|`, each as `metres:seconds:net_kWh`. Negative demand means recovery. This example compares a free station B with skipping charging at exit 4 from node 3 in Data3.

```text
4,3,DEFAULT,0,200000,B,OPEN,60,0,60,1800,12,10000:600:7,2000:100:1
4,3,DEFAULT,0,200000,NONE,OPEN,0,0,0,0,12,12000:700:8,0:0:0
```

| 列 / Columns | 日本語 | English |
| --- | --- | --- |
| 1–5 | 出口 ID、直前の交差点 ID、目的、退出時刻の開始・終了 [ms]。開始を含み終了を除く | Exit, incoming node, purpose and exit-time window [ms], inclusive start and exclusive end |
| 6–7 | 施設名（無充電は `NONE`）、`OPEN`・`CLOSED`・`DENIED` | Station name or `NONE` to skip, then `OPEN`, `CLOSED` or `DENIED` |
| 8–11 | 電池側出力 [kW]、給電単価 [円/kWh]、待ち [s]、待ちを含む滞在上限 [s]。無充電は OPEN と全て 0 | Battery power [kW], tariff [JPY/kWh], wait [s], maximum dwell including wait [s]. For `NONE`, use OPEN and four zeros |
| 12–14 | 旅程終端の目標 [kWh]、施設までの区間列、施設から終点までの区間列。区間なしは `0:0:0` | Target energy at trip end [kWh], legs before the station and legs after it. Use `0:0:0` for no travel |

目的はシナリオ単位の `EV_EXTERNAL_CS_PURPOSE` と照合します。目的・施設名には英数字、`_`、`-` を使います。同じ適用範囲では終端目標を統一し、同一施設を重複させません。充電量は、全区間で予備量を保ち終端目標に届く最小量です。無充電は予備量を必須とし、目標との差は不足量として残します。料金は給電分だけで、時間や不足量を金額に換算しません。

Purpose matches the scenario's `EV_EXTERNAL_CS_PURPOSE`. Use ASCII letters, digits, underscores and hyphens for purpose and station labels. Overlapping profiles must share a terminal target and use distinct stations. A charging option requests the minimum energy that maintains reserve throughout and meets the endpoint target. Skipping still requires the reserve and reports a target shortfall. The bill covers external electricity only. Time and shortfall are separate.

`ChargingRouteTrial::external` が各経路案の予測です。`result/evExternalCS.csv` では各実退出の `actual_*` と、その時点から試算し直した各案の `forecast_*` を区別します。`missing_profile` は対象出口で条件不一致、`no_continuation` は全案不可、`no_charge` は無充電成功です。未完走や対象外の出口は出力しません。

`ChargingRouteTrial::external` holds predictions for each candidate route. In `result/evExternalCS.csv`, `actual_*` records the actual exit and `forecast_*` recomputes each alternative from that state. `missing_profile` means no applicable row at a designated boundary, `no_continuation` means all alternatives failed, and `no_charge` reports successful travel without charging. Unfinished trips and other exits produce no rows.

行動比較または希望量選択で域内急速CSと域外行程を組み合わせて選んだ場合、出庫時の実残量と時刻から出口の到達時刻・残量を再予測します。選んだ域外施設または無充電案（`NONE`）を維持できる経路を再探索し、成立しない場合は `continuation_unavailable` として停止します。別施設や無充電案への自動切替は行いません。域外行程の観測だけを有効にした場合、この制約は適用されません。

When action or quantity selection pairs a local fast stop with an external plan, the actual battery level and departure time determine a new exit forecast. If the original route no longer supports the selected station or explicit skip (`NONE`), the solver searches for a route that still does. Failure stops the run with `continuation_unavailable`. No other action is substituted. Observation alone imposes no such constraint.

## 出発時の比較と次の分岐への先送り / Planning at departure and deferring a decision

通常は低残量になるまで充電先を比較しません。早めに比較したい場合は、次のように `init.txt` を設定します。出発地で最初の単路と位置を確定した後、最初の車線選択の前に 1 回評価します。情報の配信・再評価だけを有効にしてもこの動作は始まりません。

Normally an EV waits for low charge before comparing options. These `init.txt` settings enable an initial comparison after the vehicle has a known position and outgoing road, before the first lane choice. Enabling information delivery or periodic checks alone preserves the ordinary low-charge trigger.

```ini
FLAG_PROACTIVE_CHARGING=true
CS_DEFER_POINTS=11
CS_DEFER_MAX_MS=1800000
EV_ROUTING_RESERVE_SOC=0.05
```

例えば交差点 10 から A に向かう分岐と、その先の 11 で B に向かえる分岐があるとします。選ばれた案が B で、現在の経路と 11 まで同じであり、予備量を含めて旅程全体の到達性を確認できたら、11 に向かう単路に入るときにもう一度比較します。A を選んだ場合は手前で進路を決めるので直ちに確定します。B を保留中は充電用の経由地を挿入せず、予約も入庫も記録しません。

Suppose intersection 10 is the turn for A and a later intersection 11 offers a turn for B. If B wins and the current path matches through 11, the EV can wait until entering the approach to 11. This requires a feasible full continuation including the energy reserve. A wins an immediate commitment because its turn comes earlier. Pending B adds no mandatory waypoint, reservation or admission.

地点の指定は 1〜6 桁の ID をカンマで区切ります。複数ある場合は走行順に最初の該当地点を使い、保留した案をその次の判断で再評価します。地点未指定、期限 0、電池制約の検査なしの場合は先送りしません。期限は 0〜4294967295 の整数ミリ秒です。期限超過時や閉鎖・到達不能時は次の安全な流出時に判断します。期限・情報・周期が重なる場合も比較は 1 回です。

Use one to six digits per ID, separated by commas. The first matching point in travel order is used for a single review. An empty list, zero deadline or disabled energy checks prevent deferral. Enter an integer deadline from 0 to 4294967295 ms. Expiry, closure or lost reachability trigger review at the next safe exit. A coincident deadline, information update and periodic check produce one decision.

詳細ログの `CS decision` は要求と判断、`CS plan` は先送り時の費用・対象・再判断期限または確定・失敗を記録します。費用は判断時点の比較単位です。実際の入庫時刻は `FLAG_OUTPUT_EV_VISITS=true` の `evVisits.csv` で確認します。

Verbose `CS decision` lines report request and decision times. `CS plan` records the provisional cost, station and deadline or a commitment or failure. Costs use the units of that decision. Enable `FLAG_OUTPUT_EV_VISITS=true` and inspect `evVisits.csv` for actual entry times.

## SoC別の受電上限 / Charging limits by SoC

任意の `chargingCurve.txt`（`EV_CHARGING_CURVE_FILE`）に、EV車種ID、[利用可能容量](../ev-battery.md)に対するSoCの下限、電池側受電上限 [kW] を指定します。ファイルを省略した場合と記載のない車種は、従来どおり充電口の出力を使います。

The optional `chargingCurve.txt` (`EV_CHARGING_CURVE_FILE`) lists the EV type ID, lower SoC as a fraction of [usable capacity](../ev-battery.md), and battery-side limit in kW. A missing file or an unlisted type keeps the existing port power.

```text
# type,lower_SOC,battery_kW
8-1,0,60
8-1,0.6,30
```

- 車種ごとに0から始め、1未満で厳密に昇順にします。各行は下限を含み、次の下限の直前まで一定です。上限は正の有限値とします。登録されていないEV車種や不正な行は、行番号を表示して読み込みを中止します。
- 普通・急速CSでは[電池側に換算した充電口出力](../ev-charging.md)と受電上限の小さい方を使います。実給電と予測はいずれも境界で時間を分け、目標残量で止めます。経路上と領域外の仮想CSでは予測到着時の残量を使います。
- 上記は合成例です。利用可能容量50 kWh、電池側60 kWの充電口なら20%から80%へは40分、60%から80%へは20分です。50%から70%の部分充電では60%まで5分、その後10分かかります。待ち時間は含みません。

- Begin each registered EV type at 0 and increase strictly below 1. Each positive finite power limit applies from its lower bound up to the next row for that type. Unknown types and invalid rows stop loading with a line number.
- Normal and fast stations use the lower of the [battery-side port power](../ev-charging.md) and the vehicle limit. Delivery and prediction split time at each breakpoint and stop at the target. Route forecasts and virtual stations beyond the network use the predicted arrival energy.
- This synthetic example assumes a 50 kWh usable battery and a 60 kW battery-side port. Charging to 80% takes 40 minutes from 20% or 20 minutes from 60%. A partial charge from 50% to 70% takes 5 minutes to reach 60% and another 10 minutes to finish. These times exclude queuing.

## EVの駆動効率と回生 / EV drivetrain and regeneration

任意の [`evDrivetrain.txt`](../ev-drivetrain.md) で、車速・車輪仕事率・SoCに応じた駆動効率、回生効率、回生電力上限を車種別に設定できます。省略した項目には従来の計算を使います。

Use the optional [`evDrivetrain.txt`](../ev-drivetrain.md) to specify drive efficiency, regeneration efficiency and a recovery power limit by vehicle type, speed, wheel power and SoC. Omitted quantities keep their legacy behavior.

## EVの利用可能容量 / Usable EV capacity

任意の [`evBattery.txt`](../ev-battery.md) で車種別の利用可能容量を指定できます。既定では `vehicleFamily.txt` の公称容量を全量使います。

The optional [`evBattery.txt`](../ev-battery.md) sets usable capacity by EV type. By default the full nominal capacity in `vehicleFamily.txt` is available.

## EVの補機電力 / EV auxiliary power

任意の [`evAuxiliary.txt`](../ev-auxiliary.md) でシナリオ・車種別の補機電力を指定できます。省略時は2,000 Wです。

Set auxiliary power by scenario and vehicle type in the optional [`evAuxiliary.txt`](../ev-auxiliary.md). The compatibility default is 2,000 W.

`8-1,200,800` は車種8-1に基礎200 W・空調800 Wを指定します。`init.txt` で `FLAG_OUTPUT_EV_AUXILIARY=true` とすると車両別の内訳を出力します。

Use `8-1,200,800` for a 200 W base load and 800 W HVAC on type 8-1. Set `FLAG_OUTPUT_EV_AUXILIARY=true` in `init.txt` to report per-EV energy.

## 充電電力と変換効率 / Charging power and efficiency

普通・急速CSとも、`csList.txt` の7・8列目に電力の基準と効率を指定できます。`19,2,60,AUTO,0,0,AC,0.9` は1口あたり交流60 kW、電池側54 kWです。従来の3・4・6列は電池側定格・効率1です。[設定と電力量の定義](../ev-charging.md)

For both station types, optional columns 7 and 8 of `csList.txt` specify power basis and efficiency. With `19,2,60,AUTO,0,0,AC,0.9` each port supplies 54 kW to the battery from 60 kW AC. Existing 3-, 4- and 6-field rows use battery-side power at unit efficiency. [Configuration and energy accounting](../ev-charging.md)

### 休止中の施設 / Unavailable stations

`csList.txt` で口数または定格出力を0にすると休止扱いになります。起動時に行番号・施設ID・口数・出力を報告し、すべての探索方式で給電先から除外します。普通CSが目的地なら無充電で到着できます。急速CSの道路通過には引き続き下記の通過条件を使います。運用中の出力上限を0にしても接続済みの車両は保持され、上限を戻すと給電を再開できます。

Zero ports or zero rated power in `csList.txt` mark a station as unavailable. Startup reports its line, ID, port count and power. All strategies exclude it from charging visits. A normal station can still be reached as a destination without charging. A fast station retains its through policy. A temporary zero power limit keeps connected vehicles in place so charging can resume when the limit is lifted.

### 構内への入庫 / On-site admission

`csList.txt` の追加待機枠を指定すると、普通・急速 CS とも充電中と構内待機中の合計が口数と待機枠の和に達した時点で入庫を拒否します。未指定なら待機台数は無制限です。空き情報の取得や目標の選択では枠を確保しません。到着時に施設ごとに受入を確定し、その時点の SoC を訪問記録に残します。同時到着時の受入順は保証しません。満車で拒否された車と通過車は訪問にも充電実績にも加えません。

For normal and fast stations the optional waiting spaces in `csList.txt` limit on-site occupancy to ports plus waiting spaces. Omit the field for unlimited waiting. Information and route choices do not reserve places. Each station admits vehicles atomically on arrival and records their arrival SoC. Simultaneous arrivals have no guaranteed order. Neither refused vehicles nor through traffic count as visits or charging sessions.

#### 満車時の転換 / Diversion after refusal

満車で入庫できない場合、急速 CS の実際の流出方向から、残量・予備量・必須経由地・通過規制を満たす行動を一度だけ選び直します。再選択の最短間隔や目標保持、先送りはこの判断に適用しません。拒否元と現時点で満車の代替施設を除外します。拒否元の再試行には別の判断地点と空きの確認が必要です。終点での拒否は未充電の終点到着です。この機能は路上の待機列を生成しません。

After a fast station refuses admission, the EV makes one new decision from the actual exit. It checks remaining energy, reserve, mandatory stops and passage restrictions, bypassing the switching interval, target retention and deferral. It excludes the refusing site and other currently full stations. It may retry the original site at a later decision only after a vacancy. Refusal at the destination still counts as arrival without service. This feature creates no roadside queue.

`FLAG_OUTPUT_ROUTE_OBSERVATIONS=true` では `routeEvents.csv` の `via` が拒否元です。`admission_refused` の理由は `full`、続く `admission_recovery` の理由は `diverted`（別 CS）、`direct`（直行）、`external`（域外充電予定）、`no_alternative`（代替なし）です。`to` は転換先の CS または終点を示し、代替なしでは空欄です。行動比較を使う場合、`redirected` のログには転換先の域外施設名も記録し、自主的な見送りと区別します。代替なしは `cs_full_no_alternative` として通常モードでは該当車だけを未完了で記録し、厳格モードでは計算を停止します。

With `FLAG_OUTPUT_ROUTE_OBSERVATIONS=true`, `via` in `routeEvents.csv` identifies the refusing site. An `admission_refused` event with reason `full` precedes `admission_recovery` with reason `diverted`, `direct`, `external` or `no_alternative`. The `to` field identifies the new station or the destination boundary and is empty for no alternative. In action comparison mode the `redirected` log identifies the planned external station separately from a voluntary choice. A trip with no alternative ends unfinished with reason `cs_full_no_alternative`. Strict routing stops the run.

## 急速充電施設の通過設定 / Fast-station passage

`csList.txt` の施設IDには、道路網に存在する交差点を1回だけ指定します。`19` と `000019` は同じIDです。普通CSは1方向の道路端、急速CSは異なる2方向に接続した地点に配置します。隣接関係は双方に記載します。3方向以上の交差点には配置できません。未登録ID、重複、接続形状の不備は計算開始前にエラーとなります。

List each station once in `csList.txt` using an existing intersection ID. `19` and `000019` denote the same ID. Place a normal station at a one-neighbor endpoint and a fast station at a node with two distinct neighbors. List each adjacency on both sides. Junctions with three or more neighbors are unsupported. Unknown IDs, duplicates and invalid station topologies stop setup before simulation.

`csList.txt` の行ごとに、急速CSで充電しない車両の通過条件を指定できます。従来の3列は `AUTO` と同じです。従来の固定加算は廃止したため、同じ入力でも経路選択が変わる場合があります。

Set the through policy for each fast station in `csList.txt`. Three-column rows use `AUTO`. Removing the former fixed penalty can change routes even with unchanged input.

| 入力例 / Example row | 動作 / Effect |
| --- | --- |
| `19,2,60` | 行き止まり型は通過禁止、他は追加費用ゼロ / Block dead-end sites, otherwise allow passage at zero extra cost |
| `19,2,60,FORBID` | 施設内を抜け道に使えない / No through traffic |
| `19,2,60,ALLOW` | 道路に併設、追加費用ゼロ / Allow passage at zero extra cost |
| `19,2,60,ALLOW,30,45` | 通過1回に距離30 m・時間45秒相当の費用 / Add the weighted equivalent of 30 m and 45 s per pass |

先頭3列は施設ID、収容台数、定格出力（kW）。4列目は `AUTO`・`ALLOW`・`FORBID` のいずれかです。5・6列目は両方を省略するか、有限の非負値で指定します。通過禁止の施設では両方とも0とします。普通CSは終点用なので、通過条件（4〜6列目）は既定値だけを受け付けます。

The first three columns are station ID, capacity and rated power (kW). Column 4 accepts `AUTO`, `ALLOW` or `FORBID`. Omit columns 5 and 6 together or supply two finite nonnegative values. Both must be zero if passage is forbidden. Normal stations are destinations and require the default passage values in columns 4–6.

`AUTO` は急速CSの隣接交差点の一方が道路の端（接続先が1つ）なら行き止まり型と判定します。道路端に近い通過型施設には `ALLOW` を指定できます。通過の指定は充電時の折り返し動作を変更しません。

`AUTO` uses the existing dead-end classification when either neighbor of the fast station has only one connection. Use `ALLOW` for a through road near an endpoint. The policy leaves the turnaround for charging vehicles unchanged.

通過費用は `追加距離 × DISTANCE + 追加秒数 × TIME` です。両重みは車両別の `vehicleRoutingParam.txt` の1・2列目です。実際の走行距離や時刻は増えません。通常車・非充電EVには同じ規則を適用します。単なる経由地指定は通過扱いです。選択された充電先での入出庫と最終到着は除外し、道路の通行規制は引き続き適用します。

Pass cost is `extra metres × DISTANCE + extra seconds × TIME`, using columns 1 and 2 of the vehicle's routing profile. The cost changes route choice without adding simulated distance or elapsed time. The rule applies to regular vehicles and EVs alike, including unserved waypoints. A selected charging visit and a final arrival are exempt. Road restrictions still apply.

## 充電先の到達可能性 / Charging route feasibility

### 急速 CS での希望量 / Requested energy at a fast station

`FLAG_SELECT_CS_QUANTITY=true` で、経路上の急速 CS ごとに希望量を選びます。既定の `false` では従来の 80% 目標を使います。普通 CS の目標には影響しません。有効時は `FLAG_CHECK_EV_ROUTE_ENERGY=false` でも全区間で残量を検査し、到着時の予測残量で給電時間を計算します。

Set `FLAG_SELECT_CS_QUANTITY=true` to choose an energy request at each en-route fast station. The default `false` keeps the 80% target. Normal destination charging retains its existing target. With quantity selection enabled, all legs are checked even with `FLAG_CHECK_EV_ROUTE_ENERGY=false`, and service time uses predicted arrival energy.

```text
FLAG_SELECT_CS_QUANTITY=true
CS_QUANTITY_PRICE_PER_KWH=40
CS_QUANTITY_LATER_PRICE_PER_KWH=20
CS_QUANTITY_TARGET_SOC=0.8
CS_QUANTITY_FINAL_SOC=0.56
FLAG_OUTPUT_EV_VISITS=true
```

候補は、後続行程の途中でも予備量を守る最小量、指定した出発時 SoC までの量、終端 SoC を満たすための量です。回生で後から増える分は、その前の消費に充当できません。容量・時間・予算で制限し、ゼロと重複を除きます。各量で同じ道路経路の時刻・電池残量を再予測し、実行可能なうち支払額と給電時間の換算額の合計が最も安い案だけを施設比較に使います。同額なら少ない量を採ります。速度規制や電池効率が途中で変化する場合にも、列挙した候補間での比較です。

Candidates include the minimum that covers the worst prefix of the onward trip, the configured departure SoC and the amount needed to meet final SoC. Later regeneration cannot cover an earlier climb. Apply capacity, service time and budget limits and remove duplicate and zero purchases. Replay the same road path for every amount with updated times and energy. Keep only the feasible amount with minimum payment plus time cost, preferring the smaller purchase on ties. With changing speed limits or battery efficiency, the comparison covers the enumerated quantities.

`FLAG_COMPARE_CHARGING_ACTIONS=true` と併用する場合、施設内での量の比較にも `EV_ACTION_YEN_PER_SECOND` と `EV_ACTION_SHORTFALL_YEN_PER_KWH` を使います。域外の継続案ごとに終端の残量不足を評価し、現在の施設の料金と域外料金を各1回だけ計上します。明示的な域外行程がなければ、後続の補給を差し引いた不足だけを評価します。充電量の選択を単独で使うときは `CS_QUANTITY_YEN_PER_SECOND` を使います。

With `FLAG_COMPARE_CHARGING_ACTIONS=true`, quantity comparisons use `EV_ACTION_YEN_PER_SECOND` and `EV_ACTION_SHORTFALL_YEN_PER_KWH` too. Compute residual shortfall separately for each external continuation, charging the local and external payments once each. Without an explicit continuation, assess only the deficit remaining after the assumed later purchase. Standalone quantity selection uses `CS_QUANTITY_YEN_PER_SECOND`.

現在の施設は交流側で課金し、目的地での不足分は後続の電池側単価で評価します。明示的な域外行程があれば、その予測を後続単価の代わりに使います。50 kWh の電池で到着時 10 kWh、消費 12 kWh、予備 3 kWh、終端目標 28 kWh、損失なしで今の価格が 40 円/kWh の場合、次の単価が 20 円なら今 5 kWh と次 25 kWh で計 700 円、80 円なら今 30 kWh で計 1,200 円です。これは試験用の例です。

Bill AC input at the current site. Value any terminal deficit at the later battery-side price. An explicit external continuation replaces this later-price assumption. For a synthetic 50 kWh battery with 10 kWh on arrival, 12 kWh consumption, 3 kWh reserve, 28 kWh final target, no losses and a current price of 40 JPY/kWh, a later price of 20 gives 5 kWh now plus 25 kWh later for JPY 700. At 80, buying 30 kWh now costs JPY 1,200.

### 給電時間の評価 / Scoring service time

希望量を選択しない既定設定では、候補の給電費用を判断時点の電池残量から求めます。`init.txt` で `FLAG_SCORE_CS_AT_ARRIVAL=true` とすると、到着時の予測残量から求めた給電秒数を `CS_TIME` で重み付けします。`FLAG_CHECK_EV_ROUTE_ENERGY=false` の場合は到着予測を作らず、判断時の残量を使います。どちらでも、残量検査を行う場合の後続区間の予測には、到着時の残量・待ち・給電を織り込みます。待ちを費用に含める戦略は `WAITING_SUM_COST` です。

With quantity selection disabled, the default service cost uses battery energy at the decision time. Set `FLAG_SCORE_CS_AT_ARRIVAL=true` in `init.txt` to weight service seconds derived from predicted arrival energy by `CS_TIME`. With `FLAG_CHECK_EV_ROUTE_ENERGY=false`, arrival forecasts are skipped and scoring falls back to current energy. Whenever onward feasibility is checked, it includes arrival energy, waiting and service under either scoring rule. Only `WAITING_SUM_COST` adds waiting to the score.

候補比較の再現手順と列の説明は [CS 選択の計測](../cs-benchmark.md) を参照してください。

See [Measuring charging-station choice](../cs-benchmark.md) for the comparison procedure and output fields.

階層探索では集約リンクを走行順に展開します。キャッシュから得た経路も、現在の車両の残量と時刻で再評価します。上り坂の途中で電欠する経路に、後の下り坂の回生分を先に充当することはできません。以下は[設定](settings.md)の `FLAG_CHECK_EV_ROUTE_ENERGY=true`（既定）の場合です。

Hierarchical routes expand into physical sections in travel order. Cached paths are evaluated with the current EV's energy and time. Recovery on a later descent cannot pay for an earlier climb. The checks below apply with the default [setting](settings.md) `FLAG_CHECK_EV_ROUTE_ENERGY=true`.

CS選択では、直行・急速CS経由の各案について、現在位置から目的地までの予測残量を区間ごとに確認してから費用比較・抽選を行います。`init.txt` の `EV_ROUTING_RESERVE_SOC=0.02` は使用可能容量の2%を確保する設定です。既定は `0` です。正の予備量と同じ残量は許容しますが、残量0は電欠と判定します。

Before ranking or sampling, station selection checks each direct or charging plan from the current position to the destination. Set `EV_ROUTING_RESERVE_SOC=0.02` in `init.txt` to reserve 2% of usable capacity. The default is `0`. Equality at a positive reserve is feasible. Zero energy means depletion.

### 発進時の消費予測 / Forecasting a launch

`FLAG_FORECAST_EV_ACCELERATION=true` を指定すると、現在走行している最初の単路で、現在速度から予測巡航速度まで車種別の最大加速度で加速すると仮定します。短い単路では残距離で到達できる速度までとし、残りは等速で走るものとして、電力量、所要時間、次の交差点への進入速度を計算します。既に巡航速度以上の車に回生量を見込むことはありません。実績値を使う場合も、加速分を加えるのは物理予測だけです。既定値は `false` です。

With `FLAG_FORECAST_EV_ACCELERATION=true`, the first section occupied by the EV includes acceleration from its current speed at the vehicle type’s maximum rate, capped by the forecast cruise speed and remaining distance. The model computes energy, duration and junction entry speed for that acceleration and any subsequent cruising. It grants no braking credit for starting above cruise speed. Only the physical part of a blended estimate changes. The default is `false`.

出発時に比較するには `FLAG_PROACTIVE_CHARGING=true` を併用します。例えば利用可能容量 450 Wh、初期 SoC 80%、予備量 10% なら最初の充電までに使えるのは 315 Wh です。最初の CS まで 320 Wh 必要なら、充電量や抽選確率を変えても予備量を維持できません。この小容量の例は境界試験用です。加速の仮定は信号停止や渋滞からの発進を経路全体で再現するものではありません。

Use `FLAG_PROACTIVE_CHARGING=true` to compare plans at departure. In a boundary test with 450 Wh usable, 80% initial SoC and 10% reserve, only 315 Wh are available before the first charge. A station requiring 320 Wh cannot be reached within that budget regardless of purchase amount or selection probability. This approximation does not predict every restart at traffic lights or in queues farther along the route.

### 予備量と判断時点 / Reserve and decision timing

`EV_CHARGING_TRIGGER_SOC=0.35` と `EV_ROUTING_RESERVE_SOC=0.10` を指定すると、走行中に SoC が 35% 未満で探索を要求し、経路の判定では 10% を確保します。給電目標は変わりません。要求後、実際の比較は次の判断地点まで待ちます。50 kWh の例では、閾値と予備量の差は 12.5 kWh です。判断までの消費とそこから CS までの消費の両方をこの差で賄えるか確認してください。初期残量が少ない場合や最初の判断地点が遠い場合は出発時判断も比較してください。

For example, `EV_CHARGING_TRIGGER_SOC=0.35` and `EV_ROUTING_RESERVE_SOC=0.10` request an on-road search below 35% and protect 10% in the forecast. The charge target is unchanged. Evaluation waits for the next decision point. On a 50 kWh battery this leaves a nominal 12.5 kWh between trigger and reserve. Check that the margin covers travel to that decision and then to the station. Compare departure planning for low initial SoC or a long first section.

既定では SoC が 0.2 未満になってから探索を要求するので、予備量は 0.2 未満にします。より高い予備量が必要なら、`FLAG_PROACTIVE_CHARGING=true` で出発時に判断できます。探索要求から候補評価までにも電力を消費します。例えば使用可能容量 50 kWh、予備量 0.199 の場合、評価時の残量が 35.706 MJ では、必要な 35.82 MJ を既に下回っています。設定が有効でも計画は成立しません。

The default search waits until SoC falls below 0.2, so the reserve must be below 0.2. For a higher reserve, `FLAG_PROACTIVE_CHARGING=true` enables a decision at departure. Energy use can continue between the request and the evaluation. With 50 kWh of usable capacity and a valid reserve of 0.199, for example, a decision at 35.706 MJ already falls short of the required 35.82 MJ.

単路の旅行時間実績（未観測時は進入予定時刻の制限速度）、勾配、車両諸元、補機電力から等速走行時の消費を見積もります。将来の発進・停止や渋滞の変化により、実際の消費は予測と異なります。選択したCSに到達できる場合だけ、待ち時間と選択量（既定は80%まで）の給電時間を見込み、出発後の経路を確認します。

The forecast uses steady motion, observed section travel time (or the speed limit at projected entry for an unobserved section), grade, vehicle properties and auxiliary power. Future starts, stops and changes in congestion can alter actual consumption. Only after reaching the chosen station does the forecast account for waiting and service to the selected target (80% by default) before evaluating the onward route.

### 微速時の予測 / Travel time in creeping traffic

単路の空間平均速度が徐行速度（`VELOCITY_CREEP`、既定10 km/h）以上なら、単路長を平均速度で割って旅行時間を予測します。停止時の見込み時間は、次の2値の大きい方です。

- 制限速度での所要時間に、その時点で単路に残る車のうち今回の観測窓内で最も長い滞在時間を加えた値。制限速度が正でない場合は直前の推定値を基準とします。
- 今回の観測窓で単路を出た車の最長通過時間。流入が前の窓でも、その時点から数えます。交差点での待ちに対する方向別の補正は別に行います。

微速時は停止時の見込みを上限として、わずかな前進を全区間へ外挿する影響を抑えます。この上限が徐行速度での所要時間より短い場合、停止から徐行速度まで上限を線形に補間します。徐行速度の設定が0以下なら、正の速度は従来どおり外挿します。

例えば100 m、36 km/hの単路で、1台が120秒間に0.15 m進み、ほかに車がいなければ、予測は130秒です。補機2 kWの単路全体での消費は約0.072 kWhです。速度・交通量・密度の観測値と走行中の実消費は変更しません。流出のない渋滞が何周期も続くと、予測が実際の待ち時間を下回ることがあります。

At or above the creep speed (`VELOCITY_CREEP`, default 10 km/h), the forecast divides section length by space mean speed. At a standstill it uses the larger of the following two times.

- Free-flow time at the speed limit plus the longest time a current occupant spent on the section within this window. A nonpositive speed limit uses the previous estimate as the base.
- The longest full traversal completed in this window, including time since entry in an earlier window. Directional adjustments for intersection delay apply separately.

Below creep speed, the standstill estimate limits extrapolation of tiny movements. If that limit is shorter than the time at creep speed, the limit increases linearly between the two values as speed rises. A nonpositive creep speed leaves all positive speeds uncapped.

On a 100 m section at 36 km/h, a single vehicle moving 0.15 m in 120 s yields a 130 s forecast. A 2 kW auxiliary load then uses about 0.072 kWh over the full section. Measured traffic speed, volume, density and actual driving energy are unchanged. With no departures for several cycles, this estimate can understate the actual wait.

既定は上記の物理推定です。`init.txt` で `FLAG_USE_EV_LINK_ENERGY=true` にすると、直近の確定済み観測窓で同車種・同方向の消費実績を参照します。CSV 出力は不要です。探索開始時点で参照可能な旅行時間と電力量を使い、通常探索、キャッシュ経路の再評価、代替経路探索で同じ予測を使います。走行済みの部分がある最初の単路と CS 出庫時の交差点は物理推定を使います。

The physical estimate above is the default. Set `FLAG_USE_EV_LINK_ENERGY=true` in `init.txt` to include observations of the same type and direction from the most recently closed window. CSV output is optional. Route checks, cache replay and alternative searches use the travel time and energy known at decision time. A partially traveled first section and a junction crossed after station service use physics alone.

単路と下流交差点を別々に扱い、完走件数を n、`EV_LINK_ENERGY_MIN_SAMPLES` を N（既定 3）として実績平均の重みを `min(1, n/N)` とします。残りが物理推定の重みです。未観測時は物理推定に戻り、観測済みのゼロや回生による負値は保持します。N は比較用の設定値で、実データによる校正値ではありません。

For each section and movement separately, the observed mean receives weight `min(1, n/N)`, where n is the completed count and N is `EV_LINK_ENERGY_MIN_SAMPLES` (default 3). The remaining weight goes to physics. A missing observation falls back to physics. Observed zeros and net recovery retain their sign and value. The default threshold is a tunable scenario parameter without empirical calibration.

実績を有効にすると走行中に窓別の履歴を保持するため、使用メモリは観測数に応じて増加します。`EVRouteForecast::advance` の任意の `Energy` 引数で区間と交差点の予測値 [J]、件数、根拠（`Physical` / `Blended` / `Observed`）を取得できます。

With observations enabled, memory usage grows with the window history kept for the run. The optional `Energy` argument to `EVRouteForecast::advance` reports predicted joules, sample size and basis (`Physical`, `Blended` or `Observed`) for the section and junction.

CTest の `charging-routes` に含まれる `test_energy_followers` は、合成道路網で同じ 7 台の走行を両設定で比較します。発生直後の残りの行程を評価し、初回と空の観測窓の直後は物理推定に戻ることを確認します。後続 6 台の平均絶対誤差は物理推定 79.08 Wh、実績併用 77.87 Wh、過小予測率は共に 100% でした。単一条件の動作確認であり、実交通での精度向上を示す値ではありません。

The `test_energy_followers` case in CTest's `charging-routes` compares the same seven trips in both modes on a synthetic network. It forecasts the remaining journey just after insertion, verifying physical fallback on the first trip and after an empty window. For the six later trips, mean absolute error was 79.08 Wh with physics alone and 77.87 Wh with observations. Both underestimated all six trips. This single scenario does not establish accuracy on real traffic.

急速CSの出庫直前に、実際の充電後残量と出庫時刻で残りの経路を再評価します。最初の単路は全長を走るものとし、入庫前の走行距離を差し引きません。元の経路が使えない場合は、出庫方向と残りの必須経由地を保って終点までの代替経路を探します。利用できる経路がない場合は、下記の失敗時の処理を適用します。

Immediately before leaving a fast station, the EV checks the remaining route using the energy actually stored and the departure time. It counts the full first outgoing section. If the planned route fails, it searches for another path to the same destination with the same exit direction and remaining mandatory stops. If no path works, the failure rules below apply.

充電候補の最初の経路が予測電力量不足で棄却された場合、同じ急速CSを経由する別経路を探索します。終点への直行を比較する方式では直行案も再探索します。走行済みの距離、必須経由地、進入規制、通過費用を考慮し、給電後も終点まで確認します。元の重みで評価し、1施設につき1候補を比較・抽選します。

If the initial route via a fast station fails its energy check, the solver tries another route via that station. Strategies that consider direct travel also retry the direct trip. The search accounts for distance already travelled, mandatory waypoints, access restrictions and through costs, and checks the remaining trip after charging. The original road weights apply. Each station contributes at most one candidate for ranking or sampling.

同じ進入方向に合流しても、到着時刻、残量、進入速度、経由地の進捗または給電の有無が異なる経路は別々に検査します。例えば合流後に2 kWhが必要で予備量が0.5 kWhなら、5分で到着して残り1 kWhの案は棄却され、7分で到着して残り3 kWhの案は1 kWhを残して到達できます。

Paths reaching the same approach remain distinct if they differ in arrival time, energy, incoming speed, waypoint progress or service state. For example, if the last leg needs 2 kWh with a 0.5 kWh reserve, an arrival after 5 min with 1 kWh fails. An arrival after 7 min with 3 kWh can reach the station with 1 kWh left.

ログの `first_path=battery_infeasible` と `section` は最初の経路の診断です。`alternatives=found` は別経路が成立、`exhausted` は探索範囲の候補を使い切ったことを表します。経由地間で同じ向きの単路を繰り返す周回を除き、メモリ使用量を抑えるため1候補あたり最大65,536件の到着状態を保持します。上限で未探索の経路が残り、実行可能な案が見つからない場合は `incomplete` と表示します。予測欠損などがなく試算した経路が電力量不足の場合も、このときの打ち切り理由は `search_incomplete` です。

The log fields `first_path=battery_infeasible` and `section` describe the initial route. Alternatives report `found` for a feasible route or `exhausted` when the search space is exhausted. The search excludes loops repeating a directed section between gates. To bound memory it stores at most 65,536 arrivals per candidate. If this limit leaves paths unexplored and no feasible route was found, the result is `incomplete`. When the paths checked otherwise failed solely for lack of energy, the stop reason in this case is `search_incomplete`.

現在の経路と試算した全候補が、いずれも予測電力量の不足だけで棄却された場合、通常モードではそのEVの走行を打ち切り、出発時の判断で失敗すれば発生処理直後に、走行中なら並列処理の終了後に除去します。他車の計算は継続します。`RANDOM` で急速CSがない場合は現在の経路で判定します。試算していない別経路なら到達できる可能性は残ります。

If the current route and every tested candidate fail solely because of predicted energy shortfall, normal mode ends that EV's trip and removes it right after generation for a failed departure plan, or after parallel actions for an on-road failure. Other vehicles continue. With `RANDOM` and no fast stations, the current route alone determines the outcome. An untested route might still be feasible.

通常モードでは、すでに通過した任意の急速CSへ戻れない場合も、終点までの一本道で直行と現経路の両方が予測電力量不足なら、そのEVだけを除去します。残る必須訪問は通常のOD終点だけで、進入する単路の先に分岐・折返し・別のCSがなく、全ての立寄り案が実際に到達済みのCSへの `no_route` である場合に限ります。候補別ログの `no_route` は残し、走行打ち切り理由は `battery_infeasible` とします。充電せずに通過したCSは充電訪問数に含めません。

In normal mode, an EV can also be removed individually on the final corridor if both its direct trial and its current plan fail the energy check. Only the terminal OD may remain mandatory. There must be no branch, U-turn or other station ahead of the committed exit. Every optional stop must have returned `no_route` for a fast station the EV has physically reached. Candidate logs retain `no_route`, while the trip ends with `battery_infeasible`. Passing through without charging does not count as a charging visit.

通常モードで、次の3つの場合も当該EVだけを `battery_infeasible` として終了します。

- 交差点で予定と異なる合法な単路へ流出し、実際の流出先から直行と全充電候補を調べ、代替探索を尽くしても全案が予測電力量不足だった場合。流入方向が旧経路と一致することを確認します。
- すでに単一接続の終点（通常のODまたは普通CS）への最終単路に入り、直行と現経路がともにその単路で不足し、直行の代替探索が完了した場合。未訪問の必須経由地や別の充電目標がなく、任意の急速CSがすべて `no_route` なら、それらを通過した実績は問いません。

- 費用を評価する選択方式で、利用可能な行き止まりの急速CSが確定済みの充電先であり、通り抜けが禁止されている場合。代替探索を尽くした充電案と現経路が同じ進入単路で不足し、直行を含む他の候補がすべて経路なしのときに限ります。選択を保留中の車両や進入規制違反は対象外です。

Normal mode also ends just the affected EV trip with `battery_infeasible` in three cases.

- After a legal turn that differs from the plan, the incoming road matches the plan and exhaustive searches from the actual exit reject the direct route and every charging candidate for insufficient energy.
- On the last section into a single-connection OD or normal charging destination, both the direct and current plans fail the energy check on that section and the direct search has exhausted alternatives. With no remaining waypoint or other charging target, optional fast stations that all report `no_route` need not have been passed earlier.
- With cost-based selection, the committed fast station is available, at a dead end and closed to through traffic. Both the exhaustive station trial and the current plan must fail the energy check on the same approach. All other choices, including the direct trip, must have no road route. Deferred decisions and entry violations are excluded.

厳格モードでは同じ条件で計算全体が停止します（終了コード1）。利用できる案がなく、通行禁止、予測欠損、経路異常などが関係する場合は、通常モードでも停止します。標準エラーには車両ID、`time_ms`、`reason`、判断時残量 `remaining_j` [J]、予備量 `reserve_j` [J]、最初の不足区間 `section` を記録します。[出力の読み方](outputs.md)も参照してください。

Strict mode stops the run with exit code 1 for the same shortfall. If no usable plan remains and a restriction, missing forecast or invalid route is involved, even normal mode stops. Check stderr for the vehicle ID, `time_ms`, `reason`, battery energy at the decision (`remaining_j` in J), required reserve (`reserve_j` in J) and the first deficient section (`section`). See [output interpretation](outputs.md).

## 施設電力上限 / Site power limit

`init.txt` の `CS_SITE_POWER_FILE=site.txt` で施設ごとの上限を指定できます。相対パスは実行時の作業ディレクトリから解決します。ファイルの各行は `CSのID,合計kW` で、例は `19,90` です。急速・普通のいずれにも使えます。単位の基準点は `csList.txt` の定格と共通です。未設定の施設は従来動作を維持し、明示した 0 は接続を保ったまま給電を休止します。未知・重複 ID、負値、非有限値はエラーです。

With `CS_SITE_POWER_FILE=site.txt` in `init.txt`, specify one `station ID,total kW` per line, for example `19,90`. Relative paths start in the working directory. Both fast and normal sites use the same power basis as their rating in `csList.txt`. Omitted stations retain their original behavior. Zero pauses delivery without disconnecting. Unknown or duplicate IDs and negative or nonfinite values are errors.

上限を設けると、各刻みの行動前に接続済みの車両を確定し、口の定格、出力指令、車両の受電上限に達するまで電力を均等に配ります。受電上限の変化と給電完了の時点で余剰を再配分します。途中で空いた口に入る次車は次の刻みから給電します。電池側 60 kW の 2 口、施設上限 90 kW なら通常は各 45 kW、片方が 20 kW までなら 20 kW と 60 kW です。

A capped site freezes connections before each action phase. It splits battery-side power equally up to each port rating, command and vehicle acceptance limit, redistributing at changes of acceptance or completion. A newly promoted vehicle starts in the next step. Two 60 kW battery-side ports under a 90 kW site cap each deliver 45 kW. If one vehicle accepts only 20 kW, the allocations become 20 and 60 kW.

充電量の選択で給電時間を制限するときは、施設内の配分を反映して時間内に受け取れる量を候補の上限とします。60 kW の施設を 2 台が 60 秒間等分する場合、各車の上限は電池側で 0.5 kWh です。待ち時間はこの 60 秒に含めません。

When a charging request has a time limit, the candidate quantities are capped by the energy deliverable under site sharing. Two EVs sharing a battery-side 60 kW site equally for 60 seconds can each request up to 0.5 kWh. Waiting does not count against those 60 seconds.

予測は接続車と待機列の複製を使い、確定した希望量、残り時間・予算と受電上限の変化を実充電と同じ規則で扱います。現在の出力指令が続くと仮定し、予測時点より後の新規到着は考慮しません。待ちは口の引継ぎまで、給電時間は対象車自身の分です。待ち情報の遅延配信時は未配信の利用状況を使わず、新規候補の給電時間は単独利用で見積もります。

The forecast copies connected and queued requests, honoring confirmed targets, remaining time and budget, and changes in acceptance with the same allocation as delivery. It holds current commands fixed and assumes no further arrivals. Waiting ends at port handoff. Service time counts only the requester's charge. In delayed-information mode, new candidates use single-user service estimates to avoid disclosing unpublished occupancy.

上記の 90 kW の例で残り 1 kWh と 4 kWh、損失・待機車なしなら、1 台目は 80 秒後、2 台目は残り 3 kWh を 60 kW で受け取り開始から 260 秒後に完了します。100 ms 刻みの回帰試験 `site-power` では、それぞれ 800、2,600 刻みで予測と一致します。

At the 90 kW site above, with 1 and 4 kWh outstanding, no losses and no queued EVs, the first EV finishes after 80 s. Its peer receives the remaining 3 kWh at 60 kW and finishes at 260 s. The `site-power` regression checks zero timing error at steps 800 and 2,600 with a 100 ms step.

### 普通CSの車両別出力指令 / Per-EV commands at normal stations

普通CSの C++ API では、`setOutPower(3.0)` が未指定車の共通値です。接続後、各ステップの `initCharge()` より前に `setOutPower("A", 2.0)` と指定すると、接続中のIDが A の車両だけに 2 kW を指令します。個別の 0 kW は接続を維持した休止です。`clearOutPower("A")` で共通値に戻り、離脱すると個別指令は失効します。接続車を一意に特定できないID、負値、非有限値は `false` を返し、従来の指令を保持します。

The normal-station C++ API uses `setOutPower(3.0)` as the default per EV. After connection, before the step's `initCharge()`, call `setOutPower("A", 2.0)` to request 2 kW for the connected EV with ID A. An explicit 0 kW pauses the connection. `clearOutPower("A")` restores the default. Disconnecting expires the override. If the ID does not uniquely identify a connected EV, or the value is negative or non-finite, the call returns `false` without changing the command.

指令は定格と同じ電力基準を用い、定格・車両の受電上限・施設上限を適用します。実給電の合計は `instantaneousCharge()` が返す電池側の J をステップ幅の ms で割って kW に換算します。例えば損失や追加制約がなければ、2・3・5 kW の3台は 100 ms で合計 1,000 J、平均 10 kW です。

Commands use the same power basis as the rating and remain subject to the rating, vehicle acceptance and site limit. Divide the accepted battery energy in J from `instantaneousCharge()` by the step length in ms to obtain mean battery kW. Without losses or further constraints, 2, 3 and 5 kW deliver 1,000 J in 100 ms, averaging 10 kW in total.
