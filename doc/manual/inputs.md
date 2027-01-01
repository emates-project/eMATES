# ソルバーの入力ファイル / Solver input files

[実行例 / Quick start](quickstart.md) · [設定変数 / Settings](settings.md) · [既定値の定義 / Source of defaults](../../solver/GVInitializer.cpp)

新しいデータセットを作るときは、まず道路網と座標をそろえ、信号の有無を決めてください。その後で交通需要、車種、充電施設、観測器を加えます。表の「必須」「条件付き」以外は省略できます。任意ファイルでも、内容に誤りがあると初期化に失敗することがあります。

Start with the road network and coordinates, then decide which junctions need signals. Add demand, vehicle types, stations and monitors as needed. Files are optional unless marked **Required** or **Conditional**. A malformed optional file can still stop initialization.

- 既定のファイル名はデータディレクトリ基準です。`init.txt` では `DIRECTORY` を含むキーを変更できません。個別にファイルパスを上書きするときは、作業ディレクトリからの相対パス（例 `./case/demand.txt`）か絶対パスを使います。
- Default file names are relative to the data directory. Keys containing `DIRECTORY` cannot be changed in `init.txt`. Use absolute paths or paths relative to the process working directory (e.g. `./case/demand.txt`) for explicit file overrides.
- 特記のない表はヘッダーなしのカンマ区切りです。角括弧は省略可能な列を示し、入力には含めません。時刻・時間は原則 ms、座標・幅は m、速度は km/h です。交差点番号は数字で指定し、個別ファイル名には6桁のゼロ埋めを使います。
- Unless indicated, use comma-separated rows without a header. Brackets mark optional fields and are omitted in the actual data. Defaults are ms for times and durations, m for coordinates and widths, and km/h for speeds. Use numeric node IDs and pad them to six digits in per-node file names.

## 起動と道路網 / Startup and road network

| 設定キー / Key | 既定 / Default | 入力順・用途 / Fields and purpose |
| --- | --- | --- |
| `DATA_DIRECTORY` | `./` | 作業ディレクトリの `dataPath.txt` に `DATA_DIRECTORY=path/` を指定可能。コマンドラインの `-d` が優先。 / Optional `dataPath.txt` in the working directory accepts `DATA_DIRECTORY=path/`. The command line option `-d` wins. |
| `GV_INIT_FILE` | `init.txt` | `key=value`。省略時は組込み設定。 / One assignment per line. Omit for built-in settings. |
| `MAP_NETWORK_FILE` | `network.txt` | **必須 / Required** · `node,lanePairs,neighbor1,...,neighborN` |
| `MAP_POSITION_FILE` | `mapPosition.txt` | **必須 / Required** · `node,x,y[,z]`。全交差点の中心座標。 / Center of each node. Default `z=0`. |
| `INTERSECTION_STRUCT_FILE` | `intersectionStruct.txt` | `node,sidewalkWidth,crosswalkWidth`。交差点の歩道・横断歩道幅。 / Sidewalk and crosswalk widths at a junction. |
| `SECTION_STRUCT_FILE` | `sectionStruct.txt` | `node1,node2,laneWidth,shoulderWidth,rightSidewalk,leftSidewalk,n[,item...]`。末尾の追加列は個数のみ検査。通常は `n=0`。 / Lane, shoulder and sidewalk widths. The reader checks the count of trailing items only. Use `n=0`. |
| `INTERSECTION_ATTRIBUTE_DIRECTORY` | `intersection/` | `NNNNNN.txt`。個別の方向・レーン・形状指定。省略時は自動生成。 / Per-junction directions, lane connections and geometry. Generated automatically if omitted. |

交差点IDは1〜6桁の数字で指定します。`1` と `000001` は同じIDです。各交差点は `network.txt` と `mapPosition.txt` に1回ずつ記載し、原点も明示してください。座標には有限値を指定し、標高を省略すると0になります。未登録の隣接先はエラーです。道路網にないIDの座標や、未登録の交差点・単路に対する幅の指定は警告して無視します。

Use one to six digits per node ID. `1` and `000001` denote the same node. List each node once in `network.txt` and once in `mapPosition.txt`, including the origin. Supply finite coordinates. Omitted elevation defaults to zero. An undeclared neighbor stops initialization. The solver warns and skips coordinates for unknown nodes and width overrides for unknown nodes or sections.

各交差点の隣接点を反時計回りに並べ、各方向の流入・流出車線数を1桁ずつ連結します。例えば `4,1121,3,5` は3から1車線、3へ1車線、5から2車線、5へ1車線です。両端で相互に接続を定義してください。方向番号はこの並びの先頭から0始まりです。隣接点が1つの端点が起終点（OD）になります。既定では単路の車線幅は3.5 m、路肩幅は1 m、歩道の自動設置は無効です。

List each node's neighbors counterclockwise. Concatenate one inbound and one outbound lane digit per neighbor. For example, `4,1121,3,5` means one lane from and one to 3, two from and one to 5. Define reciprocal connections at both ends. Direction indices start at zero in this order. Degree-one endpoints serve as origins and destinations (OD nodes). Sections default to 3.5 m lanes and 1 m shoulders with automatic sidewalks disabled.

`AUTO_SIDEWALK_SECTION_LANE` に非負の整数を設定すると、単路の少なくとも一方の端で流入・流出車線数の合計が設定値以上の場合、両側に `DEFAULT_SIDEWALK_WIDTH`（既定 5 m）の歩道を設けます。負の値（既定 −1）で自動設置を無効にでき、どの設定でも `sectionStruct.txt` に明記した幅が優先されます。

Set `AUTO_SIDEWALK_SECTION_LANE` to a nonnegative integer to add sidewalks of `DEFAULT_SIDEWALK_WIDTH` (default 5 m) on both sides when the total inbound and outbound lane count at either end reaches that threshold. A negative value (default −1) disables automatic placement, and explicit widths in `sectionStruct.txt` always take precedence.

`sectionStruct.txt` の歩道の左右は番号の小さい交差点から大きい交差点を見た向きです。交差点個別ファイルはOD端点とCSでは無視されます。通常の交差点では次の任意ブロックを順に記述します。

In `sectionStruct.txt`, left and right are viewed from the lower node ID toward the higher ID. OD endpoints and stations ignore per-node files. For other junctions, use these optional blocks in order.

1. 流入方向を行、流出方向を列とする N 行 N 列の方向表。 / An N × N matrix with incoming rows and outgoing columns. Use `s` 直進 / straight, `l` 左折 / left, `r` 右折 / right, `t` 転回 / U-turn on the diagonal.
   大文字と小文字を区別しません。未知の記号、対角成分の転回以外の値、行数不足、各行の列数の過不足は入力エラーです。 / Symbols are case-insensitive. Unknown symbols, non-U-turn diagonal entries, missing rows and rows of the wrong width are input errors.
2. 交差点中央部の全車線について `inConnector,outConnector`。番号は方向番号 × 100 ＋ 各境界内の番号です。 / Supply one pair of local connector IDs for every lane in the center of the junction. Each ID equals direction index × 100 + index on that border.
3. `vertex` の行に続けて交差点中心からの相対座標 `x,y,z` を2N行。 / A line containing `vertex`, then 2N rows of `x,y,z` offsets from the junction center.

### 単路の形状検査 / Section geometry checks

平面上で両端境界が内部交差・一致する場合や、直線の走路が交差点中心間の進行方向と逆向きの場合は、走行前に停止します。診断の `length_m` は実長、`projection_m` は進行方向への符号付き射影です。交差点の位置、道路幅、個別指定した頂点を確認してください。丸め誤差を考慮した端点付近の接触やほぼゼロの射影は警告します。分岐・折れ線では局所的な向き（`local_projection_m`）を警告の判断に使います。

The solver stops before simulation if section end borders cross internally or coincide in plan view, or a straight through lane runs backwards relative to the node centers. Check node positions, road widths and explicit vertices. Diagnostics report actual length (`length_m`) and signed forward projection (`projection_m`). Near contact and near-zero projections within coordinate tolerance yield warnings. Split and polyline directions use a local projection (`local_projection_m`) for warnings.

## 速度と通行規制 / Speeds and access rules

| 設定キー / Key | 既定 / Default | 入力順・用途 / Fields and purpose |
| --- | --- | --- |
| `SPEED_LIMIT_FILE` | `speedLimit.txt` | `[begin,end,]from,to,kmh`。単路の方向別制限速度。 / Directional section limit. Default 60 km/h. |
| `TRAFFIC_CONTROL_SECTION_FILE` | `trafficControlSection.txt` | `from,to,sign,type[,type...]`。方向別の車種規制。 / Restrict a directed section by vehicle type. |
| `TRAFFIC_CONTROL_INTERSECTION_FILE` | `trafficControlIntersection.txt` | `from,via,to,sign,type[,type...]`。交差点の転向別規制。 / Restrict a specific movement through a junction. |

**方向別の制限速度**　5列は開始時刻を含み終了時刻を含まない `[begin,end)` です。時刻はミリ秒単位の非負整数で、`begin >= end` は入力エラーです。速度には0以上の有限値を指定します。3列の指定には終了時刻がなく、時刻0から24時間を超えても有効です。条件が重なる場合は開始時刻の遅い指定、同時ならファイルの後の行が優先されます。終了時は残る指定に戻り、なければ `SPEED_LIMIT_SECTION`（既定60 km/h）に戻ります。復帰行は不要です。刻み間の変更は境界以降の最初のステップで反映します。

**Directional speed limits**　Five fields define a half-open interval `[begin,end)` in nonnegative integer milliseconds. The reader rejects `begin >= end`. Speeds must be finite and nonnegative. Three fields apply from time zero with no expiry, even after 24 hours. The latest active start wins, with the last row breaking ties. At expiry, the next active row takes over or the speed returns to `SPEED_LIMIT_SECTION` (default 60 km/h). Explicit restoration rows are optional. Driving uses the first simulation step at or after each boundary.

<!-- speedLimit.txt -->
```csv
0,120000,1,0,30
30000,60000,1,0,20
```

1→0 は最初の30秒が30 km/h、次の30秒が20 km/h、60秒で30 km/hに復帰し、120秒で既定値に戻ります。逆方向は変わりません。

On 1→0 the limit is 30 km/h for the first 30 s, then 20 km/h for 30 s. It returns to 30 km/h at 60 s and to the default at 120 s. The reverse direction is unchanged.

通行規制は同一対象に `+` があればその許可リストが優先され、なければ `-` の車種を禁止します。未指定なら車種制限はありません。単路と転向の規制は両方を満たす必要があります。

For each access rule, a `+` list admits only listed types and takes precedence over `-`. Otherwise `-` denies listed types. Unspecified movements have no type restriction. Both the section and turn must permit a movement.

単路の3列目、交差点の4列目には `+` または `-` を記載し、その後に車種を1つ以上指定します。符号や車種の欠落・誤記があると、ファイル名と行番号を警告し、同じ行の他の車種も含めて読み飛ばします。

Use `+` or `-` in column 3 for a section or column 4 for a turn, followed by one or more vehicle types. A missing or invalid sign or type produces a warning with the file and line number. The entire row is skipped.

## 信号 / Traffic signals

| 設定キー / Key | 既定 / Default | 入力順・用途 / Fields and purpose |
| --- | --- | --- |
| `UNSIGNALIZED_INTERSECTION_FILE` | `unsignalizedIntersection.txt` | 無信号にする交差点番号を1行に1つ。 / One node ID per line to suppress signals. |
| `SIGNAL_CONTROL_DIRECTORY` | `signals/` | **条件付き / Conditional** · 信号制御・現示ファイルの配置先。 / Directory for cycle and aspect files. |
| `SIGNAL_CONTROL_FILE_DEFAULT` | `default` | 共通制御ファイルの基底名。 / Fallback control file stem. |
| `SIGNAL_ASPECT_FILE_DEFAULT_PREFIX` | `defaultInter` | 共通現示ファイルの接頭辞。後ろに方向数 N。 / Fallback aspect prefix followed by the degree N. |
| `CONTROL_FILE_EXTENSION` | `.msf` | 制御ファイルの拡張子。 / Control file extension. |
| `ASPECT_FILE_EXTENSION` | `.msa` | 現示ファイルの拡張子。 / Aspect file extension. |

`FLAG_INPUT_SIGNAL` が無効なら全交差点が無信号です。有効でも、端点、無信号指定した交差点、個別 `.msa` のない2方向交差点は除外されます。それ以外では次の2ファイルが必要です。個別ファイルがない場合はそれぞれ独立に共通ファイルを探します。

With `FLAG_INPUT_SIGNAL` off, all nodes are unsignalized. Otherwise the solver skips endpoints, explicitly unsignalized nodes and degree-two nodes without a node-specific `.msa`. Each remaining junction requires both files below. Fallback applies independently to each file.

- `signals/NNNNNN.msf` → `signals/default.msf` — 時間帯ごとに `begin end cycle split1 ... splitK` を空白区切りで指定します（単位はすべて非負整数の ms）。周期は正で、1 個以上のスプリットの合計と一致させます。0 ms の現示にも現示表の行が必要ですが、表示せずに次の現示へ進みます。 / One whitespace-separated row per period, in nonnegative integer milliseconds. Supply at least one split. Their sum must equal the positive cycle length. Keep a corresponding aspect row for each zero-duration split, which the solver skips without displaying it.
- `signals/NNNNNN.msa` → `signals/defaultInterN.msa` — 先頭行に全時間帯共通のスプリット数 K のみを記述します。続く K 行に、方向順に N 組の `main arrow pedestrian` を空白区切りで指定します（各行 3N 列）。行数・列数の不一致や下表にない符号は起動時にエラーになります。 / Put the split count K alone on the first line. It must match every timing plan. Follow with exactly K rows, each containing N whitespace-separated `main arrow pedestrian` triples in neighbor order (3N columns). Incorrect counts or codes outside the table below cause a startup error.

両ファイルで空行と `#` 以降は読み飛ばします。エラーの行番号は空行・コメントを含めた元ファイルのものです。 / Both files allow blank lines and `#` comments. Diagnostics use physical line numbers including blanks and comments.

現示の切替は予定時刻以降の最初の計算ステップに反映します。次の現示は予定時刻を基準にするため、100 ms 刻みで 150 ms ずつの現示を繰り返すと、切替は 200、300、500、600 ms に反映されます。同じステップに複数の切替がある場合は最後の現示を表示し、周期開始によるリンク交通量の集計は交差点ごとにそのステップで1回だけ行います。

Each phase takes effect at the first simulation step at or after its scheduled start. With 100 ms steps, alternating 150 ms phases change at 200, 300, 500 and 600 ms because subsequent transitions retain their original schedule. When several transitions fall in one step, the final phase is displayed and cycle starts trigger at most one link-flow update per junction for that step.

| 灯火 / Field | 符号 / Codes |
| --- | --- |
| 主 / Main | 1 青 / green, 2 赤 / red, 3 黄 / yellow, 4 赤点滅 / flashing red, 5 黄点滅 / flashing yellow |
| 矢印 / Arrow | 0 なし / none, 1 直進 / straight, 2 左 / left, 3 右 / right, 12・13・23・123 組合せ / combinations |
| 歩行者 / Pedestrian | 0 なし / none, 1 青 / green, 2 赤 / red, 3 黄 / yellow |

進入判定には車両の進路に対応する矢印を使います。赤＋直進矢印の対向直進車に対しても、右折車は青と同じ車間受容判定を行います。単路の直近の黄信号では、方向ごとに最後の黄以外の現示を参照し、直前に許可されていた進路だけを通過候補にします。初期の黄だけでは許可しません。

Entry uses the arrow for the intended movement. A right turn checks the same gap against oncoming through traffic under green and under a straight arrow on red. At the immediate yellow on a section, only previously permitted movements may proceed. Consecutive yellows retain the last non-yellow indication per approach. An initial yellow grants no permission.

主信号が赤のまま、進路に対応する矢印が黄を挟まずに消える場合、車両は現在の時間帯の信号設定を使って消灯を予見します。予見する時間は、通常の停止判断距離を走る時間と計算1刻みの合計に限ります。停止線を越える前に、旋回減速を含めると矢印中に前端が届かず、かつ停止可能なら減速します。進入済みの車両は交差点を通り抜けます。全赤の長さは変えません。これは未校正の挙動仮定です。

When a movement loses its arrow on red without an intervening yellow, the model anticipates the cutoff using the current timing plan. The preview spans the travel time over the normal decision distance plus one simulation tick. A vehicle that can stop brakes if its front would miss the line after accounting for turning slowdown. A vehicle already crossing continues to clear. The all-red duration is unchanged. This behaviour is an uncalibrated modelling assumption.

右左折車は、先行車に追従しながら先頭になる前から旋回減速を準備します。右折時には対向流入車線が空でも、その上流にある直進方向の連続した車線をたどります。経路・通行規制・途中の信号・実際の交錯を確認し、到達時間差が `GAP_ACCEPTANCE_VEHICLE_CROSS` [s] 未満なら減速します。上流の予測だけで停止位置や進入権を固定しません。探索は対向流入方向からの偏角45度未満、最大32レーンに制限しています。いずれも幾何と計算量に対する実装上の制限で、実測した視認距離ではありません。

A turning vehicle can prepare to slow while still following its leader. For a right turn, an empty opposing entry lane triggers a check along its straight continuation upstream. A projected conflict within `GAP_ACCEPTANCE_VEHICLE_CROSS` [s] prompts braking after checking the route, restrictions, signals and crossing geometry. A projection alone imposes no hard stop or reservation. The search follows at most 32 lanes within 45 degrees of the entry direction. The bounds limit geometric ambiguity and computation. Sight distance still needs calibration.

信号交差点で旋回速度より速く右折に近づく車は、対向直進車が交差点の20 m手前から制動しても停止線に間に合わないとき、交錯域から後端が抜ける時刻も予測します。入口までは現速、そこからは旋回速度と流入・流出車線の制限速度の最小値で進むと仮定します。対向車が直近の安全確認を始めるまでに後端が抜けない場合は早めに譲ります。通常の時間差判定と実際の進入時の安全確認も維持します。

At signalized junctions, a right-turning vehicle approaching faster than its turn speed checks whether an oncoming through vehicle could still stop when it reaches the 20 m clearance zone. If it could not, the turning driver predicts rear clearance at the crossing, using current speed up to the entrance and the lowest of the turn, entry and exit speeds thereafter. The driver yields early if the rear would still occupy the crossing when the opponent checks for clearance. The usual gap and entry checks still apply.

入口の1車長手前で到着時間の見積もりが切り替わります。前端が停止線までに止まれる場合は、速度を更新してから移動する計算順に合わせ、次の判断までの移動と切替時の停止距離を見込みます。黄信号で減速中の右折車は、現在の減速度が旋回速度に達するまで続くと仮定して、入口での時間差と切替時の速度を再確認します。この予測は早めに譲る判断にだけ使います。停止線を越えた車に新たな停止を要求せず、黄信号の通過判断を再抽選しません。

The arrival estimate changes one vehicle length before entry. While the front can still stop at the line, the preview accounts for motion until the next decision and stopping distance at the switch, using the simulator's speed-before-position update order. A right turn slowing on yellow also checks the entry gap and speed at the switch assuming the observed deceleration continues down to turn speed. This forecast can only add an early yield. It neither orders a new stop past the line nor resamples the yellow decision.

停止線付近で低速から右折を始めるときは、動いている対向直進車と自車の中心が同じ交錯点を通る時刻を比べます。右折車は自由走行の加速を仮定し、旋回速度と流入・流出先の制限速度の最小値を目標にします。対向車は等速とし、設定した時間差を確保できても、対向車が停止線手前20 mの直近判定に入るまでに自車の後端が交錯域を抜けられなければ待ちます。予測は毎ステップ更新します。発進時の実測に合わせた校正は別途必要です。

For a slow right-turn restart near the line, compare vehicle centres at the same conflict point against moving oncoming through traffic. Assume free acceleration toward the lowest of turn speed, entry limit and exit limit, and constant oncoming speed. In addition to the configured time gap, require the rear to clear before the oncoming driver starts checking for occupancy 20 m before the line. Recompute each step. Restart behaviour still needs empirical calibration.

停止線までの前端距離 [m] と、速度 `v` [m/s] での停止判断距離 `vτ + v²/(2b)` を比較します。反応時間 `τ` は `YELLOW_REACTION_TIME`、通常減速度 `b` は `YELLOW_NORMAL_DECELERATION` と車種別最大減速度の絶対値の小さい方です。初期値 1 s、3 m/s² は校正の出発点です。反応時間は判断距離に使い、実際の制動開始を遅らせません。前端距離が判断距離以上なら停止を選びます。より近くても、連続する黄の残り時間内に前端が停止線を越せず、最大制動で停止できる場合は停止します。信号を見る範囲には、現速度と車線制限速度の高い方での判断距離と1刻みの走行分を含めます。黄での停止・通過判断は単路から直近の信号が対象です。直進は等速、左右折は旋回の仮想先行車に対する減速を標準の希望車頭時間で予測します。再加速や将来の交錯は予測に含めません。残り時間は現行の信号設定の有効期間内で見積もります。

Compare the front bumper distance [m] with `vτ + v²/(2b)` at speed `v` [m/s]. Reaction time `τ` is `YELLOW_REACTION_TIME`. Normal braking `b` is the smaller of `YELLOW_NORMAL_DECELERATION` and the vehicle braking capacity. Defaults of 1 s and 3 m/s² are starting points for calibration. Reaction time affects the decision distance without delaying brake application. Stop at or beyond this distance. Even closer, stop if the front would miss the end of consecutive yellow and maximum braking can still stop the vehicle. Signal lookahead across short sections includes this decision distance and one time step of travel at the greater of current speed and lane speed limit. The yellow decision applies to the immediate signal on a section. Straight approaches use current speed. Turns project braking for the virtual turn leader with nominal headway. The projection excludes reacceleration and future conflicts. The estimate is bounded by the current timing plan.

`FLAG_YELLOW_LOGIT=true` では、停止・通過がともに可能な場合に限り、前端距離 `d` と判断距離 `d_stop` から `P(go) = 1 / (1 + exp(β (d - d_stop)))` で通過を選びます。遠方では毎ステップ決定論的に停止を判断し、通常の知覚範囲（車両中心から停止線まで原則50 m、速度に応じた制動距離と余裕がこれを上回る場合はその距離）の内側で判断を確定します。同一方向の連続した黄で抽選は最大1回とし、対向車も同じ判断を参照します。前車の停止などで通過が困難になれば停止を優先します。矢印の制約、交錯、赤での進入制限は維持します。

With `FLAG_YELLOW_LOGIT=true`, when both actions are feasible, the probability of proceeding is `1 / (1 + exp(β (d - d_stop)))` for front distance `d` and decision distance `d_stop`. At long range the driver reassesses the deterministic rule each step. The decision is fixed inside the ordinary perception horizon (50 m from vehicle centre to stop line, or braking distance plus margins if greater), with at most one draw per continuous yellow on the approach. Oncoming traffic sees the same decision. Losing the opportunity to cross can override a go decision. Arrow restrictions, conflicts and red-entry protection still apply.

`FLAG_YELLOW_CLEARANCE=true` は黄の最終刻みに依存する追従車に、停止できる間に制動する余裕を取ります。選択済みの経路に沿って交差点内と最初の流出車線まで前車を探し、旋回と追従の両方による減速を見込んで越線できるか再評価します。黄で既に停止できず通過を選んだ直進車に限り、直後の全赤の最初の刻みで前端が停止線を越える場合があります。進路が空いた単一の交差点内レーンで、最大制動を見込んでもその刻みに前端が越線し、現在の全赤が終わる前に後端が流出できることを条件とします。矢印・歩行者進行中は適用しません。既定は無効です。評価時には前端の赤越線と交錯域の退出を区別してください。

With `FLAG_YELLOW_CLEARANCE=true`, a following vehicle can brake while stopping remains feasible if crossing depends on the final step of yellow. The forecast looks for a leader along the selected path through the junction and onto the first exit lane. It accounts for both turning and following when estimating whether the front can cross in time. A through vehicle already committed on yellow inside its stopping distance may cross the line on the first all-red step. This requires one clear connector and an empty exit, front entry in that step and rear clearance before the current all-red split ends even under maximum braking. No arrow or pedestrian release is allowed. The option defaults to off. Report red front crossings separately from conflict clearance.

このオプションでは、同一車線の遅い先行車が減速中で、直進する自車がまだ停止できるとき、先行車が現在の減速度で停止まで減速すると仮定し、追従による越線の遅れを見積もります。予測は自車の最大制動による停止時間以内に限ります。黄の残り時間は信号プログラムの有効期間内で連続する黄現示から得ます。この情報を利用できるシミュレーション上の仮定であり、運転者が実際に残り時間を知っているとは限りません。

This option also estimates the delay to a through vehicle behind a slower, braking leader on the same lane. It assumes the leader continues braking at its current rate until stopped. The forecast applies only while a stop remains feasible and within the follower's own braking time. Remaining yellow comes from consecutive yellow splits in the active signal plan. Access to that timing is a simulation assumption. A driver may have no countdown display.

`YELLOW_LOGIT_BETA` は感度 [1/m] です。0なら両方可能な場合は等確率で、大きいほど判断距離付近のばらつきが小さくなります。既定の 0.25 は未校正で、判断距離に対する −5、0、+5 m での通過確率は約78、50、22%です。判断確定時点に対応する速度・距離と停止／通過の観測値で校正してください。

`YELLOW_LOGIT_BETA` [1/m] controls sensitivity. Zero gives equal odds when both options are feasible. Higher values reduce dispersion around the threshold. The uncalibrated default of 0.25 gives about 78%, 50% and 22% at offsets of −5, 0 and +5 m. Calibrate against observed speed, distance and stop/go choices at the time of commitment.

進入禁止への切替時に既に前端が停止線を越えていれば、信号だけを理由に交差点内で停止させません。未通過の前端は停止線で移動量を制限します。黄が短すぎるなど通常制動で止まれない場合、この最終制限によって設定した最大減速度を超えることがあります。

A prohibiting indication does not stop a vehicle whose front has already crossed the line. For an upstream front, travel is capped at the immediate stop line. This last resort can exceed the configured braking limit if ordinary braking is insufficient, for example after an unusually short yellow.

信号交差点では、現示切替前に既に前端が停止線を通過した車両の進路も確認します。交錯する車両の後端が、車幅と交錯角を考慮した範囲を抜けたら、その車両による待機を解除できます。車両中心の流出後は、実際に進んだ直後の1レーンまで追跡します。合流・分岐の共通端点はこの追加判定の対象外です。

At signals, a vehicle whose front crossed before the phase change can still occupy a conflicting path. Entry can resume once its rear clears the conflict area computed from both widths and the crossing angle. Tracking extends into the first successor lane actually taken by its centre. Shared merge and divergence endpoints are excluded from this extra check.

## 車線変更の感度分析 / LMRS sensitivity

車線変更の既定値を明示する場合は以下を `init.txt` に設定します。 / To reproduce the defaults, add the following lines to `init.txt`.

<!-- lmrs-example -->
~~~ini
LMRS_DISTANCE_M=300
LMRS_TIME_S=67
LMRS_MIN_HEADWAY_S=0.7
LMRS_MAX_HEADWAY_S=1.4
LMRS_RELAXATION_S=20
LMRS_SYNC=0.5
LMRS_COOP=0.75
~~~

距離 [m]、時間・車頭時間・緩和時定数 [s] は有限の正値とします。通常車頭時間から個人差の半幅を引いた値が最小車頭時間以上で、同期・協調の閾値は 0 ≤ 同期 ≤ 協調 ≤ 1 とします。1刻みより短い緩和時間では次の刻みで通常値へ戻します。既存の車線先読み設定や任意車線変更の有無は変更しません。

Use finite positive distance [m], time, headways and relaxation time [s]. Nominal headway minus the driver half-width must be at least the minimum. Require 0 ≤ synchronization ≤ cooperation ≤ 1. Relaxation shorter than a tick returns to nominal in one step. Lane lookahead options and discretionary changes remain independent.

車線変更の準備や割り込みで車頭時間が短くなっている間、実前車に追いつくときは追従計算に限って、速度差 [m/s] を自車の最大減速度の大きさ [m/s²] で割った時間を加えます。上限はその運転者の通常車頭時間です。例えば短縮時 0.7 s、通常 1.4 s、最大減速度 5 m/s² なら、前車より 1 m/s 速いときは 0.9 s、4 m/s 速いときは 1.4 s を使います。車線変更の車間受容と時隔の緩和にはこの補正を使いません。

When a lane change or cut-in has reduced the desired headway, a car closing on its physical leader adds the closing speed [m/s] divided by its own maximum braking magnitude [m/s²] to the headway used for following. The driver's nominal headway caps the result. With a reduced target of 0.7 s, a nominal target of 1.4 s and a braking limit of 5 m/s², closing at 1 m/s gives 0.9 s and closing at 4 m/s gives 1.4 s. Lane-change gap acceptance and relaxation keep their original targets.

ビルド先で `ctest -R '^lmrs-benchmark$' --output-on-failure` を実行します。2シードで省略と既定値の明示を照合し、距離と時間を個別に変更します。`solver/lmrs-benchmark.json` に入力、車線別流量・速度、変更開始位置（単路の上流端からの距離）、完了率、誤退出、発地待ちを記録します。同じ発生要求で比較し、校正用と検証用で別の時間帯または地点を使ってください。ここでの合成例は感度分析です。

In the build directory run `ctest -R '^lmrs-benchmark$' --output-on-failure`. Two seeds compare omitted and explicit defaults, then vary distance and time separately. Inspect `solver/lmrs-benchmark.json` for settings, lane flow and speed, start positions measured from the section entrance, completion rate, wrong exits and entry wait. Match demand between runs and reserve separate times or sites for validation when calibrating. This synthetic example measures sensitivity.

## 車両ごとの追従と発進 / Driver headway and start delay

`init.txt` で個別に有効化できます。ともに既定値は0です。各特性は車両生成時に別々の乱数列で一度だけ決まり、既存の車両乱数列は進みません。同じシードと生成順で再現できます。以下の値は感度分析用です。

Enable each setting independently in `init.txt`. Both default to zero. Each trait is drawn once per vehicle on a separate stream, leaving existing vehicle random streams untouched. Use the same seed and creation order to reproduce the draws. The following values are examples for sensitivity analysis.

```ini
DRIVER_HEADWAY_SPREAD_S=0.14
DRIVER_START_DELAY_MAX_S=0.3
```

- 通常の希望車頭時間は 1.4 s を中心とする一様分布です。半幅 0.14 s なら 1.26〜1.54 s です。実車と仮想先行車への追従に使い、割込みによる一時的な短縮後は各車の通常値に戻します。<br>
  Nominal desired headway is uniform around 1.4 s. A half-width of 0.14 s gives 1.26 to 1.54 s. This target applies to real and virtual leaders. After a cut-in, the temporarily reduced headway relaxes to the driver's own target.
- 走行後に赤で停止線手前に停止した車線先頭車だけが、青で進行可能になったときに発進を遅らせます。遅れは0から設定上限以下の整数刻みまで一様です。100 ms 刻みなら上限 0.3 s で 0、100、200、300 ms の4通り、0.1 s 未満の上限では遅れはありません。後続車に同じ遅れを重ねません。<br>
  Only a lane leader that has travelled and stopped near the line at red delays its restart on a permitted green. The delay is uniform over whole ticks from zero through the largest tick count within the cap. With 100 ms ticks, a 0.3 s cap gives 0, 100, 200 or 300 ms. Caps below 0.1 s give no delay. Followers receive no additional start delay.

## 交通需要とOD / Demand and OD selection

| 設定キー / Key | 既定 / Default | 入力順・用途 / Fields and purpose |
| --- | --- | --- |
| `GENERATE_TABLE` | `generateTable.txt` | 通常発生 / Scheduled demand · `begin,end,O,D,veh/h,type,k[,via...]` |
| `DEFAULT_GENERATE_TABLE` | `defaultGenerateTable.txt` | 追加発生 / Additional demand · `begin,end,O,D,veh/h,type,k[,via...]` |
| `FIXED_GENERATE_TABLE` | `fixedGenerateTable.txt` | 1行1台の発生指定 / One vehicle per row · `time,O,D,type,k[,via...]` |
| `GROUPED_GENERATE_TABLE` | `groupedGenerateTable.txt` | グループ発生 / Group demand · `begin,end,modeO,O,modeD,D,veh/h,type,k[,via...]` |
| `OD_GROUP_FILE` | `odGroup.txt` | グループ定義 / Group definitions · `kind,groupID,n` の後に n 行 / followed by n member rows. |
| `OD_NODE_EXCLUSION_FILE` | `odNodeExclusion.txt` | `kind,node`。ランダム選択から除外。 / Exclude a node from random selection. |

`O` は出発点、`D` は目的地、`type` は車種、`k` は経由地の個数です。経由しない場合も `0` を記入します。通常の目的地欄で `******` を指定するとランダムに目的地を選びます。

Use an origin O, a destination D, the vehicle type and a count k followed by exactly k intermediate nodes. Always include k, even when zero. Use `******` in a regular destination field for a random destination.

4種類の発生表で、時刻は 0〜4294967295 の整数（ms、数字のみ）とし、`begin` は `end` 以下にします。`30s` や `1e3` は時刻に使えません。交通量（台/h）は単位記号なしで指定し、`TABLED_OD_FACTOR` の適用前後とも有限かつ非負とします。固定発生は指定時刻に1台で、倍率は適用しません。車種には従来の整数形式（`20` など）と現行の形式（`2-0` など）を使えます。入力に誤りがあれば、ファイル名・行番号・項目・値をまとめて表示して計算前に終了します。

In all four tables, enter times in milliseconds as digits only, from 0 through 4294967295, with `begin` no later than `end`. Values such as `30s` and `1e3` are invalid times. Enter rates in vehicles per hour without a unit suffix. Rates must be finite and nonnegative both before and after scaling by `TABLED_OD_FACTOR`. Fixed rows schedule one vehicle at the given time without scaling. Both compact vehicle IDs such as `20` and category-model IDs such as `2-0` are supported. The solver lists invalid inputs with the file, line, field and value before stopping at startup.

発生表を読み込むと、起点は流出車線のあるODノード、終点は流入車線のあるODノード、経由地は道路網に存在する交差点かどうかを検査します。グループ発生の `N` は個別の地点を示し、目的地側の `N,******` ではランダムに選びます。

On loading each table, the solver checks that origins have an outgoing lane and destinations an incoming lane at OD nodes. Waypoints must be intersections in the network. In grouped demand, `N` denotes an individual node and `N,******` requests a random destination.

- `kind` は `O`（出発）、`D`（到着）、`OD`（両方）です。グループの構成行は `O`・`D` なら端点番号1つ、`OD` なら `origin,destination` の対です。グループ発生では `G` の側をグループ番号とします。ペアの場合は両モードを `P` とし、同じペアグループ番号を両側に書きます。選択には出発側の番号を使います。
- Use `O` for origins, `D` for destinations and `OD` for both. Group members are single endpoint IDs for `O` or `D` and `origin,destination` pairs for `OD`. In grouped demand, use `G` on each grouped side. For paired demand put `P` and the same pair group ID on both sides. Selection uses the origin field.
- グループに登録できるのは指定方向に通行可能なOD端点です。抽選の重みは単独ならその端点の標準発生交通量、ペアなら両端の標準発生交通量の幾何平均です。
- Group members must be OD endpoints with lanes in the required direction. Selection weights use the default traffic volume of a single endpoint or the geometric mean of both endpoints' volumes for a pair.
- 単独端点・ODペア・ランダム目的地の抽選では、候補の重みに比例した区間を使います。重みが等しい3候補の選択確率は各1/3です。重み0の候補は選ばれません。#301 で抽選境界と小数重みの扱いを修正したため、同じシードでも以前の版とは発生ODが変わる場合があります。
- Endpoint, OD pair and random destination draws use intervals proportional to each weight. Three equal candidates each have probability 1/3. Zero weights are skipped. The boundary and fractional weight corrections in #301 can change the generated OD sequence even with the same seed.
- グループIDは同じ種別内で一意にし、宣言した正の件数と構成行数を一致させます。グループの合計重みとランダム目的地の候補の合計重みは 1 以上、`INT_MAX` 以下にします。ランダム目的地の候補には出発点自身と除外指定した終点を含めません。
- Group IDs must be unique within a kind. Provide the declared positive number of members. Total weights for groups and random destination draws must be between 1 and `INT_MAX` inclusive. Random destinations exclude the origin itself and excluded destinations.
- `FLAG_INPUT_VEHICLE` が有効なら、4表の需要は加算されます。`TABLED_OD_FACTOR` は時間交通量に掛かります。固定発生には掛かりません。換算後に 0.001 台/h 未満の行からは発生しません。等間隔発生は半間隔後から、通常は指数分布の間隔で発生し、終了時刻ちょうどの予定も含みます。実際の生成は予定時刻に達した最初のステップです。
- With `FLAG_INPUT_VEHICLE` enabled, demand from the four tables adds up. `TABLED_OD_FACTOR` scales hourly rates and leaves fixed rows unchanged. Rates below 0.001 vehicles/h after scaling produce no events. Equal intervals start after half a gap. Otherwise gaps are exponential. Schedules include an event exactly at the end time. Generation occurs on the first step reaching the scheduled time.
- `FLAG_GEN_RAND_VEHICLE` は独立で既定は有効です。通常・追加の両表に登場しない発生可能な起点に、0〜86,400,000 ms の需要を補います（乗用車90%、トラック10%）。固定・グループ表だけではこれを抑止できません。指定車両だけを走らせる場合は無効にします。
- `FLAG_GEN_RAND_VEHICLE` defaults to on independently. Eligible origins absent from both normal and additional schedules get random demand over 0–86,400,000 ms (90% passenger, 10% truck). Fixed and grouped rows alone do not suppress this. Turn it off for a run limited to explicit demand.

## 車種と電力モデル / Vehicle types and power models

| 設定キー / Key | 既定 / Default | 入力順・用途 / Fields and purpose |
| --- | --- | --- |
| `VEHICLE_FAMILY_FILE` | `vehicleFamily.txt` | 車種定義 / Vehicle definitions · `type,length,width,height[,articulation],mass,accel,decel,r,g,b`。EVはさらに6列。 / Append six fields for EVs. |
| `EV_BATTERY_FILE` | `evBattery.txt` | [利用可能容量 / Usable capacity](../ev-battery.md) · `type,usable_kWh` |
| `EV_AUXILIARY_FILE` | `evAuxiliary.txt` | [補機電力 / Auxiliary load](../ev-auxiliary.md) · `key,total_W` または / or `key,base_W,hvac_W` |
| `CS_SITE_POWER_FILE` | `""` | [施設上限 / Site limit](charging-routing.md) · `station ID,total kW` · 未指定は上限なし。相対パスは作業ディレクトリ基準 / Unset means uncapped. Relative to the working directory |
| `EV_CHARGING_CURVE_FILE` | `chargingCurve.txt` | [車種別受電上限 / Acceptance by type](charging-routing.md) · `type,lower_SOC,battery_kW` |
| `EV_DRIVETRAIN_FILE` | `evDrivetrain.txt` | [駆動・回生 / Drivetrain](../ev-drivetrain.md) · `type,quantity,speed_kmh,absWheel_kW,SoC,value,source` |
| `CS_LIST_FILE` | `csList.txt` | **条件付き / Conditional** · [充電施設 / Charging stations](../ev-charging.md) · `node,ports,kW[,policy[,metres,seconds[,basis,efficiency[,waiting_spaces]]]]` |
| `EV_EXTERNAL_CS_FILE` | `evExternalCS.txt` | `FLAG_USE_EV_EXTERNAL_CS=true` で使用。流出先・進入元・目的・時間帯別の継続案 / Continuations by exit, approach, purpose and time when enabled. [書式 / Format](charging-routing.md) |

### 車種の定義 / Defining types

乗用車 `2-0`・`2-1` とトラック `5-0`・`5-1` は組込みです。独自の車種は `category-model` 形式で定義してください。寸法は m、質量は kg、加速度と負の減速度は m/s²、色は各0〜1、連結数は1〜3（既定1）です。EV（例 `8-1`）には末尾に `nominal_kWh,frontalArea_m2,Cd,rollingCoefficient,driveEfficiency,finalGearRatio` を加えます。通常車は10または11列、EVは16または17列です。

Built-in types include passenger cars `2-0` and `2-1` and trucks `5-0` and `5-1`. Use `category-model` for custom types. Dimensions are in m, mass in kg and acceleration and negative deceleration in m/s². Use RGB values in [0, 1] and an articulation count of 1–3 (default 1). For EVs such as `8-1`, append `nominal_kWh,frontalArea_m2,Cd,rollingCoefficient,driveEfficiency,finalGearRatio`. This gives 10 or 11 fields for conventional vehicles and 16 or 17 for EVs.

発生表で指定するカテゴリ8の車種はすべて登録してください。未登録なら、計算終了後の発生予約を含め、計算前にファイル名・行番号・車種IDを示して終了します。`FLAG_GEN_EV` が有効な場合はEV諸元も必要です。無効な場合、登録済みのカテゴリ8は従来どおり通常車として走行します。未登録の他カテゴリに代替諸元を使う場合、トラックには `5-0`、それ以外には `2-0` を使い、指定車種と代替先を警告に表示します。

Register every category 8 type used in generation tables. Unknown IDs stop setup with the table name, line and type ID, even for departures beyond the simulation horizon. With `FLAG_GEN_EV` enabled, EV properties are required as well. With it disabled, registered category 8 types still run as conventional vehicles. When using fallback properties for other unregistered categories, the warning names the requested type and its replacement, `5-0` for trucks or `2-0` otherwise.

連結数を含める場合は高さと質量の間に1列挿入します。通常車は10・11列で質量0も指定できます。カテゴリ8で `FLAG_GEN_EV=false` の場合に限り、10・11列と16・17列のどちらも使えます。このとき末尾のEV専用6列があれば読み飛ばします。数値には単位記号を付けず、有限値を使います。寸法と加速度は正、減速度は負、質量は非負です。EV走行には正の質量、容量、前面投影面積、最終減速比が必要です。空気抵抗係数と転がり抵抗係数は非負、駆動効率は0より大きく1以下です。

Insert the optional car count between height and mass. Conventional types use 10 or 11 columns and permit zero mass. Only category 8 with `FLAG_GEN_EV=false` accepts both 10/11 and 16/17 columns, ignoring the six EV fields if present. Enter finite numbers without unit suffixes. Dimensions and acceleration must be positive, deceleration negative and mass nonnegative. Electric operation requires positive mass, capacity, frontal area and final gear ratio. Drag and rolling coefficients must be nonnegative and drive efficiency must be in (0, 1].

例えば `--gen-ev` で `vehicleFamily.txt:3: vehicleType=8-1 columns=10 expected=16 or 17` と表示された場合、3行目の車種定義にEV専用の6列を追加してください。発生表の未登録車種とは別のエラーです。

For example, `vehicleFamily.txt:3: vehicleType=8-1 columns=10 expected=16 or 17` with `--gen-ev` means the definition on line 3 needs six more EV fields. An unknown vehicle type in a generation table produces a separate error.

### EVの追加設定 / EV overrides

電池・補機・駆動系の3ファイルは `FLAG_GEN_EV` が有効なときに読みます。登録したEVの車種番号を使い、数値は有限値とします。 / Battery, auxiliary and drivetrain files are read when `FLAG_GEN_EV` is on. Use registered EV type IDs and finite numbers.

- 利用可能容量は正かつ公称容量以下です。未指定なら公称容量を使います。 / Usable capacity must be positive and at most nominal. Omitted types use nominal capacity.
- 補機電力は非負です。車種別の行が `default` 行全体に優先し、どちらもないときは2,000 Wです。 / Loads must be nonnegative. A type row replaces the entire `default` row. If neither exists, the load is 2,000 W.
- 車種・量ごとに、非負の速度・車輪出力絶対値・ステップ開始時の SoC（0〜1）の全組合せを重複なく定義します。表ごとに出典を1つ指定します。線形補間し、範囲外は端の値を使います。
- For each type and quantity, supply each combination of nonnegative speed, absolute wheel power and initial step SoC (0–1) once. Use one nonempty source ID per table. Interpolation is linear on each axis with endpoint clamping.

| 量 / Quantity | 値 / Value | 表のない場合 / If omitted |
| --- | --- | --- |
| `DRIVE` | 駆動効率 / Drive efficiency (0, 1] | 車種の一定効率 / Constant vehicle efficiency |
| `REGEN` | 回生効率 / Recovery efficiency [0, 1] | 加速度に応じた式 / Acceleration-dependent formula |
| `LIMIT` | 非負の回生電力上限 / Nonnegative recovery cap [kW] | 電力上限なし、容量制約あり / No power cap. Battery bounds still apply. |

### 充電施設 / Stations

`FLAG_GEN_CS` が有効なら一覧が必要です。`--gen-ev` は `FLAG_GEN_EV` と `FLAG_GEN_CS` の両方を有効にします。施設がない場合は空ファイルにできます。各行は3・4・6・8・9列のいずれかで、同時充電台数は非負整数、定格は1台あたりの非負の kW です。端点は普通CS、他の交差点は急速CSです。

With `FLAG_GEN_CS` enabled the list must exist. The `--gen-ev` option enables both `FLAG_GEN_EV` and `FLAG_GEN_CS`. Use an empty file for no stations. Supply 3, 4, 6, 8 or 9 fields per row with a nonnegative integer port count and a nonnegative rating in kW per vehicle. Endpoints are normal stations and other junctions are fast stations.

- 既定の `AUTO` は隣接点に端点がある行き止まり型の施設で通過を禁止します。`ALLOW` は通過を許可し、`FORBID` は禁止します。充電せずに通過するときだけ、非負の追加距離 m・時間 s（既定は各0）を評価します。通過禁止なら両方0、普通CSでは `AUTO,0,0` とします。
- The default `AUTO` forbids passage when a neighboring node is an endpoint. `ALLOW` permits passage and `FORBID` prohibits it. Nonnegative extra metres and seconds (both default zero) apply only to through traffic without charging. Prohibited passage requires zero costs. Normal stations require `AUTO,0,0`.
- 普通・急速CSとも、9列目は充電口とは別の構内待機枠（非負整数）です。`19,2,60,AUTO,0,0,BATTERY,1,3` は2口・待機3台・計5台、末尾が0なら計2台。省略時は待機枠無制限。口数0の休止施設は待機枠を追加しても再開しません。
- For both station types, field 9 counts additional on-site waiting spaces as a nonnegative integer. `19,2,60,AUTO,0,0,BATTERY,1,3` allows two connected and three waiting EVs. A final 0 allows only the two connected EVs. Omit field 9 for unlimited waiting. Extra spaces do not reopen a zero-port station.
- 7・8列目の既定は `BATTERY,1` です。効率 η は 0 < η ≤ 1 です。`AC` のときは定格に η を掛けて電池側電力に換算します。 / Columns 7–8 default to `BATTERY,1`. Use 0 < η ≤ 1. For `AC`, multiply by η to obtain battery power.

## 経路選択とキャッシュ / Routing and cache

| 設定キー / Key | 既定 / Default | 入力順・用途 / Fields and purpose |
| --- | --- | --- |
| `VEHICLE_ROUTE_PARAM_FILE` | `vehicleRoutingParam.txt` | 経路・CS選択の重み / Route and station weights · `distance,time,straight,left,right,service,price[,wait]` |
| `VEHICLE_ROUTE_PREFRANK_FILE` | `vehicleRoutingPrefRank.txt` | `rank,probability`。正の整数ランクと合計1の選択確率。省略時は上位ランクを優先。 / Positive integer rank and its selection probability. Use probabilities summing to 1. Omission favors higher ranks. |
| `ROUTING_PROBABILITY_FILE` | `vehicleRoutingProbability.txt` | `from,to,p,type[,type...]`。車種・方向別の探索確率。 / Routing probability by type and direction, 0 ≤ p ≤ 1. Default 1. |
| `CACHE_INOUT_DIRECTORY` | `cache/` | 経路キャッシュのディレクトリ。 / Route cache directory. |
| `CACHE_ROUTING_FILE` | `cache/route.txt` | ソルバーが生成した経路キャッシュ。 / Solver-generated route cache. |

`vehicleRoutingProbability.txt` の確率は0以上1以下の有限値で、既定値は1です。確率や車種の欠落・誤記があれば、ファイル名と行番号を警告し、該当行の全車種を読み飛ばします。

In `vehicleRoutingProbability.txt`, supply a finite number from 0 through 1. The default is 1. A missing or invalid probability or vehicle type produces a warning with the file and line number and skips the row for all types.

### 経路費用の設定 / Weighting route costs

車両ごとに有効な行から1組を抽選します。先頭に行数を付けず、各行に有限値を7個または8個書きます。順に距離（m）、走行（秒）、直進・左折・右折（回）、給電（秒）、価格（設定元の単位）、待ち（秒）に対する係数です。価格には給電量や時間を掛けません。8列目 `CS_WAIT_TIME` は非負で、省略時は1です。待ち時間を評価する `WAITING_SUM_COST` で使われます。

Vehicles sample a valid profile row. Supply seven or eight finite numbers per row with no leading count line. Coefficients apply to metres, travel seconds, counts of straight, left and right movements, service seconds, price in its original unit and waiting seconds. The price term is applied once without multiplying by energy or time. The optional eighth field `CS_WAIT_TIME` is nonnegative and defaults to 1 for `WAITING_SUM_COST`.

| 設定例 / Profile | 意味 / Effect |
| --- | --- |
| `0,1,0,0,0,1,0` | 走行・給電・待ちを各秒で等価に評価。 / Equal weight per second for travel, charging and waiting. |
| `0,1,0,0,0,1,0,0` | 待ちの重みだけを0に変更。 / Set only the waiting weight to zero. |

不正な行は読み飛ばします。有効行がなければ `1,0,0,0,0,0,0,1` と `0,1,0,0,0,0,0,1` の2組を使います。単路の探索確率と通行規制は別に指定します。探索失敗時の処理は[経路観測と厳格モード](../../solver/route-observations.md)を参照してください。

Invalid rows are skipped. With no valid rows the two profiles are `1,0,0,0,0,0,0,1` and `0,1,0,0,0,0,0,1`. Specify routing probabilities separately from access restrictions. See [route observations and strict routing](../../solver/route-observations.md) for handling failed searches.

### キャッシュの再利用 / Cache reuse

既定は読込み有効・書込み無効です。ファイルがなければ保存済み経路なしで開始します。先頭行は探索器・形式・道路網・急速CSの通過設定を照合するための情報です。不一致ならファイル全体を棄却します。続く行は `count,type,[rank,]weight1,...,weight7,past,start,goal,start,...,goal` で、ランクは階層探索時のみ、待ちの重みは含みません。手書きせず、必要に応じて `FLAG_CACHE_ROUTING_WRITE` で生成してください。

Reading defaults to on and writing to off. A missing file starts the simulation without saved routes. A header mismatch in router, format, network or fast-station passage settings discards the file. Each row contains a count, type, optional hierarchy rank, seven route weights, previous node, start, goal and the full path including start and goal. The waiting weight is excluded. Generate the file with `FLAG_CACHE_ROUTING_WRITE` when needed. See the [cache reader and format](../../solver/RouteCacheFormat.cpp).

## 観測と拡張機能 / Monitors and optional modules

| 設定キー / Key | 既定 / Default | 入力順・用途 / Fields and purpose |
| --- | --- | --- |
| `TRAFFIC_COUNTER_FILE` | `trafficCounter.txt` | 断面交通量 / Point counter · `id,from,to,distance_m,interval_ms` |
| `LINK_FLOW_MONITOR_FILE` | `linkFlowMonitor.txt` | 方向別単路交通量 / Directed link flow · `id,from,to` |
| `INFLOW_MONITOR_FILE` | `inflowMonitor.txt` | 起点からの流入 / Origin inflow · `id,ODnode` |
| `CONVOY_MONITOR_FILE` | `convoyMonitor.txt` | 車列 / Convoy · `id,from,to` |
| `PEDESTRIAN_INFLOW_MONITOR_FILE` | `pedestrianInflowMonitor.txt` | 横断歩道への流入 / Pedestrian inflow · `id,node,border,crossingDirection` |
| `GENERATE_PEDESTRIAN_FILE` | `pedestrianGenerateTable.txt` | 歩行者発生 / Pedestrian demand · `node,border,crossingDirection,persons/h` |
| `TRAM_LINE_FILE` | `tramLine.txt` | 路面電車の経路 / Tram routes · `inSide,node,outSide` を経路順に反復 / repeat for all nodes in route order. |

観測器は定義のない種類には設置されません。種類ごとに一意の番号を使い、出力フラグも有効にします。断面交通量の距離は正なら上流端、負なら下流端からの距離です。車線端を避けて単路の内側を指定し、集計間隔には正の ms を指定します。

A missing monitor file installs no monitors of that kind. Assign unique IDs within each kind and enable the corresponding outputs. A positive counter distance is measured from the upstream end, a negative one from the downstream end. Choose a position strictly inside the section away from lane boundaries and a positive interval in ms.

断面交通量・方向別単路交通量・起点流入・車列の4種類では、同じ種類で `1` と `000001` は同じ ID です。種類が異なれば同じ番号を使えます。方向別単路交通量は同じ向きの単路に1台、起点流入は同じ起点に1台までです。逆方向の単路は別扱いです。これらの制約に違反すると、観測器の出力ファイルを開く前に両方の行番号とともに報告し、計算を中止します。同方向の単路に複数の断面感知器を置く場合は位置も変えてください。

For counters, directed link flow, origin inflow and convoy monitors, `1` and `000001` are the same ID within a kind. Different kinds may share a number. Install at most one link monitor per direction of a section and one inflow monitor per origin. The reverse direction is a separate site. Violations stop startup with both line numbers before any monitor output files are opened. Place counters on the same directed section at distinct positions.

第4列の距離（m）は単位記号なしの有限数で指定します。例えば `50` や `-10.5` は有効です。`50m`、`5 0`、`nan` などは、出力を無効にしていても起動時にエラーになります。距離の絶対値が単路長を超えると警告してその感知器を設置しません。0 m や単路の両端も読み込めますが、境界上では通過を検出できない場合があります。

Enter a finite distance in metres in column 4, for example `50` or `-10.5`. Values such as `50m`, `5 0` and `nan` stop startup even when output is disabled. An absolute distance beyond the section length produces a warning and skips that counter. Offsets at the endpoints, including 0 m, are accepted but may miss crossings.

`trafficCounter.txt` の第5列は、実際の計算刻みの正の整数倍（ms）にします。100 ms 刻みでは 30,000 ms は有効で、25,050 ms は無効です。50 ms 刻みならどちらも指定できます。明細・集計を両方とも無効にした場合も起動時に検査します。

Column 5 of `trafficCounter.txt` must be a positive integer multiple of the simulation step in ms. A 100 ms step accepts 30,000 ms and rejects 25,050 ms. A 50 ms step accepts both. Validation runs at startup even when both detail and summary output are disabled.

- `INCLUDE_PEDESTRIANS` を含むビルドだけが歩行者2表を使います。`border` は交差点の方向番号、`crossingDirection` は0か1です。各横断開始辺の発生量の初期値は100人/hです。 / Only builds with `INCLUDE_PEDESTRIANS` use the two pedestrian tables. Select a crosswalk by junction direction index and use crossing direction 0 or 1. Each departure edge starts at 100 persons/h.
- `INCLUDE_TRAMS` を含むビルドでは路線ごとに1行で軌道位置を指定します。`N` はなし、`L` は左、`C` は中央、`R` は右です。 / Builds with `INCLUDE_TRAMS` accept one line per route. Track positions are `N` for none, `L` for left, `C` for center and `R` for right.
