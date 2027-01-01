# 結果の読み方 / Reading simulation results

[最初の実行 / Quick start](quickstart.md) · [入力例 / Examples](../../examples/README.md) · [設定 / Settings](settings.md) · [入力 / Inputs](inputs.md) · [トリップ集計 / Trip analyzer](analyze_trips.py)

## 1. まず到着を確かめる / Check arrivals first

まず[EV 1台の実行例](quickstart.md)の2通りの計算を行います。`-L` でトリップ出力を有効にし、`init.txt` に `FLAG_OUTPUT_ROUTE_OBSERVATIONS=true` を指定した例です。以下は初回実行後、リポジトリ直下で実行します。再実行した場合は、各ケースで今回の出力ディレクトリ（`result2/` など）を指定してください。

Run both [single-EV examples](quickstart.md) first. They enable trip output with `-L` and use `FLAG_OUTPUT_ROUTE_OBSERVATIONS=true` in `init.txt`. Run these commands from the repository root after the first run. For subsequent runs, select each case's new output directory, such as `result2/`. The analyzer uses only the Python 3.7+ standard library.

```bash
python3 -B doc/manual/analyze_trips.py build/ev-demo/full/result
python3 -B doc/manual/analyze_trips.py build/ev-demo/short/result
```

| ケース / Case | 出力の確認 / Expected fields |
| --- | --- |
| `full` | `trips=1`, `completed=1`, `reached_goal=1`, `ev_completed=1`, `charged=1`, `wait_ms=0`, `service_ms=20500` |
| `short` | `trips=1`, `unfinished=1`, `completed=0`, `charged=0` |

`charged` はサービス時間が正の完了車両数です。実際に電池へ入った電力量を知るには[電力と効率の定義](../ev-charging.md)も確認してください。

`charged` counts completed EV trips with positive recorded service time. Time alone cannot establish energy delivered. See [power and efficiency](../ev-charging.md).

[集計例](analyze_trips.py)は同じ反復の `vehicleTrip.txt` と `routeObservations.csv` を車両IDで結合し、JSONを1行出力する。列数、時刻、OD、重複、片方にしかない車両などを検査する。ファイル欠落や不整合では標準エラーに理由を示し終了コード2を返す。配置前の探索失敗だけは観測行のみでよい。

The [analyzer](analyze_trips.py) joins the two files by vehicle ID within one run. It emits one JSON object on success. Missing files, invalid widths, inconsistent times or OD, duplicate IDs and unmatched rows produce a diagnostic on stderr and exit code 2. A routing failure before insertion legitimately has only an observation.

| JSON | 集計対象 / Population |
| --- | --- |
| `trips` | 道路に配置された車両の記録数 / Trip rows for vehicles placed on the road |
| `completed`, `reached_goal` | 最終目標で退出した台数、そのうち当初の要求終点で退出した台数 / Exits at the final goal, then the subset also at the originally requested goal |
| `unintended_exit` | 最終目標と異なるODで退出した台数 / Exits at an OD other than the final goal |
| `unfinished`, `interrupted`, `routing_failed`, `stranded` | 配置後の時間切れ、中断、経路・充電計画の不成立、実電欠 / On-road time limit, interruption, routing or charging plan failure, physical depletion |
| `pre_entry` | 配置前の探索失敗。`trips` の外数 / Strict failures before insertion, excluded from `trips` |
| `ev_completed` | 最終目標で退出した19列のEV / EVs with 19 fields that exited at the final goal |
| `charged`, `missing_cs_end` | 上記EVのうち給電時間が正の台数、訪問先はあるが終了時刻がない台数 / Of those EVs, counts with positive recorded service and with a station but no service end, respectively |
| `wait_ms`, `service_ms` | `charged` の待ち・給電時間の合計 / Sum of recorded wait and service times over `charged` |

実際にODで退出した台数は `completed + unintended_exit`。集計例は旧版の `exited` 行も `actual_exit` と `final_goal` が異なれば `unintended_exit` に分類する。該当車は `trips` に含め、完了車を対象とする充電集計から除外する。

Total physical OD exits equal `completed + unintended_exit`. The analyzer also classifies older `exited` rows as `unintended_exit` when `actual_exit` differs from `final_goal`. These vehicles count toward `trips` and are excluded from charging statistics for completed trips.

例えば `charged=1`、`wait_ms=0`、`service_ms=20500` なら記録された待ちは0秒、給電は20.5秒。平均待ち秒数は `wait_ms / (1000 × charged)`。分母が0のときは欠測とする。短い実行で `unfinished=1` なら、その車両の最終的な充電の有無は判断できない。

For example, `charged=1`, `wait_ms=0` and `service_ms=20500` give zero wait and 20.5 s of recorded service. Mean wait in seconds is `wait_ms / (1000 × charged)`. Leave it undefined for zero vehicles. If a short run gives `unfinished=1`, that vehicle's eventual charging outcome remains unknown.

## 2. ファイル一覧 / File inventory

既定の保存先はデータディレクトリ直下。1回目は `result/`、反復すると `result2/`、`result3/` と続く。`init.txt` では `DIRECTORY` を含むキーは変更不可。個別のファイルを変更する場合は、絶対パスか実行時の作業ディレクトリからの相対パスを指定する。入出力は別々のパスにし、古いファイルが残らないよう実行ごとに新しい作業場所を使う。

Defaults are relative to the data directory. The first loop uses `result/`, followed by `result2/`, `result3/` and so on. Keys containing `DIRECTORY` cannot be changed in `init.txt`. Override individual file paths with absolute paths or paths relative to the working directory. Keep input and output paths distinct. Use a fresh working directory so files from an earlier run cannot be mistaken for current results.

以下は [GVInitializer.cpp](../../solver/GVInitializer.cpp) の既定値。フラグは `advmates-calc` での初期値を示す。コマンドライン、入力設定、ビルド構成によって出力が変わる。`true` の項目も対応する対象がなければ空または未作成になり得る。

The table gives the defaults for `advmates-calc` before run-specific overrides. Command-line options, input settings and build features can change the outputs. An enabled file can be empty or absent when no applicable objects exist.

| 設定キー / Key | 名前 / Name | 条件・内容 / Condition or content |
| --- | --- | --- |
| `RESULT_OUTPUT_DIRECTORY` | `result/` | 反復別 / Per loop |
| `RESULT_NODE_SHAPE_FILE` | `nodeShape.txt` | 交差点形状 / Intersection geometry |
| `RESULT_LINK_SHAPE_FILE` | `linkShape.txt` | 単路形状 / Section geometry |
| `RESULT_SIGNAL_COUNT_FILE` | `signalCount.txt` | 信号数 / Signal counts |
| `RESULT_RUN_INFO_FILE` | `runInfo.txt` | `FLAG_OUTPUT_RUN_INFO=true` |
| `RESULT_VEHICLE_ATTRIBUTE_FILE` | `vehicleAttribute.txt` | 車両配置時 / On insertion |
| `RESULT_VEHICLE_TRIP_FILE` | `vehicleTrip.txt` | `FLAG_OUTPUT_TRIP_INFO=true` |
| `RESULT_STOP_CAUSES_FILE` | `stopCauses.csv` | `FLAG_OUTPUT_STOP_CAUSES=false` |
| `RESULT_MOTION_DIAGNOSTICS_FILE` | `motionDiagnostics.csv` | `FLAG_OUTPUT_MOTION_DIAGNOSTICS=false` |
| `RESULT_ROUTE_OBSERVATIONS_FILE` | `routeObservations.csv` | `FLAG_OUTPUT_ROUTE_OBSERVATIONS=false` |
| `RESULT_ROUTE_EVENTS_FILE` | `routeEvents.csv` | 同上 / Same flag |
| `RESULT_EV_AUXILIARY_FILE` | `evAuxiliary.csv` | `FLAG_OUTPUT_EV_AUXILIARY=false` |
| `RESULT_CS_INTERVAL_FILE` | `csInterval.csv` | `FLAG_OUTPUT_CS_INTERVAL=false` |
| `RESULT_EV_VISITS_FILE` | `evVisits.csv` | `FLAG_OUTPUT_EV_VISITS=false` |
| `RESULT_EV_LINK_ENERGY_FILE` | `evLinkEnergy.csv` | `FLAG_OUTPUT_EV_LINK_ENERGY=false` |
| `RESULT_EV_EXTERNAL_CS_FILE` | `evExternalCS.csv` | `FLAG_USE_EV_EXTERNAL_CS=false` |
| `RESULT_VEHICLE_COUNT_FILE` | `vehicleCount.txt` | `FLAG_OUTPUT_TIMELINE_S=true` |
| `RESULT_PEDESTRIAN_COUNT_FILE` | `pedestrianCount.txt` | 同上、歩行者対応時 / Same flag with pedestrian support |
| `RESULT_TIMELINE_DIRECTORY` | `timeline/` | 時刻別の詳細 / Detailed snapshots |
| `RESULT_IMG_DIRECTORY` | `img/` | 可視化の画像保存 / Visualization image capture |
| `RESULT_INSTRUMENT_DIRECTORY` | `inst/` | 観測器別 / Per instrument |
| `RESULT_TRAFFIC_COUNTER_D_PREFIX` | `trcd` | `FLAG_OUTPUT_TRAFFIC_COUNTER_D=true` |
| `RESULT_TRAFFIC_COUNTER_S_PREFIX` | `trcs` | `FLAG_OUTPUT_TRAFFIC_COUNTER_S=true` |
| `RESULT_LINK_FLOW_MONITOR_D_PREFIX` | `lnfd` | `FLAG_OUTPUT_LINK_FLOW_MONITOR_D=true` |
| `RESULT_LINK_FLOW_MONITOR_S_PREFIX` | `lnfs` | `FLAG_OUTPUT_LINK_FLOW_MONITOR_S=true` |
| `RESULT_INFLOW_MONITOR_PREFIX` | `iflw` | `FLAG_OUTPUT_INFLOW_MONITOR=true` |
| `RESULT_PEDESTRIAN_INFLOW_MONITOR_PREFIX` | `piflw` | 同上、歩行者対応時 / Same flag with pedestrian support |
| `RESULT_CONVOY_MONITOR_PREFIX` | `cnvy` | `FLAG_OUTPUT_CONVOY_MONITOR=true` |
| `LOG_OUTPUT_DIRECTORY` | `log/` | データ直下 / Under data directory |
| `LOG_FILE_EXTENSION` | `.log` | ロガー別 / Per logger |
| `CACHE_INOUT_DIRECTORY` | `cache/` | データ直下 / Under data directory |
| `CACHE_ROUTING_FILE` | `route.txt` | `FLAG_CACHE_ROUTING_READ=true`, `FLAG_CACHE_ROUTING_WRITE=false` |

**共通規則 / Conventions.** 時刻・所要時間は特記しない限りシミュレーション開始からのミリ秒とミリ秒間隔、距離は m。IDは先頭の0を含む文字列のまま扱う。区切りはカンマで前後の空白を除く。空欄は保持し、列番号は1から数える。`-L` でトリップを有効、`-l` で無効にする。経路観測と補機出力はそれぞれ独立している。

Unless specified, timestamps are simulation milliseconds, durations are in ms and distances are in m. Keep IDs as strings including leading zeros. Split on commas, trim padding and preserve empty fields. Column numbers start at 1. Enable trips with `-L` or disable with `-l`. Route observations and auxiliary output have independent switches.

## 3. トリップとEV / Trips and EVs

### runInfo.txt

1行目は最後に完了したステップ番号、2行目は計算刻み [ms]。既定は毎ステップ更新。進捗を使わない場合は `init.txt` に `FLAG_OUTPUT_RUN_INFO=false` を指定して書込みを省略できる。既存ファイルは無効時には変更しない。時系列出力とモニターの設定は独立している。

The first line gives the last published completed step, the second the step size in ms. Updates occur every step by default. Set `FLAG_OUTPUT_RUN_INFO=false` in `init.txt` to skip progress I/O and leave any existing file unchanged. Timeline and monitor output use separate settings.

`RUN_INFO_INTERVAL_MS=10000` なら、シミュレーション時刻が10秒の倍数に達するか超えたステップで1回更新する。複数の境界を越えても更新は1回。0は毎ステップ、負数・小数・範囲外は設定エラー。正常終了または制御可能な中断時には未記録の最終完了ステップを補う。たとえば刻み100 ms、終了23.1秒なら100・200・231ステップで計3回となる。反復ごとに更新予定を初期化する。再利用先の進捗は初期化時に空にし、初回更新前に新規ファイルは作らない。プロセス強制終了時の最終更新は保証しない。

With `RUN_INFO_INTERVAL_MS=10000`, the first step reaching or passing each multiple of ten simulated seconds publishes once, even across multiple boundaries. Zero means every step. Negative, fractional and out-of-range intervals are configuration errors. A normal exit or controlled interruption publishes the last completed step if still pending. For example, a 100 ms step and a 23.1 s end time publish steps 100, 200 and 231. Each run starts a fresh schedule. A reused progress file is cleared at initialization and a new file appears only at the first update. A forced process kill cannot guarantee the final update.

### vehicleTrip.txt

[VehicleTripWriter.cpp](../../solver/io/VehicleTripWriter.cpp) がヘッダーなしで書き出す。**行ごとに列数を確認**する。待機・充電中を除き、走行時に電欠を確認したEVはそのステップの並列処理後に取り除く。未到着の8列形式で1回記録し、5列目は電欠確認までの経過時間となる。時間切れとの区別には `routeObservations.csv` の `status` を使い、確認時刻は `routeEvents.csv` の `time_ms` で確認する。

[VehicleTripWriter.cpp](../../solver/io/VehicleTripWriter.cpp) writes no header. **Check the width of each row.** When an EV is confirmed depleted while driving, the solver removes it after that step's parallel actions. Waiting and charging EVs are exempt. The incomplete trip is written once with eight fields. Column 5 measures elapsed time up to confirmation. Use `status` in `routeObservations.csv` to distinguish depletion from a time limit and `time_ms` in `routeEvents.csv` for the confirmation time.

| 形式 / Width | 列 / Columns | 順番と意味 / Fields in order |
| --- | --- | --- |
| 8, 19 | 1–2 | 車両ID、車種（例 `8-1`） / Vehicle ID, type (e.g. `8-1`) |
| 8, 19 | 3–5 | 流入時刻、退出時刻（未到着は `******`）、流入から記録までの時間 / Insertion, exit (`******` for incomplete trips), elapsed time to recording |
| 8 | 6–8 | 出発地、最終の経路目標、走行距離 / Origin, last assigned goal, distance |
| 19 | 6–8 | 最終訪問の入庫、給電開始、給電終了の各時刻 / Admission, service start and service end at the last visit |
| 19 | 9–10 | 全CS滞在を除く時間（5−13）、総時間（5と同じ） / Elapsed less all station stays (5−13), total (same as 5) |
| 19 | 11–13 | 全訪問の待ち、給電、構内滞在の各合計 / Total waiting, service and on-site time across all visits |
| 19 | 14–16 | 出発地、最終の経路目標、走行距離 / Origin, last assigned goal, distance |
| 19 | 17–19 | 訪問CSのID（未訪問は空欄）、出力時SOC（0～1）、待ち情報を受信できるか（1/0） / Visited CS ID (blank if none), SOC at recording (0–1), ability to receive wait information (1/0) |

誤退出でも `vehicleTrip.txt` に削除時刻が入り、目標列（8列形式の列7、19列形式の列15）は最終目標のまま。実際の退出先は `routeObservations.csv` の `actual_exit` で確認する。

For an unintended exit, `vehicleTrip.txt` still records the removal time and the final goal in column 7 of an eight-field row or column 15 of a 19-field row. Check `actual_exit` in `routeObservations.csv` for the physical exit.

列17は最後のCS、列18は出力時のSOC、列19は受信能力を示す。未訪問の時刻と滞在時間は0。終点では給電終了から車両消去までの時間も滞在に含むため、列13は列11と12の和より長くなる場合がある。旧版の普通CSの列8が0の場合は集計例で `missing_cs_end` に数える。予測待ち時間の単位は秒、実績はms。

Column 17 identifies the last station, 18 gives SOC at recording and 19 indicates receiver capability. Unvisited trips have zero station times. Destination dwell includes time from service end to removal, so column 13 can exceed the sum of 11 and 12. The analyzer counts older normal-station rows with zero end time in `missing_cs_end`. Predicted waits use seconds, measured waits use ms.

### evLinkEnergy.csv

`FLAG_OUTPUT_EV_LINK_ENERGY=true` で、車種・単路方向・下流の進行方向別に完走時の電力量を出力します。`to_id` が空なら単路、値があれば交差点です。時刻は ms、電力量は Wh、母分散は Wh² です。`closed=0` は計算終了時にまだ開いている窓です。給電を含まず、標本のない組合せは出力しません。<br>
Enable `FLAG_OUTPUT_EV_LINK_ENERGY=true` for energy by vehicle type, directed section and downstream turn. An empty `to_id` denotes a section. A populated value denotes an intersection movement. Times are in ms, energy in Wh, and population variance in Wh². A final open window has `closed=0`. Samples exclude charging. Unobserved combinations have no row.

### evExternalCS.csv

域外行程を有効にしたとき、実際の退出時刻と残量から評価した予測を記録します。予測の充電量は域内での給電に加算しません。時刻は ms、所要時間は s、電力量は J、料金は円です。<br>
With external profiles enabled, evaluate continuations at the actual exit time and battery state. Exclude predicted charging from physical station totals. Timestamps are in ms, durations in s, energy in J and prices in JPY.

```csv
vehicle_id,exit_id,approach_id,actual_exit_ms,actual_exit_soc,actual_exit_j,options_reason,station_id,plan_reason,forecast_arrival_j,forecast_final_j,forecast_charge_j,forecast_distance_m,forecast_travel_s,forecast_wait_s,forecast_service_s,forecast_cost_yen,terminal_target_j,forecast_shortfall_j
```

### csInterval.csv

```csv
end_ms,interval_ms,cs_id,charging,waiting,on_site,battery_power_kw,battery_energy_kwh,estimated_wait_s,report_status,reported_wait_s,observation_ms,delivery_ms
```

`--output-cs-interval` または `FLAG_OUTPUT_CS_INTERVAL=true` で有効にする。正常に完了した刻みごとに、利用車のいない施設も含めて各 CS を1行記録する。長時間実行時の行数は施設数と刻み数の積になる。`runInfo.txt` の更新間隔とは独立している。

Enable with `--output-cs-interval` or `FLAG_OUTPUT_CS_INTERVAL=true`. Each completed step produces one row per station, including idle stations. File size grows with station count and step count. The `runInfo.txt` update cadence is independent.

| 列 / Columns | 日本語 | English |
|---|---|---|
| `end_ms`, `interval_ms`, `cs_id` | 刻み終了時刻と刻み幅 [ms]、施設ID | Step end time and duration [ms], station ID |
| `charging`, `waiting`, `on_site` | 刻み末の接続台数（休止中も含む）、構内で空き口を待つ台数、両者の合計。路上の車両を除く | Occupied ports including paused sessions, EVs waiting for a port and their sum at step end. Excludes vehicles on the road |
| `battery_power_kw`, `battery_energy_kwh` | この刻みで電池が実際に受け入れた電力量 [J] を刻み幅 [ms] で割った平均電力 [kW]、同じ受入量を kWh に換算した値。途中で終了した車両も含む | Mean battery power [kW] equals accepted joules divided by step milliseconds. Energy [kWh] is the same gain divided by 3,600,000. Includes sessions ending in this step |
| `estimated_wait_s` | 急速 CS でこの刻みの車両行動前に算出した予測待ち [s]。普通 CS・予測不能は空欄。0 は即時接続可能 | Fast station wait [s] estimated before vehicle actions in this step. Blank for normal stations and unavailable estimates. Zero means immediate access |
| `report_status`, `reported_wait_s`, `observation_ms`, `delivery_ms` | 情報を受信できる車両向けの配信状態。`delivered` の場合のみ配信値 [s]、その観測・配信時刻 [ms] を記録。遅延配信無効時は急速 CS で `live`、普通 CS では常に `not_applicable` | Feed status for an eligible receiver. Only `delivered` carries a report [s] and its observation and delivery times [ms]. Fast stations use `live` with the delay model off. Normal stations use `not_applicable` |

入庫から充電開始までの実待ち時間は下記 `evVisits.csv` の `wait_ms` で確認する。予測値と比較する場合は充電開始済みの訪問を使い、ms を秒に換算する。

For realized waits from admission until service, use `wait_ms` in `evVisits.csv` below. Compare visits that have started charging and convert milliseconds to seconds.

### evVisits.csv

`init.txt` で `FLAG_OUTPUT_EV_VISITS=true` を指定する。トリップ出力や経路観測が無効でも、車両の退出・計算終了時に訪問ごとに1行書き出す。同じ反復内で車両IDと流入時刻を使ってトリップと照合する。`visit_index` は1始まりで、同じ施設への再訪も区別する。

Set `FLAG_OUTPUT_EV_VISITS=true` in `init.txt`. The solver writes one row per visit at trip removal or shutdown, independently of trip and route output. Within a run, join on vehicle ID and insertion time. The one-based `visit_index` distinguishes repeated visits to the same station.

```csv
vehicle_id,trip_start_ms,visit_index,cs_id,entry_ms,charge_start_ms,charge_end_ms,restart_ms,removal_ms,recorded_ms,state,wait_ms,service_ms,dwell_ms,entry_soc,charge_end_soc,recorded_soc
```

| 状態 / State | 記録した事象 / Events recorded |
| --- | --- |
| `unvisited` | 入庫前のEVの観測行。訪問番号は0で訪問数には含めない / EV observed without a visit. Exclude index 0 from visit counts |
| `waiting`, `charging` | 入庫済みで給電開始前、または給電中 / Admitted and queued, or still charging |
| `charged` | 給電終了後、道路再出発も終点での消去も未観測 / Service ended with no observed restart or destination removal |
| `restarted` | 道路へ再出発（`restart_ms`） / Resumed travel on the road (`restart_ms`) |
| `removed` | 目的地のCSで消去（`removal_ms`） / Removed at the destination station (`removal_ms`) |

未発生のイベント時刻は空欄。待ち・給電・滞在の時間は、打切り時には `recorded_ms` までの観測値。たとえば入庫・給電開始が398300 ms、給電終了が466100 ms、消去が466200 msなら、給電は67800 ms、滞在は67900 msで、道路再出発は空欄となる。

Missing events have blank timestamps. For censored visits, wait, service and dwell cover only the interval observed through `recorded_ms`. Admission and service start at 398300 ms, completion at 466100 ms and removal at 466200 ms give 67800 ms of service and 67900 ms on site. Road restart is blank.

SOCは利用可能容量に対する割合（0～1）。`entry_soc` は入庫ステップの走行消費を反映した給電前の残量、`charge_end_soc` は給電終了時の残量。`recorded_soc` はトリップ終了時または打切り時の値で、同じトリップの各行に共通。互換性のため `vehicleTrip.txt` の第18列も従来どおり記録時の値とする。入庫前または充電中の打切りでは該当しないSOCと時刻は空欄となる。

SOC is a fraction of usable capacity (0–1). `entry_soc` includes driving energy through the admission step, before charging. `charge_end_soc` is the value at delivery completion. `recorded_soc` measures the trip at exit or cutoff and is repeated on each row of that trip. For compatibility, column 18 of `vehicleTrip.txt` retains the value at recording. If a run ends before admission or during charging, snapshots and timestamps for events yet to occur are blank.

`FLAG_SELECT_CS_QUANTITY=true` の場合だけ、希望量のある訪問に次の 8 列を追加します。他の行では空欄です。予測と実到着時の残量に差があれば、同じ目標残量までの希望量を更新します。

With `FLAG_SELECT_CS_QUANTITY=true` the file appends eight columns, blank for visits without a quantity plan. The confirmed request uses actual arrival energy and the planned departure target.

```csv
vehicle_id,trip_start_ms,visit_index,cs_id,entry_ms,charge_start_ms,charge_end_ms,restart_ms,removal_ms,recorded_ms,state,wait_ms,service_ms,dwell_ms,entry_soc,charge_end_soc,recorded_soc,planned_kwh,confirmed_kwh,accepted_kwh,billed_kwh,price_yen_per_kwh,payment_yen,shortfall_kwh,stop_reason
```

| 列 / Column | 内容 / Meaning |
| --- | --- |
| `planned_kwh`, `confirmed_kwh`, `accepted_kwh` | 予測希望量・実到着時希望量・実受入量（電池側） / Planned, confirmed and accepted battery energy |
| `billed_kwh`, `price_yen_per_kwh`, `payment_yen` | 交流側課金量、適用単価、支払額 / Metered AC energy, unit price and payment |
| `shortfall_kwh` | 確定希望量の未受入分 / Undelivered part of the confirmed request |
| `stop_reason` | 目標到達・時間上限・予算・出力停止・継続中 / `target`, `time_limit`, `budget`, `power_unavailable`, `in_progress` |

### routeObservations.csv

```csv
vehicle_id,vehicle_type,start_ms,recorded_ms,requested_origin,requested_waypoints,requested_goal,final_goal,actual_exit,status,search_failures,goal_changes,relaxed_choices,prohibited_entries
```

`start_ms` は道路への流入時刻、`recorded_ms` は記録確定時刻。`requested_*` は初回探索前の要求で、経由地は順に `|` で連結する。`final_goal` は最後の経路目標。`actual_exit` は実際に削除したODノードのIDで、退出しなければ空欄。末尾4列は実走探索の失敗、目標変更、規制を緩めた候補の選択、禁止方向への実進入の回数。

`start_ms` marks insertion and `recorded_ms` marks finalization. The `requested_*` fields preserve the initial itinerary with ordered waypoints separated by `|`. `final_goal` is the last routing target. `actual_exit` identifies the removing OD node and is blank without an exit. The last four fields count failed driving searches, changed goals, relaxed choices and actual prohibited entries.

| `status` | 判定 / Interpretation |
| --- | --- |
| `exited` | 最終目標で退出。変更後の目標への到着も含む / Exit at the final goal, including an explicitly reassigned goal |
| `unintended_exit` | `actual_exit` が空欄でなく `final_goal` と異なる / A nonempty `actual_exit` differs from `final_goal` |
| `unfinished` | 設定終了時刻に残存 / Still present at time limit |
| `interrupted` | 計算中断時などに残存した他車 / Other vehicle present at an early stop |
| `routing_failed` | 経路・充電計画の不成立で走行を打ち切った車両。配置前は `start_ms` が空欄 / Trip stopped by routing or charging plan failure. Blank `start_ms` before insertion |
| `stranded` | 電欠を確認したステップで除去 / Removed in the step that confirmed depletion |

### routeEvents.csv

```csv
vehicle_id,time_ms,event,from,via,to,reason
```

イベントは車両ごとにまとめて出力される。車両間の時系列は `time_ms` で並べ直す。`search_failed`、`routing_stopped`、`goal_changed`、`relaxed_choice`、`prohibited_entry`、`stranded` ごとに `from,via,to` の意味が異なり、対象外は空欄。イベントをトリップと直接結合すると台数を重複計上するため、車両ごとに集約してから結合する。

Events are flushed per vehicle. Sort by `time_ms` for chronology across vehicles. Node fields vary by event and are blank when inapplicable. Aggregate by vehicle before joining to trips to avoid counting one trip repeatedly. See [イベント・理由の対応表 / Event and reason definitions](../../solver/route-observations.md).

候補別の `no_route` は、その施設への経路探索の結果です。終点まで一本道で通過済み施設へ戻れない場合、直行と現経路の残量検査に基づいて、車両の終了理由が `battery_infeasible` になることがあります。

A candidate log can report `no_route` for a station already passed on a final road without a return path. The trip can still end with `battery_infeasible` based on the direct and current route checks.

単一接続の終点への最終単路では、未訪問の急速CSにも同じ区別が適用されます。予定経路からの逸脱後は実際の流出先での判定と不足区間を参照してください。[判定条件](charging-routing.md)を参照してください。

The distinction also applies to unvisited fast stations on the last section to a single-connection destination. After a missed turn, use the diagnosis and deficient section from the actual exit. See [decision criteria](charging-routing.md).

通常モードで[予測電力量の不足だけで走行を打ち切ったEV](charging-routing.md)は、`routing_failed`（`actual_exit` は空欄）とイベント `routing_stopped`（`battery_infeasible`、探索上限で判定未完了の場合は `search_incomplete`）を各1回記録する。`vehicleTrip.txt` は8列で、4列目は `******`、5列目は打ち切りまでの経過時間 [ms]。観測が無効でも、該当車があれば終了時の標準エラーに `WARNING: isolated charging plan failures: N` と台数を表示する。計算が正常終了してもこの台数を確認する。

In normal mode an EV removed [solely for a predicted energy shortfall](charging-routing.md) has one `routing_failed` outcome (blank `actual_exit`) and one `routing_stopped` event (`battery_infeasible`, or `search_incomplete` when the search limit leaves reachability unresolved). Its eight-field trip row has `******` in field 4 and elapsed time to removal [ms] in field 5. Check stderr even on success. If any such trips occurred, the final warning reports `WARNING: isolated charging plan failures: N` even with observations disabled.

経路探索で計算全体が中断した場合は、失敗ステップの通常出力とキャッシュ保存が省略される。終了コードと標準エラーを確認し、途中結果は診断用として扱う。

When routing stops the whole run, the solver skips regular output for the failed step and skips saving the routing cache. Check the process exit code and stderr. Treat partial results as diagnostics.

### evAuxiliary.csv

```csv
vehicle_id,vehicle_type,recorded_ms,mode,base_J,hvac_J,total_J,stopped_base_J,stopped_hvac_J
```

EVの削除時または計算終了時に、道路上の補機需要を累積値で出力する。`split` は基礎負荷と空調を分離する。`combined` は合算値を `base_J` に入れ、`hvac_J` を0とする。`total_J = base_J + hvac_J` で、末尾2列の停止中の分は内数。Wh に直すには3,600で割る。回生や電池上下限の適用前であり、SOC差や充電器の受電量とは直接一致しない。

Cumulative road auxiliary demand is recorded per EV on removal or shutdown. `split` separates baseline and HVAC. `combined` puts the full demand in `base_J` with `hvac_J=0`. The last two fields are stopped subsets of the total. Divide joules by 3,600 for Wh. Demand precedes regeneration offsets and battery limits. Battery energy change and charger input require separate accounting. See [補機 / Auxiliaries](../ev-auxiliary.md), [電池 / Battery](../ev-battery.md) and [給電 / Charging](../ev-charging.md).

## 4. 初期形状・実行情報 / Geometry and run state

| ファイル / File | 行の順序 / Line order |
| --- | --- |
| `nodeShape.txt` | 交差点数。ID順に、ID、中心 `x,y,z`、頂点数、各頂点の `x,y,z` を1行ずつ / Intersection count. For each in ID order, one line each for ID, center `x,y,z`, vertex count and each vertex `x,y,z` |
| `linkShape.txt` | 単路数。ID順に、ID、右・左の車線数 `numIn(1),numIn(0)`、上り方向の始点・終点ID、同順の信号有無（1/0）。続けて中心線、右境界、左境界の順に点数（現在2）と各点の `x,y,z` / Section count. Per ID, separate lines for ID, right/left lane counts, up-direction start/end IDs and their signal flags. Center, right and left polylines each have a count (currently 2) then one `x,y,z` per point |
| `signalCount.txt` | 信号付き交差点数、これらの接続方向数の総和の2行 / Two lines giving signalized intersections and total approaches at them |
| `runInfo.txt` | 毎回上書きする2行。ステップ番号、1ステップの ms / Replaced on update. Step number then ms per step |
| `vehicleAttribute.txt` | 配置時に `vehicle_id,type,length,width,height`（寸法 m）。トリップ出力に依存しない / One row per insertion with dimensions in m, independent of trip output |

## 5. 時系列 / Time series

`-s` で詳細と台数の時系列をまとめて無効にできる。詳細は `timeline/{vehicle,signal,pedestrian}/AAA/BBB/CCCC.txt` に出力する。`AAABBBCCCC` は時刻をミリ秒で10桁にゼロ埋めしたもの。例えば 20,500 ms は `000/002/0500.txt`。`USE_ZLIB` では末尾に `.gz` が付く。コメントは既定で無効（`FLAG_OUTPUT_COMMENT_IN_FILE=false`）。有効にすると詳細ファイルの先頭に `#Time=` と時刻が付く。

`-s` disables both snapshots and counts. Each snapshot path splits the 10-digit, zero-padded simulation time in ms into 3, 3 and 4 digits. With `USE_ZLIB` the suffix is `.txt.gz`. Enabling the comment flag adds a first line starting with `#Time=` followed by the timestamp.

- **`vehicleCount.txt`** — `time,all,eligible`。管理中の車両数と、走行距離が `NO_OUTPUT_LENGTH_FROM_ORIGIN_NODE`（既定5 m）以上の台数。詳細を切っても計算する。 / All managed vehicles and those at or beyond the distance threshold (default 5 m), counted even with snapshots off.
- **`pedestrianCount.txt`** — `time,count`。歩行者対応ビルドのみ。 / Time and pedestrian count with pedestrian support.

### vehicle — `FLAG_OUTPUT_TIMELINE_VEHICLE_D=true`

```text
vehicle_id,type,x,y,z,theta,phi,speed,acceleration,intersection_id,section_id
```

`eligible` の車両のみ。位置は m、`theta` は +y を基準とする方向角（平面では反時計回りが正、0～360°未満）、`phi` は上りを正とする仰角（度）。速度は m/s、加速度は m/s²。該当しない交差点・単路は `NULL`。

Only eligible vehicles are included. Coordinates are in m. `theta` is the angle from +y in degrees (counterclockwise positive on level ground, in [0,360)). `phi` is elevation in degrees, positive uphill. Speed is in m/s and acceleration in m/s². Unavailable intersection or section IDs are `NULL`.

| `ADDITIONAL_VEHICLE_DATA_LEVEL` | 列数 / Width | 追加項目 / Suffix |
| --- | --- | --- |
| 0（既定 / default） | 11 | なし / None |
| 1 | 12 | 方向指示器（0なし、2右、8左） / Blinker (0 off, 2 right, 8 left) |
| ≥2 | 13 + N | 上記の後に仮想先行車数 N、その後に `type/annotation/distance` をN列（距離 m） / After the blinker, leader count N and N fields of this form (distance in m) |

### signal — `FLAG_OUTPUT_TIMELINE_SIGNAL_D=true`

`dstIDsrcID,aspect`。交差点2から1への信号は `000001000002`。現示は青または赤・黄点滅32、黄16、赤8、左矢印4、直進矢印2、右矢印1の和。歩行者・路面電車用は含まない。

The ID concatenates destination then source. The example identifies the signal from 2 toward 1. The decimal aspect mask sums green or blinking red/yellow (32), yellow (16), red (8), left (4), straight (2) and right (1). It omits pedestrian and tram aspects.

### pedestrian — `FLAG_OUTPUT_TIMELINE_PEDESTRIAN_D=true`

`pedestrian_id,x,y,z,speed,vx,vy,vz,intersection_id,zebra_id,crossing_direction`。歩行者対応時のみ。位置 m、速さと速度成分 m/s。 / Pedestrian builds only. Position in m, speed and velocity components in m/s.

`img/` は可視化時の画像用。`.ppm` の6桁の番号はフレーム番号。 / Visualization captures use a six-digit frame number and `.ppm`, independent of timeline timestamps.

## 6. 観測器 / Instruments

[Data4](../../examples/Data4/) と [Data5](../../examples/Data5/) に車両用4種類の設置例がある。ファイル名は `inst/` の下に「接頭辞 + 観測器ID + `.txt`」。`#` で始まる設置情報や列名は読み飛ばす。観測器が登録されると、出力を無効にしてもヘッダーだけのファイルができることがある。`-m` は感知器・リンク・流入・車列のデータ行を一括で無効化する。リンク出力を計算途中で再開しても、停止中の通過記録や過去の集計時刻の行を遡って出力しない。

Data4 and Data5 show all four vehicle instrument types. Each file under `inst/` uses the prefix, instrument ID and `.txt`. Skip metadata and column comments starting with `#`. Registered instruments can produce header-only files when disabled. `-m` suppresses data rows for counters, links, inflow and convoys. Re-enabling link output partway through a run does not replay passages or publication times from the disabled period.

### 交通量 / Traffic counters

`trcd` は通過ごとに次の7列を出力する。**この速度は m/ms**。m/s には1,000倍、km/h には3,600倍する。`destination` は観測時点の目標。

`trcd` writes seven fields per passage. **Speed here is in m/ms.** Multiply by 1,000 for m/s or 3,600 for km/h. The destination is the routing goal at observation time.

```text
time,lane,vehicle_id,vehicle_type,origin,destination,speed
```

`trcs` は観測成分数を N として 8 + 2N 列。先頭の `#` 行に成分番号と車線の対応がある。

`trcs` has 8 + 2N fields for N components. Read the commented component-to-lane mapping first.

```text
begin_time,end_time,total(conv),total(simple),total_p,total_t,volume_p,volume_t,volume0p,volume0t,...
```

- `T` は `TRUCK` と `BUS`、`P` はその他。3～6列は累積の `P + 1.7T`、`P + T`、`P`、`T`。 / T includes trucks and buses, P all other categories. Fields 3–6 are cumulative equivalents, vehicles, P and T.
- 7～8列は区間内の P、T。以後は成分番号順の区間内 P、T。単位は台。 / Fields 7–8 count P and T within this interval, followed by interval P and T for each component in index order.
- 時刻が設定間隔（ms）の倍数に一致したステップで、そのステップの通過分を含めて出力し区間をリセットする。終了時の端数区間は残らない。 / The step exactly on an interval boundary in ms contributes to that interval before reset. No partial final interval is emitted.

### 単路 / Link flow

```text
lnfd  time,lane,vehicle_id,vehicle_type,origin,destination,link_travel_time,num_of_stops,stop_duration
lnfs  time,volume,density,space_mean_speed
```

- `lnfs` の交通量は観測時間内の総走行距離を単路長と観測時間で割った値です。車両は発生時に車体中心が単路内にあり、その初期配置分は走行距離に含めません。このため交通量の時間積分は `lnfd` の通過台数と異なる場合があります。
- The flow in `lnfs` is total distance traveled divided by section length and observation duration. A vehicle starts with its center already inside the section. This placement distance is excluded, so integrated flow can differ from the passage count in `lnfd`.
- `lnfd` は通過時の記録で、末尾は単路旅行時間 ms、停止回数、累積停止時間 ms。速度 0.1 m/s 未満で停止時間を加算し、停止が1秒に達した時に回数を加算する。発生直後の距離しきい値未満は除外。 / Passage records end in travel time (ms), stop count and accumulated pause time (ms). After the origin distance threshold, speeds below 0.1 m/s accumulate pause time. Count a stop once the pause reaches one second.
- `lnfs` は更新時の交通量（台/h）、密度（台/km）、空間平均速度（km/h）。在車時間の合計が0なら速度は自由流速度。無信号交差点では `INTERVAL_RENEW_LINK_FLOW`（既定120秒）、信号ありではサイクルの先頭で更新する。制限速度の変更時にも更新する。同一ステップの更新は交差点ごとに一度だけ集計する。 / Link updates report flow (veh/h), density (veh/km) and space mean speed (km/h). Zero total vehicle time gives free-flow speed. Unsignalized nodes update at the configured interval (default 120 s). Signals update at cycle start. Speed limit changes can trigger updates too. Multiple triggers at a junction in one step close a single observation window.

#### 出口車線別の流出・滞留・退出順 / Discharge, retention and exit order by exit lane

[analyze_lanes.py](analyze_lanes.py) は計算終了後に `lnfd` を読み、通過済みの車を単路の出口車線別に集計する。設定例は Data1 の 1→0 で、0→2 と 0→3 だけに流出する需要を使う。`linkFlowMonitor.txt` に `1,1,0`、`2,0,2`、`3,0,3` を各1行で記入し、詳細出力を有効にして全車退出まで実行する。出力先が `result/` の場合、リポジトリのルートで以下を実行すると標準出力にCSVを得る。

Run [analyze_lanes.py](analyze_lanes.py) after the simulation to group completed `lnfd` traversals by exit lane. For the Data1 approach 1→0 with traffic continuing only to 2 and 3, put `1,1,0`, `2,0,2` and `3,0,3` on separate lines in `linkFlowMonitor.txt`. Enable detailed monitors through final exit. From the repository root, with results under `result/`, these commands write CSV to stdout.

```sh
python3 -B doc/manual/analyze_lanes.py result/inst/lnfd000001.txt --window-ms 60000 --outgoing result/inst/lnfd000002.txt result/inst/lnfd000003.txt
python3 -B doc/manual/analyze_lanes.py result/inst/lnfd000001.txt --details --outgoing result/inst/lnfd000002.txt result/inst/lnfd000003.txt
```

- `from_id,via_id` は観測方向。流入時刻は流出時刻から単路旅行時間を引く。`--outgoing` を使う場合、同じ計算の全流出方向を指定する。同じ車の単路流出以降、次の同一単路への再流入前で、最初に入った流出先単路の終点が `to_id` になる。該当がない場合や同時に複数の候補がある場合はエラー。記録欠損があると後の通過に誤対応し得る。途中終了、充電への入庫、終点など次の単路を保証できない場合は `--outgoing` を省き、出口車線だけで比較する（`to_id` は空欄）。
- `from_id,via_id` give the monitored direction. Entry time is exit time minus section travel time. For `--outgoing`, supply every outgoing direction from the same run. The first subsequent outgoing entry by the same vehicle, before any repeat visit to the approach, identifies the next section's endpoint `to_id`. Missing matches and simultaneous alternatives are errors. Gaps in coverage can misidentify a later visit. Omit `--outgoing` for interrupted runs, station admissions or terminal approaches without a guaranteed next section. This groups by exit lane alone and leaves `to_id` empty.
- 窓は `[start_ms,end_ms)`。既定は時刻0から最後の退出時刻の1 ms後まで、幅60,000 ms。`--start-ms` と `--end-ms` で指定できる。`at_start + entered − discharged = at_end`。`retained` は窓の始めから終わりまで残った通過数。全て実際の出口車線で事後分類する。途中の車線や停止列の観測には下記の `queue` を使う。未退出車は集計に入らない。
- Windows are `[start_ms,end_ms)`, defaulting to 60,000 ms from zero through the last exit, ending 1 ms after it. Override with `--start-ms` and `--end-ms`. The balance is `at_start + entered − discharged = at_end`. `retained` counts traversals present throughout the window. Grouping uses the eventual exit lane. Use `queue` below for observed queues. Unfinished traversals are absent.
- `--details` の `earlier_exiting_later` は同じ比較群で自車より早く入り、遅く出た通過数。同時流入・同時流出は除外し、再訪は別に扱う。流出時刻が窓内の各通過について全期間の相手と比較し、合計を `inverted_pairs`、最大値を `max_inversions` とする。実際の追越し回数や危険な割り込みの判定には使えない。
- In `--details`, `earlier_exiting_later` counts strictly earlier entrants that exit strictly later in the same group. Ties are excluded and repeat visits are separate. Each exit is compared against the full run. For exits in each window, `inverted_pairs` and `max_inversions` report the sum and maximum. These counts alone cannot identify overtaking or unsafe merges.

### 流入・車列 / Inflow and convoys

```text
iflw   inflow_time,time_headway,generation_time,generation_time_interval,lane,vehicle_id,vehicle_type,origin,destination
piflw  inflow_time,time_headway,generation_time,generation_time_interval,pedestrian_id
cnvy   time,lane0,distance0,lane1,distance1,...
```

- `iflw` の先頭4列は流入時刻、流入間隔、生成時刻、生成間隔（ms）。先行車がいない初回は時刻0との差。生成から道路への配置までの遅れは1列目−3列目で求める。`piflw` は歩行者向けの対応形式。 / The first four vehicle fields give insertion, headway, generation and generation interval (ms). The first intervals use zero as the preceding time. Field 1 minus field 3 measures delay before insertion. The pedestrian file uses the corresponding fields.
- `cnvy` は時刻の後に車線IDと最後尾停止車から下流交差点までの距離（m）を車線ごとに繰り返す。速度 0.001 m/s 未満を停止とみなし、該当なしなら0。`INTERVAL_CONVOY_MONITOR` は秒（既定30、整数部を使用）。 / Convoys have 1 + 2N fields for N lanes. Each pair gives lane ID and distance in m from the rearmost stopped vehicle to the downstream intersection. Speeds below 0.001 m/s qualify. Zero denotes no such vehicle. The interval uses whole seconds (default 30).

#### 車線別の停止列 / Lane queues

`FLAG_OUTPUT_LANE_QUEUES=false` が既定。`init.txt` で `FLAG_OUTPUT_LANE_QUEUES=true` とし、`convoyMonitor.txt` に `2,2,0` を指定すると、2→0 の各レーンを `result/inst/queue000002.csv` に記録する。既存の `cnvy` 出力とは独立。走行判断前の観測値を直前の1刻み分として加算し、下流交差点の方向別リンク観測窓で分割する。最後の未完了窓だけ `closed=0`。

Set `FLAG_OUTPUT_LANE_QUEUES=true` in `init.txt` and add `2,2,0` to `convoyMonitor.txt` to record each lane from 2 to 0 in `result/inst/queue000002.csv` independently of `cnvy`. Each pre-action sample represents the tick ending at that timestamp. Reporting follows the downstream junction's directional link windows. Only a final partial window has `closed=0`.

```
start_ms,end_ms,closed,from,to,lane,count,head_m,tail_m,length_m,max_count,max_length_m,queued_ms,blocked_ms,valid,excluded_steps,excluded_ms,boundary_excluded_ms
```

- 停止判定は速度0.1 m/s以下が連続1秒以上。車間5 m以内で連なる最長の停止列を採用し、同長なら下流側を選ぶ。車線変更中・横ずれ中の車、構内待機・充電中のEVを除く。窓末の台数、レーン始点からの先頭車前端・最後尾後端、両者の差を記録する。長さ4 mの3台と車間2 mが2つなら16 m。解消後は0。
- A stop requires consecutive samples at or below 0.1 m/s for at least 1 s. Use the longest stopped group with bumper gaps up to 5 m, preferring the downstream group on ties. Exclude lateral moves, lateral offsets and EVs waiting or charging on site. The final sample gives count, front and rear bumper coordinates from lane start and their difference. Three 4 m vehicles with two 2 m gaps span 16 m. Cleared queues report zero.
- `max_count`, `max_length_m` は窓内の最大値。`queued_ms` は停止列があった時間で、判定成立前には遡らない。`blocked_ms` は最後尾後端が直上流の交差点内に残るか、同じ流出先に向かう交差点内の停止車まで車間5 m以内で列が続く時間。発地待ちは含まない。局所的な閉塞指標であり、交差点全体の通行不能やCS利用が原因だとは断定できない。
- Maxima cover each window. `queued_ms` sums ticks with a queue from the first qualifying sample. `blocked_ms` measures a stopped tail protruding into the immediately upstream junction or a continuous queue within 5 m of a stopped vehicle there heading into this lane. Origin waiting is excluded. This local indicator establishes neither complete gridlock nor attribution to charging.
- 縦方向の車間が−0.10 m未満、またはレーンに収まる車体の合計長がレーン長を超える刻みは除外する。`valid` は窓末の有効性。除外刻み数・時間と、そのうち境界を含む重なりの時間を分けて示す。
- Exclude samples with longitudinal gaps below −0.10 m or total body length of wholly contained vehicles exceeding lane length. `valid` marks the final sample. Report excluded ticks, their duration and the subset involving overlaps at a boundary.

### 路上停止の主理由 / Primary cause of a road stop

`FLAG_OUTPUT_STOP_CAUSES=true` で観測器や走行診断とは独立に記録する。実際の走行速度が0.1 m/s以下で1秒以上続くと、最初の刻みから停止として扱う。車列の長さとは別に、交差点内も含め車両ごとに1回だけ数える。構内の待機・充電は含めない。

Enable the flag independently of monitors and motion traces. Apply the lane queue speed and dwell thresholds (at most 0.1 m/s for at least 1 s) to the applied speed of each driving tick. Count the complete stop from its first tick, including junction stops. Exclude on-site waiting and charging. A stop need not form a queue.

- `vehicle_id,road_id,lane_id,start_ms,end_ms,duration_ms,cause` の順。移動前の道路・車線と主理由が変わるたびに分割する。半開区間 `[start_ms,end_ms)` を使い、終了時には認定済みの停止を出力する。/ Split on changes of starting road, lane or primary cause. Intervals are half-open and qualified stops still active at shutdown are flushed.
- 入庫拒否で静止した刻み（`admission`）、実際に作動した移動制限、通常の加速度を決めた要因の順で一つを選ぶ。信号は `signal`、前車と車線変更先の前車は `following`、交錯などは `other`、判断材料のない刻みは `unknown`。/ A stationary refusal takes precedence, then an applied travel cap, then the winning acceleration constraint. Map signals to `signal`, physical or adjacent leaders to `following`, other identified constraints to `other` and insufficient evidence to `unknown`.
- 満車だけでは入庫待ちとしない。現行の即時転換では通常 `admission` は0秒。拒否・転換は経路イベント、構内滞在は訪問記録で照合する。施策による増分は対照条件と比較する。/ A full target alone contributes no admission time. Immediate diversion normally yields zero. Check refusals and diversions in route events and on-site stays in visits. Use a control run to estimate incremental policy delay.

## 7. 診断と再実行 / Diagnostics and reruns

### 急減速の要因 / Diagnosing hard braking

`FLAG_OUTPUT_MOTION_DIAGNOSTICS=true` で移動余地または車線境界で速度を制限した刻みと、車両の最大減速度を 0.000001 m/s² 超の差で超過した刻みを全車について記録する。`MOTION_TRACE_VEHICLE=000001` で指定車の走行全刻みを追加する。`-` は追加なし、`all` は全車で出力量が大きい。構内待機と充電は含まない。

Enable the flag to record travel or lane boundary limits and braking beyond the vehicle limit by more than 0.000001 m/s². Use the exact padded ID for extra driving ticks, `-` for events alone or `all` for large full traces. On-site waiting and charging are excluded.

- `time_ms` は刻みの終了時刻。道路、車線、局所方向 `turn`（右2・直4・左8）、車両中心の位置、直近の下流交差点、車頭余地、主・補助現示は移動前。交差点内では下流・現示欄は空。/ Time marks the end of the tick. Road, lane, local turn (right 2, through 4, left 8), center position, downstream node, front room and signal codes describe the starting lane. Node and signals are blank within a junction.
- `decision` は通常判断、`requested_mps2` は車両限界適用後の指令。`actual_mps2` は速度差を刻み秒数で割り、下限を設けない。/ Decision identifies the ordinary constraint. Requested acceleration includes vehicle limits. Actual acceleration is the uncapped speed change per second.
- `bound` は最小の移動余地を与えた制約（同値は先着）。`bound_source` はその車両または信号交差点。実際の制限は `clearance_limited` と `boundary_limited` で確認する。/ The tightest bound and its vehicle or signal source can be present without intervening. First bound wins ties. Check the two limit flags for actual intervention.

`python3 doc/manual/motion_events.py result/motionDiagnostics.csv > events.csv` で車両ごとに連続した `excess=1` を1件とし、最大減速度とその時点の状況を出力する。開始・終了は最初と最後の標本時刻。/ The command groups consecutive excess ticks per vehicle even through phase changes. First and last are sample times. Other fields describe the earliest peak.

### 実行ログ / Run logs

`log/` と `cache/` は反復番号を持たない。`ENABLE_LOGGER` でロガーを使う場合、`log/<name>.log` の形式は `At time: <ms>| <key>, <message>`。実行時の標準出力・標準エラーも別途保存すると、途中終了や入力エラーを追跡できる。

Logs and the cache share paths across loops. With logging support, each named logger records simulation time, key and message in the format above. Capture stdout and stderr separately for input errors and early termination.

`cache/route.txt` は次回の探索で再利用する静的経路。読み込みは既定で有効、書き込みは既定で無効。書き込む場合は終了時に上書きする。比較実験では同じ初期ファイルを使うか、読み書きを両方無効にする。

`cache/route.txt` stores reusable static routes. Reading defaults to on and writing to off. Saving replaces the file at shutdown. For comparisons, start with identical cache contents or disable both reading and writing.

1. [ヘッダー / Header](../../solver/RouteCacheFormat.cpp) — `<router>|movements:1|network:1:<hex>` に急速CSごとの `|cs:<id>:<passable>:<m>:<s>` が続く。ヘッダーが合わないキャッシュは読み飛ばす。 / Each fast station adds ID, passage permission, metres and seconds. A mismatched header prevents import.
2. データ行は回数、車種、階層型のみ優先ランク、経路重み7値、直前・始点・終点の各ID、経路の交差点ID列。CS選択専用の `CS_WAIT_TIME` は含まない。 / Rows hold count, vehicle type, preferred rank for the hierarchical router only, seven weights, preceding/start/goal IDs and the path's node IDs. The station-only `CS_WAIT_TIME` weight is omitted.
