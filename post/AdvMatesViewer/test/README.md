# ビューアーの回帰試験 / Viewer regression tests

`resultTimeLine.rtl` は車両、信号の順に両方のヘッダーが必要です。各時刻に明示した0件は有効です。件数・列・時刻番号・終端を検証し、失敗時は元の圧縮時系列を読み直します。変換済みファイルは保持されます。元のデータが揃っていれば再変換で置き換えられます。

`resultTimeLine.rtl` requires vehicle and signal headers in that order. Frames with explicit zero counts are valid. The reader checks counts, columns, step numbers and end of file before updating the model. On failure it retries the original compressed snapshots and keeps the converted file. Reconvert from complete snapshots to replace it.

旧形式の `20` と現行の `2-0` は同一の車種です。`2-10` と `3-0` は区別し、一意に表せる場合だけ変換時に旧形式を使います。形状は `vehicleShape_2-0.txt`、`vehicleShape_20.txt`、`vehicleShape_default.txt` の順で探します。未知の車種はIDを保持し、既定の形状を使用します。

Legacy `20` and current `2-0` refer to the same family. Conversion keeps `2-10` distinct from `3-0` and writes legacy numbers only where unambiguous. Shape lookup tries `vehicleShape_2-0.txt`, then `vehicleShape_20.txt`, then `vehicleShape_default.txt`. Unknown families retain their IDs and use the default shape.

Java APIで車種IDを直接扱うコードは、配列の型を `int` から `long` に変更し、`VehicleFamilyId` で文字列との変換を行って再コンパイルしてください。

Java API clients need to recompile, use `long` in place of `int` for family keys, and use `VehicleFamilyId` for conversion to and from text.

車両ブロックが書込みしきい値の直前・一致・直後になる入力を生成し、信号ブロックの位置と再読込後の台数、ID、座標、信号現示を照合します。

Vehicle blocks just below, exactly at and just above the flush threshold check signal block placement and the reloaded counts, IDs, coordinates and signal state.

JDK 11 以上を利用できる環境で、リポジトリ直下の CMake に `-DBUILD_TESTING=ON` を指定してください。ビルドディレクトリで `ctest -L viewer --output-on-failure` を実行します。JDK が見つからない場合は登録されません。

Configure the root project with `-DBUILD_TESTING=ON` and JDK 11 or later on the path. In the build directory run `ctest -L viewer --output-on-failure`. Without a JDK, CMake skips registration.

`viewer-timeline` は毎回、専用ディレクトリに実装と試験をコンパイルし、車両・信号の圧縮時系列を作成します。GUIやOpenGLは使用しません。変換時の読込み・書込み・クローズの失敗、中止、空の出力を再現し、既存の `resultTimeLine.rtl` の全バイトと初回失敗時のファイル不在を確認します。

`viewer-timeline` compiles the reader and tests into a fresh directory and creates compressed vehicle and signal snapshots. It runs without a GUI or OpenGL. It checks byte-for-byte preservation of `resultTimeLine.rtl` and absence on first-run failure across read, write and close errors, cancellation and empty output.
