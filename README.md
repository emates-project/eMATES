# eMATES

eMATESは交通流とエネルギーを一緒に解析するシミュレーターです。EVの走行・充電と、その間の交通状況を同じ道路網で調べられます。

eMATES simulates mobility and energy systems together. Use the same road network to study EV trips, charging and surrounding traffic.

## 利用マニュアル / User manual

| 目的 / Task | 参照先 / Guide |
| --- | --- |
| 最初の計算で充電と到着を確認する / Run an EV and verify its arrival | [EV 1台の実行例 / Single-EV quick start](doc/manual/quickstart.md) |
| 道路網・需要・観測の例を選ぶ / Choose a traffic scenario | [配布サンプル / Examples](examples/README.md) |
| 計算条件と既定値を確認する / Check options and defaults | [コマンドライン / CLI](doc/manual/cli.md) · [設定変数 / Settings](doc/manual/settings.md) |
| 入力データを作る / Prepare scenario files | [入力ファイルと列定義 / Input file formats](doc/manual/inputs.md) |
| CSの通過・費用・経路を設定する / Configure station passage and routing | [充電先の選択と旧設定の移行 / Station choice and migration](doc/manual/charging-routing.md) |
| EVを設定する / Configure EVs | [電池 / Battery](doc/ev-battery.md) · [駆動と回生 / Drivetrain](doc/ev-drivetrain.md) · [補機 / Auxiliary loads](doc/ev-auxiliary.md) · [充電 / Charging](doc/ev-charging.md) |
| 指定終点と退出先を比較する / Compare requested and actual destinations | [経路観測 / Route observations](solver/route-observations.md) |
| 到着・充電・待ち時間を集計する / Analyze arrivals, charging and queues | [出力形式と集計例 / Output formats and analysis](doc/manual/outputs.md) |
| 変更を検証する / Verify changes | [回帰試験とCI / Regression testing and CI](doc/ci.md) · [ビューアー試験 / Viewer tests](post/AdvMatesViewer/test/README.md) |

## 計算専用版のビルド / Headless build

Linux または WSL のリポジトリ直下で実行します。CMake、C++コンパイラ、OpenMP、zlibの開発環境を用意します。この手順では回帰試験用の Python 3.7 以上も必要です。GUIとAutoGLは不要です。

Start in the repository root on Linux or WSL. Install CMake, a C++ compiler, OpenMP and zlib development files. These instructions also require Python 3.7 or later for tests. The headless build runs without a GUI or AutoGL.

```bash
cmake -S . -B build -DPLATFORM=novis -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j4
```

[実行例 / Quick start](doc/manual/quickstart.md) で `./build/solver/advmates-calc` を使います。配布サンプルと掲載例を自動で確認するには、`build` 内で `ctest -L manual --output-on-failure` を実行します。全試験は `ctest --output-on-failure` です。[回帰試験の詳細](solver/test/README.md)

Use `./build/solver/advmates-calc` in the quick start. From `build`, run `ctest -L manual --output-on-failure` to verify the sample data and documented examples, or `ctest --output-on-failure` for the entire [regression suite](solver/test/README.md).

## 旧資料とライセンス / Earlier manuals and licensing

ADVENTURE_Mates / AdvMates をベースとしており、実行ファイルやソースに従来の名前が残っています。旧版のPDFは背景資料です。現行の入力形式とEV機能は上記のマニュアルを参照してください。

eMATES retains some names from ADVENTURE_Mates / AdvMates in executables and source paths. See the earlier PDFs for background and the guides above for current file formats and EV features.

[旧日本語版PDF](doc/AdvMates-manual-jp.pdf) · [Earlier English PDF](doc/AdvMates-manual-en.pdf)

eMATESプロジェクト独自のソースコードには [MIT License](LICENSE) が適用されます。派生部分や第三者のコードの条件は [NOTICE](NOTICE) と [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) を参照してください。

The original eMATES source code developed by the eMATES project is released
under the MIT License. See `LICENSE`.

This repository also contains third-party or derived components, including
ADVENTURE_Mates / AdvMates and AutoGL / ADVENTURE_Auto. These components are
not licensed under the MIT License. See `NOTICE` and `THIRD_PARTY_LICENSES.md`.
