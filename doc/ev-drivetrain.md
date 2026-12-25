# EVの駆動効率と回生制限 / EV drivetrain efficiency and regenerative limits

## 日本語

データディレクトリの `evDrivetrain.txt`（`EV_DRIVETRAIN_FILE`）に、登録したEV車種ごとの特性を記載する。ファイル、車種、個別の特性を省略できる。実車用の表は同梱していない。

| 特性 | 値 | 省略時 |
| --- | --- | --- |
| `DRIVE` | 電池から車輪への効率 (0, 1] | `vehicleFamily.txt` の一定効率 (0, 1] |
| `REGEN` | 負の車輪仕事を電力に変換する効率 [0, 1] | 加速度の絶対値 a [m/s²] に対し exp(−0.0411 / a)。a = 0 なら0 |
| `LIMIT` | 補機相殺前の電気側回生電力上限 [kW]、0以上 | 電力上限なし。電池残量の上下限は常に適用 |

以下は入力例を示す合成表。36 km/h、車輪仕事率の絶対値10 kWでは回生効率0.6、上限5 kWとなる。100 ms間に車輪仕事が−1,000 Jなら、変換後600 Jから100 Jが抑制される。補機が2 kWなら200 Jを補機に回し、電池の空き容量が十分なとき300 Jを蓄える。

```text
# EV type,quantity,speed_km_h,absolute_wheel_kW,SoC,value,source
8-1,DRIVE,0,0,0,0.9,synthetic-example
8-1,REGEN,0,0,0,0.4,synthetic-example
8-1,REGEN,0,20,0,0.6,synthetic-example
8-1,REGEN,72,0,0,0.6,synthetic-example
8-1,REGEN,72,20,0,0.8,synthetic-example
8-1,LIMIT,0,0,0,5,synthetic-example
```

- 軸は車速 [km/h]、車輪仕事の絶対値 [J] ÷ 刻み [ms] で求めた仕事率 [kW]、刻み開始時の[利用可能容量](ev-battery.md)基準のSoC [0, 1]。車速と仕事率は非負。数値はすべて有限とする。
- 車種・特性ごとに各軸の全組合せを1回ずつ指定する。順序は任意。軸ごとに線形補間し、範囲外は両端の値に固定する。1点だけの軸は定数となる。重複・欠損・範囲違反は初期化エラー。
- 最終列は測定資料・試験条件・版を特定できる出典IDとし、同一の表内で統一する。空欄、カンマ、コメント開始文字 `#` は使えない。出典の妥当性は利用者が確認する。
- 走行時は正の車輪仕事を駆動効率で割る。負仕事は絶対値に回生効率を掛け、上限 [kW] × 刻み [ms] で制限する。補機を一度相殺した後、電池残量を0〜利用可能容量に収める。停車中の車輪仕事は0。[CS充電効率](ev-charging.md)はこの計算から独立している。
- 単路・交差点は等速と仮定し、進入時の予測SoCで各区間を1回評価する。区間内でのSoC変化は次の区間から反映する。回生効率表があれば、車輪仕事が負になる等速降坂でも回生できる。予測処理は車両の実績を変更しない。

## English

The optional `evDrivetrain.txt` (`EV_DRIVETRAIN_FILE`) in the data directory contains seven fields per row as shown above. The examples are synthetic. No real-vehicle map is bundled. Each registered EV type can omit any of the following quantities independently.

| Quantity | Value | Default |
| --- | --- | --- |
| `DRIVE` | Battery-to-wheel efficiency (0, 1] | Constant efficiency in `vehicleFamily.txt`, also in (0, 1] |
| `REGEN` | Wheel-to-electrical efficiency [0, 1] | exp(−0.0411 / a) for absolute acceleration a in m/s², zero when a = 0 |
| `LIMIT` | Nonnegative electrical recovery cap [kW] before auxiliaries | No power cap. Battery bounds still apply. |

The axes are speed [km/h], absolute wheel work [J] divided by duration [ms] to obtain wheel power [kW], and initial step SoC [0, 1] on the [usable window](ev-battery.md). Speed and power must be nonnegative. All numbers must be finite. Supply every combination of knots exactly once for each type and quantity in any order. Interpolation is linear along each axis. Values outside the grid clamp to the nearest endpoint. A singleton axis is constant. Incomplete, duplicated or invalid grids fail initialization.

The last field must identify one source per table. Use a measurement reference, conditions and revision that can be traced to the original data. Blank IDs, commas and the comment marker `#` are excluded. The user must verify the evidence behind each source.

Divide positive wheel work by drive efficiency. For negative work multiply its magnitude by recovery efficiency and cap the result at limit [kW] × duration [ms]. Offset auxiliary demand once, then apply battery bounds once. At rest wheel work is zero. [Station charging](ev-charging.md) has its own efficiency.

The example yields 60% recovery at 36 km/h and 10 kW of braking. A −1,000 J step lasting 100 ms converts 600 J and curtails 100 J at the 5 kW cap. With 2 kW auxiliaries, 200 J supply those auxiliaries and up to 300 J enter the battery.

Route forecasts use constant speed and the projected entry SoC once per section or crossing. Changes to SoC affect the next leg. A recovery table permits steady downhill recovery on negative work. These forecasts leave the actual vehicle records untouched.

## 検証と計測 / Validation and measurements

`lastDrivingEnergy()` は直近の走行処理1回分 [J]。電池の実増減・上限超過・不足には同じ処理の `BatteryChange` を使う。下表の各内数を重ねて加算しない。

Read `lastDrivingEnergy()` for the last road step [J] and the corresponding `BatteryChange` for committed gain, overflow and deficit. Subsets below are already included in the balance.

| API | 意味 / Meaning |
| --- | --- |
| `wheelJ` | 符号付き車輪仕事 / signed wheel work |
| `propulsionJ` | 駆動に必要な電池エネルギー / propulsion demand |
| `convertedJ`, `limitedJ()`, `recoveredJ` | 変換後、抑制分、電力制限後 / converted, curtailed, after cap |
| `auxiliaryJ`, `auxiliaryFromRegenJ()` | 補機需要と回生からの供給分 / total auxiliary demand and recovered share |
| `deltaJ`, `rejectedJ`, `unmetJ` | 電池の実増減、上限超過、下限不足 / signed battery change, overflow and deficit |

```text
deltaJ = recoveredJ - propulsionJ - auxiliaryJ - rejectedJ + unmetJ
```

[共通試験](../solver/test/README.md)の合成表は補間・単位・収支の検証用。実車向けの表を採用する前に、較正に使わない速度履歴と実測電力量を用い、速度帯別の誤差と従来式との差を報告する。

The [regression tests](../solver/test/README.md) use synthetic tables to verify interpolation, units and energy balance. Before adopting real-vehicle tables, compare with measured energy on a speed trace held out from calibration. Report errors and differences from the legacy equations by speed band.
