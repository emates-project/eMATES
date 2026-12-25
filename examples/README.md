# サンプルの選び方 / Choosing a sample

`advmates-calc` の `-d` には、各フォルダーを複製し、末尾に `/` を付けたパスを渡します。出力は複製先の `result/`、同名があれば `result2/` 以降に保存されます。サンプルの時間はミリ秒、発生率は台/時です。

Copy the chosen folder and pass the copy's path with a trailing `/` to `advmates-calc -d`. Each run writes into the copy under `result/`, then `result2/` and so on. Times are in milliseconds and demand rates are in vehicles per hour.

| データ / Data | 確認する内容 | What to inspect |
| --- | --- | --- |
| [Data1](Data1/) | 道路網と信号の最小構成 | A road network with signals |
| [Data2](Data2/) | 交差点の個別指定と車種 | Intersection overrides and vehicle types |
| [Data3](Data3/) | ODグループ、発生表、経由地、無信号交差点 | OD groups, demand tables, waypoints and unsignalized junctions |
| [Data4](Data4/) | 車種別の通行規制、周回経路と観測器 | Vehicle restrictions, a loop route and monitoring |
| [Data5](Data5/) | 四方向の交通量、流入、車列、リンク交通量 | Four approaches with traffic, inflow, convoy and link monitors |
| [Data6](Data6/) | 速度規制とリンク交通量 | Speed limits and link counts |
| [Data7](Data7/) | 地図エディターのデータ | Map editor data |
| [Data8](Data8/) | 車種、発生表、OD除外 | Vehicle types, specified demand and OD exclusions |
| [DataPT1](DataPT1/) | 路面電車と歩行者 | Trams and pedestrians |
| [EV01-SingleVehicle](EV01-SingleVehicle/) | [急速充電と到着の実行例](../doc/manual/quickstart.md) | [One EV visiting a fast station](../doc/manual/quickstart.md) |

## 回帰試験 / Regression test

`-DBUILD_TESTING=ON` でビルドし、ビルドディレクトリで `ctest -R '^manual-samples$' --output-on-failure` を実行します。試験は一時コピーを使い、乱数シード1、1スレッド、経路キャッシュなしで Data1〜8 を120秒ずつ計算します。車両の記録、入力エラー、観測ファイルを確認します。Data3・4 では経路探索を厳格モードにし、固定発生だけの追加試験で車種 `2-3` が指定終点 `000008` に到着することを確認します。通常の終了時刻には走行中の車両もいます。

Build with `-DBUILD_TESTING=ON` and run `ctest -R '^manual-samples$' --output-on-failure` in the build directory. The test simulates 120 seconds of Data1–8 in temporary copies with seed 1, one thread and no route cache. It checks trips, input diagnostics and monitor files. For Data3 and Data4 it enables strict routing and also isolates fixed demand to check that type `2-3` reaches `000008`. Some trips can still be in progress at the usual time limit.

DataPT1 には `-DINCLUDE_TRAMS=ON` が必要です。さらに `-DINCLUDE_PEDESTRIANS=ON` で歩行者の流入も記録できます。同じ試験で路面電車の2車種の到着を確認し、歩行者対応時には観測ファイルも確認します。Data5・DataPT1 の `#invalid` の行は不正入力を説明するコメントです。

DataPT1 requires `-DINCLUDE_TRAMS=ON`. Add `-DINCLUDE_PEDESTRIANS=ON` for pedestrian inflow. The same test checks arrivals of both tram types and, when enabled, pedestrian monitor files. Lines marked `#invalid` in Data5 and DataPT1 are commented examples of rejected inputs.
