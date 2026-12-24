# 経路観測 / Route observations

`init.txt` で次の設定を有効にすると、通常車とEVの要求、経路変更、実走結果を別のCSVに記録する。既定は無効。従来の `vehicleTrip.txt` とその出力指定 `-L` / `-l` はそのまま利用できる。走行や規制の適用方法は変更しない。

Enable the following setting in `init.txt` to record requests, routing changes and observed outcomes for regular vehicles and EVs. It defaults to off. The existing `vehicleTrip.txt` and its `-L` / `-l` options work independently. Recording does not change driving or enforcement.

```ini
FLAG_OUTPUT_ROUTE_OBSERVATIONS=true
```

各実行の `result/`、`result2/` などの中で `vehicle_id` を使って突合する。IDは先頭の0を含む文字列、時刻はシミュレーション開始からのミリ秒。車両ごとに退出・削除時、または終了処理時にまとめて書き込む。道路に出る前の発生待ち車両は含まない。強制終了時の出力は保証しない。

Join by `vehicle_id` within each run's directory (`result/`, `result2/`, etc.). Preserve leading zeros in IDs. Times are milliseconds from simulation start. Records are written per vehicle on removal or orderly shutdown. Vehicles still queued for insertion are excluded. Abrupt termination can lose buffered data.

## routeObservations.csv

道路上に発生した車両につき1行。最後に設定された目標への探索が成功したとは限らない。例えば、元の要求先2、変更後の目標1、実際の退出先2は別々の列に残る。

One row per vehicle placed on the road. The last assigned goal may never have been routed successfully. A request for 2, a replacement goal of 1 and an actual exit at 2 occupy three distinct columns.

| 列 / Columns | 意味 / Meaning |
| --- | --- |
| `vehicle_id`, `vehicle_type` | 車両IDと車種 / Vehicle ID and type |
| `start_ms`, `recorded_ms` | 道路への発生時刻と記録確定時刻 / Road insertion and observation finalization |
| `requested_origin`, `requested_waypoints`, `requested_goal` | 初回探索前のODと経由地。経由地は順に `\|` で連結 / Resolved initial OD and ordered waypoints, separated by a pipe |
| `final_goal` | 最後の経路目標 / Last assigned routing goal |
| `actual_exit` | 車両を削除したODノード。未退出は空欄 / Removing OD node, blank if no exit was observed |
| `status` | `exited` 退出、`unfinished` 設定時刻に残存、`interrupted` 設定時刻前に終了処理、`stranded` 電欠 / Exited, active at the time limit, early orderly shutdown, or battery depletion |
| `search_failures`, `goal_changes` | 実走用の探索失敗回数と目標変更回数 / Failed driving searches and actual goal changes |
| `relaxed_choices`, `prohibited_entries` | 規制を外した候補の選択回数と禁止方向への実進入回数 / Relaxed choices and actual prohibited entries |

## routeEvents.csv

車両内では発生順。車両間で時系列に並べるには `time_ms` を使う。下表の空欄は適用外。充電候補の試算と充電施設の経由地への追加は、実走用の探索失敗や目標変更に数えない。

Events are ordered within each vehicle. Use `time_ms` for cross-vehicle chronology. Blank fields are inapplicable. Charging candidate evaluations and inserted charging stops do not count as failed driving searches or replacements of the trip goal.

| `event` | `from` | `via` | `to` | `reason` |
| --- | --- | --- | --- | --- |
| `search_failed` | 探索起点 / Search origin | | 試行時の目標 / Attempted goal | `no_route` |
| `goal_changed` | 旧目標 / Previous goal | | 新目標 / Replacement goal | `no_route` |
| `relaxed_choice` | 進入元 / Approach | 交差点 / Junction | 選択先 / Candidate | `no_legal_candidate` |
| `prohibited_entry` | 進入元、初期配置時は空欄 / Approach, blank on initial placement | 流出元 / Junction | 実際の行先 / Actual next node | `turn`, `section`, `turn+section` |
| `stranded` | | | | `battery_depleted` |

同じ交差点への進入中に同じ緩和候補を連続して選んでも1回とする。実進入は、実際の方向と車種に対して転向と流出単路の規制を調べ、両方禁止でも1回とする。探索確率は通行規制に含めない。違反車両数は `prohibited_entries > 0` の車両行を数える。警告行数や候補の選択回数とは異なる。

Consecutive selections of the same relaxed candidate on one approach count once. Each actual entry is checked against turn and outgoing section restrictions for that vehicle type. A movement prohibited by both counts once. Routing probabilities are excluded. Count vehicle rows with `prohibited_entries > 0` to measure affected vehicles. Warning lines and candidate choices measure different things.
