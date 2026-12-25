# EVの公称容量と利用可能容量 / Nominal and usable EV capacity

## 日本語

既存の `vehicleFamily.txt`（EVは16列または17列）の容量 [kWh] を公称値として保持する。公称値の一部だけを使う場合は、データディレクトリの `evBattery.txt`（`EV_BATTERY_FILE`）に車種IDと利用可能容量 [kWh] を指定する。

```text
# EV type, usable kWh
8-1,54
```

- ファイルまたは該当行を省略すると公称値を使う。登録済みのEV車種ごとに1行まで指定できる。コメントは `#` 以降。
- 両容量とも有限の正数、利用可能容量は公称値以下とする。Jへの換算でオーバーフローする値、未知の車種や重複行も初期化時に拒否する。
- 1 kWh = 3,600,000 J として倍精度で換算する。SoC 0〜100%は利用可能範囲全体を表す。電池残量、回生上限、充電目標、経路予測、走行出力はこの範囲に従う。`EV_ROUTING_RESERVE_SOC` は経路判定だけに使う。

公称60 kWhの車種に上の設定を適用すると、80%で43.2 kWh、満充電まで10.8 kWh、予備量10%で5.4 kWhとなる。20%から80%までは32.4 kWhで、電池側60 kW一定なら1,944秒を要する。数値は合成例で、劣化や温度による容量変化は推定しない。

## English

The existing EV capacity in either 16- or 17-field `vehicleFamily.txt` records remains the nominal rating in kWh. To use a smaller window, add the optional `evBattery.txt` (`EV_BATTERY_FILE`) in the data directory. Each row above pairs a registered EV type with its usable kWh. A missing file or omitted type uses the full nominal rating. Text after `#` is a comment.

Both capacities must be positive and finite in kWh and after conversion to joules. Usable capacity cannot exceed nominal. Unknown types and duplicate rows fail initialization. Conversion uses double precision at 3,600,000 J per kWh. SoC spans the usable window for initial energy, driving, regeneration, charging, routing and trip output. Only route feasibility applies `EV_ROUTING_RESERVE_SOC`.

For a synthetic 60 kWh rating with 54 kWh usable, 80% means 43.2 kWh with 10.8 kWh of headroom. A 10% routing reserve is 5.4 kWh. Charging from 20% to 80% requires 32.4 kWh or 1,944 s at a constant 60 kW delivered to the battery. The model does not infer ageing or temperature effects.
