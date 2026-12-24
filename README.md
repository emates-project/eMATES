# eMATES

eMATES is a simulation and analysis toolkit for integrated energy and mobility systems.

eMATES is based on the ADVENTURE_Mates / AdvMates codebase. Some executable
names, source paths, and documents may still use `ADVENTURE_Mates`, `AdvMates`,
or `advmates` for compatibility.

## Build

Calculation-only build without AutoGL / GUI dependencies:

```bash
cmake -S . -B build -DPLATFORM=novis -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

Main executable:

```bash
./build/solver/advmates-calc
```

## 急速充電施設の通過設定 / Fast-station passage

`csList.txt` の行ごとに、急速CSで充電しない車両の通過条件を指定できます。従来の3列は `AUTO` と同じです。従来の固定加算は廃止したため、同じ入力でも経路選択が変わる場合があります。

Set the through policy for each fast station in `csList.txt`. Three-column rows use `AUTO`. Removing the former fixed penalty can change routes even with unchanged input.

| 入力例 / Example row | 動作 / Effect |
| --- | --- |
| `19,2,60` | 行き止まり型は通過禁止、他は追加費用ゼロ / Block dead-end sites, otherwise allow passage at zero extra cost |
| `19,2,60,FORBID` | 施設内を抜け道に使えない / No through traffic |
| `19,2,60,ALLOW` | 道路に併設、追加費用ゼロ / Allow passage at zero extra cost |
| `19,2,60,ALLOW,30,45` | 通過1回に距離30 m・時間45秒相当の費用 / Add the weighted equivalent of 30 m and 45 s per pass |

先頭3列は施設ID、収容台数、定格出力（kW）。4列目は `AUTO`・`ALLOW`・`FORBID` のいずれかです。5・6列目は両方を省略するか、有限の非負値で指定します。通過禁止の施設では両方とも0とします。普通CSは終点用なので既定値だけを受け付けます。

The first three columns are station ID, capacity and rated power (kW). Column 4 accepts `AUTO`, `ALLOW` or `FORBID`. Omit columns 5 and 6 together or supply two finite nonnegative values. Both must be zero if passage is forbidden. Normal stations are destinations and accept only the defaults.

`AUTO` は急速CSの隣接交差点の一方が道路の端（接続先が1つ）なら行き止まり型と判定します。道路端に近い通過型施設には `ALLOW` を指定できます。通過の指定は充電時の折り返し動作を変更しません。

`AUTO` uses the existing dead-end classification when either neighbor of the fast station has only one connection. Use `ALLOW` for a through road near an endpoint. The policy leaves the turnaround for charging vehicles unchanged.

通過費用は `追加距離 × DISTANCE + 追加秒数 × TIME` です。両重みは車両別の `vehicleRoutingParam.txt` の1・2列目です。実際の走行距離や時刻は増えません。通常車・非充電EVには同じ規則を適用します。単なる経由地指定は通過扱いです。選択された充電先での入出庫と最終到着は除外し、道路の通行規制は引き続き適用します。

Pass cost is `extra metres × DISTANCE + extra seconds × TIME`, using columns 1 and 2 of the vehicle's routing profile. The cost changes route choice without adding simulated distance or elapsed time. The rule applies to regular vehicles and EVs alike, including unserved waypoints. A selected charging visit and a final arrival are exempt. Road restrictions still apply.

## License

The original eMATES source code developed by the eMATES project is released
under the MIT License. See `LICENSE`.

This repository also contains third-party or derived components, including
ADVENTURE_Mates / AdvMates and AutoGL / ADVENTURE_Auto. These components are
not licensed under the MIT License. See `NOTICE` and `THIRD_PARTY_LICENSES.md`.
