# EVを1台走らせる / Run one EV

[README](../../README.md) の手順で計算専用版をビルドし、リポジトリ直下から順番に実行します。新しい作業用ディレクトリに入力だけをコピーします。各例はシミュレーションの開始時点から独立に計算します。

Build the headless solver as described in the [README](../../README.md). Run the following blocks from the repository root in order. Each simulation starts at time zero with a fresh copy of the input files.

この例では初期SoCを抽選します。乱数の割り当て順はビルド構成でも変わるため、シード16は標準構成と路面電車・歩行者の両方を有効にした構成で充電・到着を確認した値です。容量が小さいため初期SoCが変わると途中で電欠になることがあります。

Initial SoC is sampled. Build options can change how random seeds are assigned. Seed 16 gives a charging stop and arrival in both the standard build and the build with trams and pedestrians enabled. With this small battery, a different initial SoC can lead to depletion on the road.

## 1. 充電して到着する / Charge and arrive

```bash
mkdir -p build/ev-demo/full
cp examples/EV01-SingleVehicle/*.txt build/ev-demo/full/
./build/solver/advmates-calc -d build/ev-demo/full/ -r 16 -t 250000 -s -m -L --gen-ev --no-generate-random-vehicle --no-cache-routing-read --no-cache-routing-write
```

`build/ev-demo/full/result/` を開きます。再実行時は `result2/` 以降の今回の出力を選んでください。`vehicleTrip.txt` はヘッダーなしです。IDを文字列として読み、同じ実行の `routeObservations.csv` の `vehicle_id` と照合します。

Open `build/ev-demo/full/result/`. For repeated runs choose the new output directory, such as `result2/`. Read IDs as strings from the headerless `vehicleTrip.txt`. Join on `vehicle_id` in `routeObservations.csv` from the same run.

| 確認先 / File | 期待する結果 | Expected result |
| --- | --- | --- |
| `routeObservations.csv` | `exited`、要求終点と退出先はいずれも `000010` | `exited`, both requested goal and actual exit are `000010` |
| `vehicleTrip.txt` | 19列。17列目は急速CS `000019`、18列目は最終SoC。例では約203秒で到着、約2.78 km、最終SoCは約54% | 19 fields. Field 17 is fast station `000019` and field 18 is final SoC. Expect about 203 s to arrival, 2.78 km and 54% SoC |
| `evAuxiliary.csv` | 基礎・空調の電力量の合計が補機消費量と一致。単位はJ | Base and HVAC energy sum to auxiliary demand in joules |
| `evVisits.csv` | 施設 `000019` の入庫時SOC、給電終了時SOC（0.8）、車両退出時SOCを区別 | Separate SOC on admission at `000019`, service end (0.8) and trip exit |

## 2. 走行中に終了する / Stop before arrival

```bash
mkdir -p build/ev-demo/short
cp examples/EV01-SingleVehicle/*.txt build/ev-demo/short/
./build/solver/advmates-calc -d build/ev-demo/short/ -r 16 -t 30000 -s -m -L --gen-ev --no-generate-random-vehicle --no-cache-routing-read --no-cache-routing-write
```

`build/ev-demo/short/result/` では `unfinished`、退出先は空欄です。`vehicleTrip.txt` はEVでも8列に短縮され、4列目の `******` は未到着を示します。7列目の終点は到着の証明には使えません。

In `build/ev-demo/short/result/` expect `unfinished` and a blank actual exit. Even an EV has only eight fields in `vehicleTrip.txt` here. Field 4 contains `******`. The destination in field 7 alone cannot establish arrival.

この2回の結果を使って、[到着と充電時間を集計](outputs.md)できます。

Use these two runs to [summarize arrivals and service times](outputs.md).

## 入力を変更する前に / Before changing the inputs

[シナリオ一式 / Scenario files](../../examples/EV01-SingleVehicle/)

[コマンドライン / CLI](cli.md) · [設定と既定値 / Settings and defaults](settings.md) · [入力ファイル / Input formats](inputs.md)

- `-d` は末尾に `/` を付けた入力ディレクトリ、`-r 16` は乱数シード、`-t` は終了時刻 [ms]。`-s` で時系列、`-m` で感知器・リンク・流入・車列の出力を抑え、`-L` でトリップを記録します。`--gen-ev` はCSも有効にするため `csList.txt` が必要です。最後の3オプションでランダム発生と経路キャッシュの読み書きを止めます。
- Pass a directory ending in `/` to `-d`. Use `-r 16` for the seed and `-t` for the end time [ms]. Use `-s` to suppress time series, `-m` to disable counter, link, inflow and convoy output and `-L` to record trips. `--gen-ev` also enables stations and requires `csList.txt`. The final three options disable random generation and route cache I/O.
- `fixedGenerateTable.txt` は時刻1,000 msに車種 `8-1` を起点0から終点10へ1台指定します。経由地は0個です。`init.txt` で1スレッドと経路・補機の観測を指定します。
- `fixedGenerateTable.txt` schedules one type `8-1` trip at 1,000 ms from node 0 to 10 with no mandatory waypoint. `init.txt` selects one thread and enables route and auxiliary observations.
- [公称容量と利用可能容量](../ev-battery.md)は0.45 kWhと0.40 kWhです。短い経路で充電を観測するための仮想車両です。[補機](../ev-auxiliary.md)は基礎200 Wと空調1,800 W、[充電](../ev-charging.md)は1口あたり交流60 kW・効率0.9、電池側54 kWです。[駆動・回生特性](../ev-drivetrain.md)は省略時の計算です。
- This synthetic EV uses [nominal and usable capacities](../ev-battery.md) of 0.45 and 0.40 kWh to demonstrate charging over a short route. [Auxiliary loads](../ev-auxiliary.md) are 200 W base and 1,800 W HVAC. [Charging](../ev-charging.md) supplies 60 kW AC per port at efficiency 0.9, or 54 kW at the battery. [Drive and regeneration](../ev-drivetrain.md) use the fallback model.
- `vehicleRoutingParam.txt` の `0,1,0,0,0,1,0,1` は走行・給電・待ち時間の重みを1にそろえます。待ち時間の適用条件は[充電先の選択](charging-routing.md)を参照してください。
- The row `0,1,0,0,0,1,0,1` in `vehicleRoutingParam.txt` gives driving, service and waiting times unit weights. See [station selection](charging-routing.md) for when waiting affects the ranking.

ビルドディレクトリの `ctest -R '^manual-ev$' --output-on-failure` でこの2例を一時ディレクトリに再現できます。

Run `ctest -R '^manual-ev$' --output-on-failure` from the build directory to reproduce both examples in temporary directories.
