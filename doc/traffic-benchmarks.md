# 交通モデルの計測 / Traffic measurements

[ビルド手順 / Build instructions](../README.md) · [回帰試験とCI / Regression testing and CI](ci.md)

計算専用版で試験を有効にしてビルドし、ビルドディレクトリから次を実行します。各試験は一時ディレクトリで固定需要を1スレッドで計算し、対応する `solver/*-benchmark.json` を上書きします。比較前に版、ビルド設定と JSON を一緒に保存してください。

Build the headless solver with tests enabled and run these commands in the build directory. Each test uses fixed demand in an isolated temporary directory with one thread and overwrites its own `solver/*-benchmark.json`. Archive the revision, build options and JSON together before comparing runs.

```sh
ctest -N -L '^measurement$'
ctest -j2 -L '^measurement$' --output-on-failure
```

成功は計測が成立し、各試験の整合性検査を通ったことを示します。流率、波の速度、黄での通過台数には合否範囲を設定していません。斜め合流の回帰条件では、車体の重なり、制動限界超過、移動制限の発動を許容しません。実測データとの校正には同じ測定位置、需要、現示、車種、時間窓が必要です。短い観測窓から換算した台/時は、需要や上流で制限されることがあります。

A pass means that the measurements and their consistency checks completed. No acceptance bands are set for flow, wave speeds or yellow crossings. The oblique merge regression requires zero body overlaps, braking-limit exceedances and clipped motion ticks. Match detector locations, demand, phases, vehicle types and windows before field calibration. Hourly rates extrapolated from brief windows may be constrained by demand or by upstream flow.

## 流入と信号放流 / Admission and discharge

- [flow-benchmark](../solver/test/flow_benchmark.py) は制限40、60、80 km/hの単車線で、0.5秒間隔の32台を赤信号に並ばせ、175秒で青にします。発地への実流入と停止線の1 cm上流での通過について先頭4台を除き、残り27車頭時間から1車線当たりの流率を求めます。発生待ちは予定と実流入の時刻差です。
- On one lane at 40, 60 and 80 km/h, request 32 vehicles 0.5 s apart and release the queue at 175 s. Discard the first four vehicles at each measurement point. Use the next 27 headways for admission and discharge measured 1 cm before the stop line. Origin delay uses scheduled and actual admission times.
- 速度0.1 m/s未満を停止とし、青直前まで続く停止の開始と青後の再発進で車体中心位置を時刻に対して回帰します。観測は100 ms刻みで、負の速度は上流方向です。
- Fit centre position against time at the beginning of the last continuous stop before green and again at restart. Sample every 100 ms. Speeds below 0.1 m/s count as stopped. Negative wave speed points upstream.

- 別途 `ctest -R '^driver-headway$' --output-on-failure` で、[2車線各8台の赤待ち車列](../solver/test/headway_variation.py)の発進時刻と停止線通過時刻を調べます。同じ刻みでの2車線同時通過、個別の発進反応、車体重なりを検査します。短い青と黄を設けた試験では、希望車頭時間のばらつきと発進遅れを独立に切り替え、前端の越線を青・黄・次の青に分けて計数します。車体中心の検出時刻と区別します。結果 JSON は生成しません。
- Run `ctest -R '^driver-headway$' --output-on-failure` separately to compare start and passage times for [two queues of eight vehicles each](../solver/test/headway_variation.py). This checks simultaneous crossings within a tick, individual reaction delays and body overlap. A short green and yellow test varies headway and restart delay independently. It counts front crossings on green, yellow and the next green separately from centre passage at the detector. It writes no JSON.

## 合分流と経路選択 / Merge, diverge and route choice

- [network-benchmark](../solver/test/network_benchmark.py) は無信号合流と1 km下流の信号分岐の各10 m下流で数えます。合流は60秒以上180秒未満、分岐は青開始10秒後の190秒以上250秒未満です。従道路の初回通過と分担率、分岐の方向別台数と実退出先を確認します。
- Count vehicles 10 m beyond a priority merge and beyond a signalised diverge 1 km downstream. Use [60, 180) s for the merge and [190, 250) s for the diverge, starting 10 s after green. Record the first side entry, movement shares and actual exits.
- 別の二経路網で距離だけに重みを付け、短い枝の候補採択確率を0、0.5、1とした各40台の実経路を測ります。採択確率と経路分担率は別の指標です。
- On a separate two-path network, use distance alone and measure 40 actual paths per short-branch eligibility probability of 0, 0.5 and 1. Eligibility and observed route share are distinct.

## 交差点と車体の干渉 / Junctions and body interactions

- [right-turn-benchmark](../solver/test/right_turn_benchmark.py) は東西を常時青、右折需要1,800台/時とし、対向需要0、600、900台/時で比較します。多車線と各方向1車線を同じ需要で測ります。対向900台/時のシード1では右折側だけ1車線にした条件と、各方向1車線で対向側の40 m地点に常時青の接続点を置いた条件も測ります。200秒以上1,000秒未満に60 m下流の検知器を通過した台数を4.5倍して流率に換算します。指定右折を逃した直進通過と、終了までに確認できた誤退出を分けます。全終了状態と失敗理由は初期200秒も含みます。未記録の要求を正常退出に含めません。
- With continuous east–west green and 1,800 right-turn requests per hour, compare opposing demands of 0, 600 and 900 veh/h. Use matched inputs on multilane and single-lane approaches. At 900 veh/h with seed 1, also test a single lane on the turning side only and a single-lane network with a green two-arm node 40 m upstream on the opposing side. Multiply counts from detectors 60 m downstream in [200, 1000) s by 4.5. Separate missed-turn passages from unintended exits confirmed by the end. Outcome and failure totals include warm-up. Requests without records do not count as successful trips.
- [interaction-benchmark](../solver/test/interaction_benchmark.py) はData1で各方向900台/時、600秒間を対象に、既定と右折矢印の後に黄3秒を追加した条件を比較します。全赤は5秒を維持し、周期は140秒から146秒に変わります。発地直後を含め、長方形の車体の全分離軸で5 cmを超えて重なる組を初回位置別に計上します。減速度5.05 m/s²超は車両単位です。指定先への到着時間は予定発生から測り、未達を600秒時点で打ち切ります。
- On Data1, use 900 veh/h per approach for 600 s. Add 3 s yellow after each turn arrow while retaining 5 s all-red, extending the cycle from 140 to 146 s. Count each pair once by first site when oriented rectangles overlap by more than 5 cm on every separating axis, including near the origin. Count vehicles exceeding 5.05 m/s² deceleration. Measure from scheduled departure to the requested exit and censor unsuccessful trips at the horizon.
- [yellow-benchmark](../solver/test/yellow_benchmark.py) は80 km/hの直進路で24台を2.8秒間隔で発生させ、55.3秒からの黄2.4秒と10秒を決定論とロジットで比較します。車両前端の初回越線を現示別に分類し、黄後半の通過、移動制限を受けた車両、最大減速度も記録します。標準はシード1です。スクリプトの `--seeds` で複数指定できます。
- Request 24 through vehicles 2.8 s apart on an 80 km/h approach. Compare 2.4 and 10 s yellows beginning at 55.3 s with deterministic and logit decisions. Classify first front crossings by phase, including the latter half of yellow. Record motion limits and peak deceleration. The script defaults to seed 1 and supports multiple seeds via `--seeds`.

### 黄と再発進の感度試験 / Yellow and restart sensitivity

`yellow_benchmark.py` に次のオプションを付け、同じシードの標準試験と比較できます。各時定数は秒単位です。例の値は感度試験用です。実測値に合わせるときは、青開始から先頭の発進までの時間、青中の車頭時間、黄開始時の前端位置・速度と停止選択を別々に比較してください。反応時間を長くすると黄の判断距離が伸び、同じ位置・速度なら通過確率が上がります。発進遅れは停止後の青に適用します。

Pass these options to `yellow_benchmark.py` and compare against a baseline with the same seeds. The timing parameters use seconds. These are example sensitivity settings. Fit first departure after green, discharge headways and stop choices by front position and speed at yellow onset separately. A longer reaction time increases the yellow decision distance and hence the probability of going at a given distance and speed. Restart delay applies to a stopped leader on green.

```text
--seeds 131 132 --reaction-time 1.1 --headway-spread 0.14 --start-delay 0.3 --clearance
```

## 共有出口での合流 / Merging into a shared exit

[merge-benchmark](../solver/test/merge_benchmark.py) は、T字路に2方向から入る車両の発生時刻を前後させ、出口を分けた対照と16台の連続流も測ります。車両中心の交差点進入・流出時刻と流出間隔は ms、連続流の最初から最後までの流率は台/時です。各車の制動限界超過、矩形車体が重なった車両ペア、移動制限が働いた刻みを区別します。制限と距離が一致する仮想先行車を全て記録し、一致しない場合は unmatched とします。記録は試験ドライバーに限定します。

The benchmark varies relative release times at a T-junction, with separate exits as a control and a 16-vehicle stream. It reports centre entry, discharge and headways in ms. Stream flow in vehicles/hour spans the first to last departure. It counts vehicles exceeding their braking limit, overlapping body pairs and clipped motion ticks separately. All virtual leaders matching a binding distance are reported together, or unmatched if none match. Only the test driver records these observations.

合流試験は `short` にも登録し、PRごとに実行します。斜め合流条件（aligned）は8秒時点で2台を単路上に置き、以降は位置・速度に介入しません。出口が同じ場合の事前減速、制動限界と重なり、別車線の場合に不要な減速予告がないことを検査します。

The merge benchmark also runs in the `short` suite on each pull request. The oblique merge case (aligned) sets the two approaching vehicles once at 8 s. The solver then runs freely. It checks for advance braking at a shared exit, clipping, braking limits and overlap, and rejects a merge cue on separate exits.
