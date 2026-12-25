# EVの補機電力 / EV auxiliary power

## 日本語

EV生成を有効にした計算では、シナリオの入力ディレクトリに任意の `evAuxiliary.txt` を置ける。既存の `vehicleFamily.txt` のEV用16列・17列は変更しない。

```text
# 車種IDまたはdefault, 補機電力 [W]
default,600
8-1,200
8-2,0
```

- 車種に対応する行があればその値を使う。省略時は `default`、それもなければ従来の2,000 Wを使う。行の順序は問わない。0 Wは負荷なしを明示する。
- 車種IDは登録済みEVの標準表記（例 `8-1`）を使う。電力は有限の非負数。空行と `#` 以降は読み飛ばす。重複キー、未登録・EV以外の車種、不正な数値・列数はファイル名と行番号を表示して計算開始前に拒否する。
- 走行と道路上の停止は補機電力 [W] × 刻み [s] を1回だけ計上する。経路の単路と交差点ではそれぞれ予測所要時間を使う。CSの待機列・充電中は引き続き走行時の補機負荷を課さない。

互換値2,000 Wは従来の200 J / 100 msに相当する。200 Wの例は100 ms当たり20 J。いずれも車種ごとの実測電力を保証する値ではない。

### 基礎負荷と冷暖房の分離

3列の行では基礎電力と冷暖房電力をそれぞれWで指定する。次の例は上の例と入れ替えて使う。

```text
# 車種IDまたはdefault, 基礎電力 [W], 冷暖房電力 [W]
default,200,800
8-1,200,0
8-2,600
```

ここでは既定の合計は1,000 W。8-1は冷暖房を切って基礎負荷200 Wだけを使い、8-2は合計600 Wを使う。車種別の行は既定行を丸ごと置き換える。2列と3列で同じキーを重複指定するとエラーになる。各成分と合計は有限かつ非負とする。外気温からの推定は行わず、どちらも一定負荷とする。

### 車両別の記録

`init.txt` に `FLAG_OUTPUT_EV_AUXILIARY=true` を追加すると、`result/evAuxiliary.csv` に退出時または計算終了時のEV別累計を記録する。既定は無効。経路観測・トリップの出力とは独立しており、従来の列は変わらない。

- `vehicle_id`、`vehicle_type`、`recorded_ms` は車両ID、車種、記録時刻（ms）。
- `mode=split` では `base_J` が基礎、`hvac_J` が冷暖房、`total_J` がその合計。`mode=combined` は2列または従来値で、合計を `base_J` に置き、`hvac_J` は0とする。実際の空調の使用有無はこのモードからは判定できない。
- `stopped_base_J` と `stopped_hvac_J` は車速ゼロのステップの内数。合計に加えない。いずれも道路上の需要 [J] で、回生との相殺や電池上下限を適用する前の値。Whに換算する場合は3,600で割る。

## English

When EV generation is enabled, an optional `evAuxiliary.txt` in the scenario input directory can specify constant electrical loads. Existing 16- and 17-column EV records in `vehicleFamily.txt` retain their meanings.

Each row above gives a registered EV type ID or `default` followed by power in watts. The example sets 600 W for unmatched EVs, 200 W for type `8-1` and no auxiliary load for `8-2`.

- A type-specific row takes precedence over `default` regardless of order. If neither applies, the compatibility load is 2,000 W. An explicit zero disables the load.
- Use canonical EV IDs such as `8-1` and finite nonnegative power. Blank lines and text following `#` are ignored. Duplicate keys, unknown or non-EV types, invalid numbers and malformed rows stop initialization with a file and line diagnostic.
- Driving and road stops account for power [W] times step duration [s] once. Route estimates use the predicted duration of each section and junction. EVs queuing or charging at a station remain exempt from driving auxiliaries.

The compatibility load preserves 200 J per 100 ms. The 200 W example gives 20 J per 100 ms. These examples do not establish measured vehicle ratings.

### Splitting baseline and HVAC power

Use the second example above in place of the first. A three-column row gives the key, baseline watts and HVAC watts. Both loads are constant. The example defaults to 200 + 800 = 1,000 W. Type `8-1` keeps its 200 W base with HVAC off. Type `8-2` uses 600 W combined. A type row replaces the entire default row. Repeating a key across both formats is an error. Each component and its sum must be finite and nonnegative. There is no temperature model.

### Per-EV output

With `FLAG_OUTPUT_EV_AUXILIARY=true` in `init.txt`, `result/evAuxiliary.csv` records cumulative demand at removal or simulation shutdown. This output defaults to off, is independent of route and trip output switches and preserves legacy columns.

- `vehicle_id`, `vehicle_type` and `recorded_ms` identify the EV, its type and the simulation time in milliseconds.
- With `mode=split`, `base_J` and `hvac_J` report baseline and conditioning energy. Their sum is `total_J`. For a two-column or legacy load, `mode=combined` assigns all energy to `base_J` and writes zero to `hvac_J`. This convention cannot establish whether HVAC was running.
- `stopped_base_J` and `stopped_hvac_J` are subsets for road steps ending at zero speed. Do not add them to the total. All energy columns report demand in joules before regeneration offsets or battery limits. Divide by 3,600 for Wh.
