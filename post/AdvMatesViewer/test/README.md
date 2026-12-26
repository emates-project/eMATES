# ビューアーの回帰試験 / Viewer regression tests

車両ブロックが書込みしきい値の直前・一致・直後になる入力を生成し、信号ブロックの位置と再読込後の台数、ID、座標、信号現示を照合します。

Vehicle blocks just below, exactly at and just above the flush threshold check signal block placement and the reloaded counts, IDs, coordinates and signal state.

JDK 11 以上を利用できる環境で、リポジトリ直下の CMake に `-DBUILD_TESTING=ON` を指定してください。ビルドディレクトリで `ctest -L viewer --output-on-failure` を実行します。JDK が見つからない場合は登録されません。

Configure the root project with `-DBUILD_TESTING=ON` and JDK 11 or later on the path. In the build directory run `ctest -L viewer --output-on-failure`. Without a JDK, CMake skips registration.

`viewer-timeline` は毎回、専用ディレクトリに実装と試験をコンパイルし、車両・信号の圧縮時系列を作成します。GUIやOpenGLは使用しません。変換時の読込み・書込み・クローズの失敗、中止、空の出力を再現し、既存の `resultTimeLine.rtl` の全バイトと初回失敗時のファイル不在を確認します。

`viewer-timeline` compiles the reader and tests into a fresh directory and creates compressed vehicle and signal snapshots. It runs without a GUI or OpenGL. It checks byte-for-byte preservation of `resultTimeLine.rtl` and absence on first-run failure across read, write and close errors, cancellation and empty output.
