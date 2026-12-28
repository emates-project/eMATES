# 経路観測 / Route observations

`init.txt` で次の設定を有効にすると、通常車とEVの要求、経路変更、実走結果を別のCSVに記録する。既定は無効。従来の `vehicleTrip.txt` とその出力指定 `-L` / `-l` はそのまま利用できる。走行や規制の適用方法は変更しない。

Enable the following setting in `init.txt` to record requests, routing changes and observed outcomes for regular vehicles and EVs. It defaults to off. The existing `vehicleTrip.txt` and its `-L` / `-l` options work independently. Recording does not change driving or enforcement.

```ini
FLAG_OUTPUT_ROUTE_OBSERVATIONS=true
```

各実行の `result/`、`result2/` などの中で `vehicle_id` を使って突合する。IDは先頭の0を含む文字列、時刻はシミュレーション開始からのミリ秒。車両ごとに退出・削除時、または終了処理時にまとめて書き込む。道路に出る前の発生待ち車両は含まない。強制終了時の出力は保証しない。

Join by `vehicle_id` within each run's directory (`result/`, `result2/`, etc.). Preserve leading zeros in IDs. Times are milliseconds from simulation start. Records are written per vehicle on removal or orderly shutdown. Vehicles still queued for insertion are excluded. Abrupt termination can lose buffered data.

## 厳格モード / Strict routing

`init.txt` の `FLAG_STRICT_ROUTING` は既定で `false`。実走用の探索に失敗すると目的地を変更でき、局所経路に合法な候補がなければ規制を外して継続できる。変更後の目標での退出も `exited` となる。当初の目的地への到着を数えるには、そのうち `actual_exit == requested_goal` の車両を抽出する。

`FLAG_STRICT_ROUTING` defaults to `false` in `init.txt`. The solver may replace the goal after a driving search fails or relax restrictions when local routing has no legal candidate. Arrival at a replacement goal also counts as `exited`. To count arrivals at the original destination, select the `exited` rows where `actual_exit == requested_goal`.

```ini
FLAG_STRICT_ROUTING=true
```

有効にすると、実走用の初回探索または再探索に失敗した時点で、目的地を変更せず**計算全体を中断**する。キャッシュの途中の転向と単路も検査する。局所経路では規制を守る候補だけを使い、候補がない場合や実際の流出方向が禁止の場合は進入前に中断する。充電候補の費用試算は中断の対象外。並列処理中の失敗は同期後に反映し、失敗したステップの通常出力と終了時の経路キャッシュ保存を行わない。途中までの出力は診断用に扱う。

When enabled, a failed initial driving search or reroute **stops the entire run** with the goal unchanged. Cached paths are checked for intermediate turn and section restrictions. Local routing uses only legal candidates. If none remain or the actual exit is forbidden, the vehicle stops before entry. Charging cost estimates do not trigger this policy. Parallel workers synchronize before the run stops. The failed step skips normal monitoring and output, and shutdown skips writing the route cache. Treat partial results as diagnostics.

観測の有無にかかわらず、`advmates-calc` は失敗した回を標準エラーに記録し、非ゼロで終了して後続の反復を実行しない。厳格モードの設定によらず、車線の接続不整合や現在時刻以下の終了時刻によって `Simulator::run()` が失敗した場合も同じ扱いになる。

With or without observation, `advmates-calc` reports the failed loop on stderr, returns a nonzero status and skips subsequent loops. This also applies in either mode when `Simulator::run()` rejects inconsistent lane connections or a target time at or before the current time.

## routeObservations.csv

道路上に発生した車両につき1行。厳格モードで配置前に探索を中断した車両も1行記録し、`start_ms` と `actual_exit` を空欄にする。この車両は `vehicleTrip.txt` には出力しない。走行中に中断した車両は同ファイルで未完了となる。

One row per vehicle placed on the road. A strict routing failure before insertion also produces a row, with blank `start_ms` and `actual_exit`, and no entry in `vehicleTrip.txt`. A trip interrupted on the road appears as unfinished in that file.

| 列 / Columns | 意味 / Meaning |
| --- | --- |
| `vehicle_id`, `vehicle_type` | 車両IDと車種 / Vehicle ID and type |
| `start_ms`, `recorded_ms` | 道路への発生時刻と記録確定時刻 / Road insertion and observation finalization |
| `requested_origin`, `requested_waypoints`, `requested_goal` | 初回探索前のODと経由地。経由地は順に `\|` で連結 / Resolved initial OD and ordered waypoints, separated by a pipe |
| `final_goal` | 最後の経路目標 / Last assigned routing goal |
| `actual_exit` | 車両を削除したODノード。未退出は空欄 / Removing OD node, blank if no exit was observed |
| `status` | `exited` 最終目標で退出、`unintended_exit` 最終目標以外で退出、`unfinished` 設定時刻に残存、`interrupted` 計算中断時の他の走行車、`stranded` 実電欠、`routing_failed` 経路・充電計画の不成立による走行打ち切り / Exit at the final goal, exit elsewhere, active at the time limit, interrupted by shutdown, physical depletion, or trip stopped by routing or charging plan failure |
| `search_failures`, `goal_changes` | 実走用の探索失敗回数と目標変更回数 / Failed driving searches and actual goal changes |
| `relaxed_choices`, `prohibited_entries` | 規制を外した候補の選択回数と禁止方向への実進入回数 / Relaxed choices and actual prohibited entries |

例えば要求終点2を3へ変更して3で退出すれば `exited`、目標が2のまま3で退出すれば `unintended_exit`。どちらもトリップ出力を有効にすると `vehicleTrip.txt` に削除時刻と最終目標が残る。旧版で両方が `exited` と記録された場合も、[集計例](../doc/manual/analyze_trips.py)は空欄でない `actual_exit` と `final_goal` を比較して誤退出を分ける。

If the goal changes from 2 to 3 and the vehicle exits at 3, the status is `exited`. If the goal stays at 2 and the vehicle exits at 3, the status is `unintended_exit`. With trip output enabled, both cases produce a `vehicleTrip.txt` row with the removal time and final goal. For older files that label both cases `exited`, the [analyzer](../doc/manual/analyze_trips.py) compares each nonempty `actual_exit` with `final_goal` to identify unintended exits.

交差点の進路を選ぶ前に、経路が指定外の終端へ続くと分かった場合は、現在の目標と未通過の経由地を保って再探索する。許可された充電立寄りや急速CSの通過は対象外。すでに流出方向が確定しているときは、車両を別の車線へ移さず、実際の退出先と到着の成否を記録する。

Before choosing a junction connector, the vehicle retries a stale path to an unintended terminal with the same goal and remaining waypoints. An authorized charging stop or passage through a fast station is allowed. Once the exit direction is committed, the vehicle stays on its physical path and the observation records both the exit and whether the final goal was reached.

## routeEvents.csv

車両内では発生順。車両間で時系列に並べるには `time_ms` を使う。下表の空欄は適用外。充電候補の試算と充電施設の経由地への追加は、実走用の探索失敗や目標変更に数えない。

Events are ordered within each vehicle. Use `time_ms` for cross-vehicle chronology. Blank fields are inapplicable. Charging candidate evaluations and inserted charging stops do not count as failed driving searches or replacements of the trip goal.

| `event` | `from` | `via` | `to` | `reason` |
| --- | --- | --- | --- | --- |
| `search_failed` | 探索起点 / Search origin | | 試行時の目標 / Attempted goal | `no_route` |
| `routing_stopped` | 探索起点または進入元 / Search origin or approach | 流出元 / Junction | 目標または禁止行先 / Goal or blocked exit | `no_route`, `no_legal_candidate`, `turn`, `section`, `turn+section` |
| `routing_stopped` | 充電計画の判断地点 / Charging decision node | | 流出先の隣接点 / Next node | `battery_infeasible`, `search_incomplete`, `missing_forecast`, `unavailable`, `invalid_input`, `no_route`, `stale_charging_route` |
| `goal_changed` | 旧目標 / Previous goal | | 新目標 / Replacement goal | `no_route` |
| `relaxed_choice` | 進入元 / Approach | 交差点 / Junction | 選択先 / Candidate | `no_legal_candidate` |
| `prohibited_entry` | 進入元、初期配置時は空欄 / Approach, blank on initial placement | 流出元 / Junction | 実際の行先 / Actual next node | `turn`, `section`, `turn+section` |
| `stranded` | | | | `battery_depleted` |

通常モードで[予測電力量不足だけが原因の場合](../doc/manual/charging-routing.md)、`routing_stopped` は当該EVの走行終了を表し、他車は走行を続ける。最初に不足する単路は流出直後とは限らないため、標準エラーの `section` を参照する。 `search_incomplete` は探索上限に達したため、到達不能とは断定できない。

In normal mode, when [predicted energy shortage is the only cause](../doc/manual/charging-routing.md), `routing_stopped` ends that EV's trip and other trips continue. The first deficient section can be farther downstream. Check `section` on stderr. `search_incomplete` means the search reached its limit and reachability remains unresolved.

同じ交差点への進入中に同じ緩和候補を連続して選んでも1回とする。実進入は、実際の方向と車種に対して転向と流出単路の規制を調べ、両方禁止でも1回とする。探索確率は通行規制に含めない。違反車両数は `prohibited_entries > 0` の車両行を数える。警告行数や候補の選択回数とは異なる。

Consecutive selections of the same relaxed candidate on one approach count once. Each actual entry is checked against turn and outgoing section restrictions for that vehicle type. A movement prohibited by both counts once. Routing probabilities are excluded. Count vehicle rows with `prohibited_entries > 0` to measure affected vehicles. Warning lines and candidate choices measure different things.

## 車線変更と再通過 / Lane shifts and repeated links

`FLAG_TRACE_LANE_LOOKAHEAD=true` で、退出時または計算終了時に標準出力へ以下の行を追加する。既定は無効。CSV の設定とは独立で、車両 ID と通過順 `order` で照合する。

Set `FLAG_TRACE_LANE_LOOKAHEAD=true` to emit these lines on removal or shutdown. This trace defaults to off and is independent of CSV output. Join records by vehicle ID and passage `order`.

- `lane_opportunity` は同じ進路・車線への連続した要求をまとめる。車間待ち `gap_waits`、残距離不足 `deferred`、隣接車線の利用不可 `unavailable` を区別する。必須変更が始まらず、充電計画を保ったまま予定と違う方向に流出すると `missed=1`。開始後の中断は `state=aborted`。流出直後の再探索は `recovery` に記録する。
- `lane_opportunity` groups repeated requests for the same movement. It counts gap waits, insufficient room and unavailable adjacent lanes separately. A required shift that never started and led to a different exit under the same charging plan sets `missed=1`. An interrupted shift has `state=aborted`. See `recovery` for the immediate rerouting result.
- `lane_traversal` は `from` → `via` の流入ごとに記録する。`actual` は次の流出先、`exit` は最終退出先で、未確認は `-`。同方向の前回流入からの経過時間 `return_ms` は感知器通過間隔と異なる場合がある。`context` は充電訪問、経由地の進行、前回の必須変更未開始などの観測情報で、因果関係を確定しない。
- `lane_traversal` records each entry onto `from` → `via`. The next movement is `actual` and the final exit is `exit`. Unknown values use `-`. Elapsed time since the previous same-direction entry (`return_ms`) can differ from detector intervals. Repeat `context` reports observed charging visits, waypoint progress or a preceding missed shift without assigning causality.
