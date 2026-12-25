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

## English

When EV generation is enabled, an optional `evAuxiliary.txt` in the scenario input directory can specify constant electrical loads. Existing 16- and 17-column EV records in `vehicleFamily.txt` retain their meanings.

Each row above gives a registered EV type ID or `default` followed by power in watts. The example sets 600 W for unmatched EVs, 200 W for type `8-1` and no auxiliary load for `8-2`.

- A type-specific row takes precedence over `default` regardless of order. If neither applies, the compatibility load is 2,000 W. An explicit zero disables the load.
- Use canonical EV IDs such as `8-1` and finite nonnegative power. Blank lines and text following `#` are ignored. Duplicate keys, unknown or non-EV types, invalid numbers and malformed rows stop initialization with a file and line diagnostic.
- Driving and road stops account for power [W] times step duration [s] once. Route estimates use the predicted duration of each section and junction. EVs queuing or charging at a station remain exempt from driving auxiliaries.

The compatibility load preserves 200 J per 100 ms. The 200 W example gives 20 J per 100 ms. These examples do not establish measured vehicle ratings.
