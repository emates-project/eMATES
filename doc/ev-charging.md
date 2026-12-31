# 充電電力の基準と変換損失 / Charging power basis and conversion loss

## 日本語

普通・急速CSの `csList.txt` に任意の2列を追加できる。列の順序は施設ID、同時充電台数、1台あたり定格 [kW]、通過条件、追加距離 [m]、追加時間 [s]、電力基準、交流入力から電池までの総合効率η。

```text
# id,ports,kW,policy,metres,seconds,basis,efficiency
19,2,60,AUTO,0,0,AC,0.9
3,1,5,AUTO,0,0,BATTERY,0.8
```

- 従来の3・4・6列は `BATTERY,1` 相当。7・8列目を使う場合は両方指定する。普通CSの4〜6列目は `AUTO,0,0`。効率は有限かつ 0 < η ≤ 1 とする。
- 定格と制御上限は同じ基準を使う。上限適用後の1台あたり電力を P とすると、電池側は `AC` で P × η、`BATTERY` で P。上例の1台あたりの電池側電力は順に54、5 kW。実充電、所要時間、待ち時間、経路予測で共用する。
- [車種別受電上限](manual/charging-routing.md) がある場合は、電池側電力と車両側の上限の小さい方を使い、区間の境界で刻みを分割する。各区間の電池増分は、電池側電力 [kW] × 刻み [ms] と、[利用可能容量](ev-battery.md) に対する目標（既定80%）までの不足量 [J] の小さい方。目標以上では0。従来入力でも最終刻みの目標超過を防ぐため、充電後の残量が従来よりわずかに低くなる場合がある。
- 電池が実際に受け入れた増分をηで割って交流入力を求め、差を変換損失とする。未使用分は損失に含めない。充電損失は走行電費に加算しない。

## English

Both station types accept optional columns 7–8 in `csList.txt`. Supply both after the existing six columns. Normal stations require `AUTO,0,0` in columns 4–6. The basis is `AC` or `BATTERY`, with finite end-to-end AC-to-battery efficiency 0 < η ≤ 1. Existing 3-, 4- and 6-field rows imply `BATTERY,1`.

The rating and commanded limit use the same basis per vehicle. After applying the cap, multiply AC power by η once. A battery-side rating already specifies delivered power. The examples above deliver 54 and 5 kW per vehicle. Charging, duration estimates, queue forecasts and route predictions use this same power.

If a [vehicle acceptance curve](manual/charging-routing.md) is set, cap battery power at the vehicle limit and split each step at the SoC breakpoints. Each interval offers battery kW × milliseconds in joules. Delivery stops at the chosen target, by default 80% of [usable capacity](ev-battery.md), including a partial final step. This also removes final-step overshoot for legacy inputs. Divide actual accepted energy by η to obtain AC input. Only the difference is a conversion loss. Unused power and driving consumption are accounted for separately.

| 交流10 kW・1秒・η=0.9 / 10 kW AC for 1 s at η=0.9 | 交流入力 / AC [J] | 電池増分 / Battery [J] | 損失 / Loss [J] |
| --- | ---: | ---: | ---: |
| 全刻み / Full step | 10,000 | 9,000 | 1,000 |
| 残り4,500 J / 4,500 J to target | 5,000 | 4,500 | 500 |
| 目標到達済み / Already at target | 0 | 0 | 0 |

## 測定点 / Measurement points

`VehicleEV::lastChargingEnergy()` は直近の充電処理1回分。集計時は各処理後に1回だけ読む。`chargingValue()` と施設の `instantaneousCharge()` は電池側 [J] を維持する。施設の配電・時系列出力は本設定の対象外。

Read `VehicleEV::lastChargingEnergy()` once per applied charging step. The last record persists between calls. `chargingValue()` and station `instantaneousCharge()` retain battery joules. Site allocation and time-series output are separate concerns.

普通・急速CSの `instantaneousCharge()` は、当該ステップに全車の電池が受け入れた電力量の合計 [J] です。無車両時や給電停止時は 0 J です。シミュレータは各ステップの完了時にこの値を `integratedCharge()` [J] に一度だけ加算します。交流側の変換損失や未使用の出力枠はどちらにも含みません。

At normal and fast stations, `instantaneousCharge()` sums the energy accepted by all batteries in this step [J]. It is zero when no EV is present or power is off. The simulator adds this value once to `integratedCharge()` [J] at the end of each completed step. Neither counter includes conversion losses or unused power capacity.

| 対象 / Quantity | J | Wh |
| --- | --- | --- |
| 交流入力 / AC input | `inputJ` | `inputWh()` |
| 電池増分 / Battery gain | `batteryJ` | `batteryWh()` |
| 変換損失 / Conversion loss | `lossJ` | `lossWh()` |
