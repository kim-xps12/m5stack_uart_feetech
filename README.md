## Overview

M5Stack Core2 または AtomS3 Lite から、FEETECH のシリアルバスサーボ（1 本の信号線に複数台をつなぎ、ID で区別するサーボ）を動かします。ボードの PORT.A に半二重の IF 基板（ボードの送信線と受信線を、サーボの 1 本の信号線につなぐ基板）をつなぎ、その先にサーボをつなぎます。

| プログラム | ファイル | 内容 |
|---|---|---|
| 動作デモ | `src/main.cpp` | 各サーボを -180° と 180° の間で 90° ずつ往復させ（0°、90°、180°、90°、0°、-90°、-180°、-90°、0° …）、2.5 秒ごとに読んだ位置を出力する。ボタン A（AtomS3 Lite は本体のボタン）を押すと動き始め、もう一度押すと止まる。動いている間は LED が緑で点滅し、止まっている間は緑で点灯する。起動時は止まっている。起動後の最初の移動は、そのときの位置から 0° まで。止めた後にもう一度押すと、続きの角度から動く |
| probe | `src/probe/probe.cpp` | サーボを探し、STS と HLS のどちらの指令の形式で動くかを調べる。初めて使う型番のサーボに使う |

実機での試験は M5Stack AtomS3 Lite だけで行いました。Core2 はビルドだけを確かめています。

## Build Environments

| 環境 | ボード | プログラム |
|---|---|---|
| `m5stack-core2`（既定） | Core2 | 動作デモ |
| `m5stack-core2-probe` | Core2 | probe |
| `atoms3lite` | AtomS3 Lite | 動作デモ |
| `atoms3lite-probe` | AtomS3 Lite | probe |

## Build & Upload

```sh
pio run -e atoms3lite -t upload            # AtomS3 Lite に動作デモを書き込む
pio run -e atoms3lite-probe -t upload      # AtomS3 Lite に probe を書き込む
pio run -t upload                          # 既定の環境（m5stack-core2）に書き込む
pio device monitor                         # シリアル出力を表示する（115200 bps）
```

動作デモが動かすサーボの ID は、既定で 41、42、43 です。ビルド時に変えられます。

```sh
PLATFORMIO_BUILD_FLAGS="-DSERVO_IDS=1" pio run -e atoms3lite -t upload       # ID 1
PLATFORMIO_BUILD_FLAGS="-DSERVO_IDS=1,2,3" pio run -e atoms3lite -t upload   # ID 1、2、3
```

AtomS3 Lite には画面がないので、結果は USB のシリアルポートに出力されます。

ライブラリ（[M5Unified](https://github.com/m5stack/M5Unified) と、FEETECH 公式の [FTServo](https://github.com/ftservo/FTServo_Arduino)）は、PlatformIO が `platformio.ini` の `lib_deps` から自動で入れます。以前は、秋月電子の `SCServo.zip` を手作業で `lib/SCServo` に置いていました（[以前の README の Installation](https://github.com/kim-xps12/m5stack_uart_feetech/blob/4683e4e81ecbec6fb6c83c8acaf628615cf2ad4f/README.md#installation)）。そのコピーが残っている場合は、削除してください（`SCServo.h` が 2 つになるため）。

## RX/TX Pins

サーボ用の UART には PORT.A のピンを使います。`platformio.ini` のボードごとのセクションで設定しています。

| ボード | RX | TX | セクション |
|---|---|---|---|
| M5Stack Core2 | G33 | G32 | `[core2]` |
| M5Stack AtomS3 Lite | G1 | G2 | `[atoms3lite]` |

どちらも Grove コネクタの同じ位置のピンです。TX は 5V の隣（黄の線、SDA の位置）、RX は端（白の線、SCL の位置）です。IF 基板 [Feetech TTL Board](https://github.com/kim-xps12/m5stack_board_feetech_ttl_rs3485) の Grove 端子（PORT.C の並び）に合わせています。

- 2026-12-11 より前は、RX と TX が逆でした（RX が SDA の位置）。並びの違う IF 基板では、サーボは応答しません。その場合は、`platformio.ini` の `SERVO_RX_PIN` と `SERVO_TX_PIN` の値を入れ替えてください。
- Core2 のピンは、M5Stack の資料の線の色の表から決めました。実機では試験していません。[記録](docs/feetech-ttl-board-experiment.md)

## Servo Models

FEETECH の STS 系と HLS 系のサーボは、位置の指令に使うレジスタの意味と速度の単位が違います。この違いを「指令の形式」と呼びます。

| 形式 | クラス（FTServo） | レジスタ 44〜45 | 速度の単位 |
|---|---|---|---|
| STS | `SMS_STS` | 目標時間（0 を書き込む） | 1 カウント/s |
| HLS | `HLSCL` | 目標電流（6.5 mA 単位） | 50 カウント/s |

カウントは位置の単位です（1 回転 4096 カウント）。

動作デモは、起動時に各サーボの型番（レジスタ 3〜4）を読み、`src/servo_board.h` の `known_models` にある形式で指令を送ります。表にない型番のサーボは動かしません。形式を取り違えると、目標を通り過ぎて止まらないことがあるためです。

`known_models` に載っている型番です（M5Stack AtomS3 Lite で試験。ログは `docs/logs/`）。

| サーボ | 型番 | 電源 | 形式 | 備考 |
|---|---|---|---|---|
| STS3215 | 777 | 約 6.2 V | STS | 180° 以上動かすと通信が途切れ、トルクが切れる。AC アダプタの電流不足と推定（電流は未測定）。[記録](docs/hd1910-c001-experiment.md) |
| HD-1910-C001 | 7946 | 約 6.2 V | HLS | 動作モード 4（資料にない値）。STS 形式でも目標に届くが、速度の制限が効かない。[記録](docs/hd1910-c001-experiment.md) |
| HL-2915 | 6922 | 12 V | HLS | STS 形式では目標を通り過ぎる。[記録](docs/hl2915-12v-experiment.md) |

- 型の違うサーボを同じバスに混ぜる使い方は、サポートしません。
- 電源電圧はコードでは設定しません。入力電圧の範囲は、HD-1910-C001 が 5〜8.4 V、HL-2915 が 9〜12.6 V です（FEETECH wiki）。

## Probe

probe は起動時にサーボを探し（通信速度 8 通り、ID 0〜253）、見つかったサーボのレジスタ 0〜70 の値を出力します。その後、シリアルモニタからキーを送って試験します。

| キー | ボタン | 試験 |
|---|---|---|
| `s` | B | サーボを探し直す |
| `m` | A | 100 カウント動かして戻す。STS 形式で届かなければ HLS 形式で試す |
| `n` | なし | `m` と同じ試験を HLS 形式だけで行う（HL-2915 など） |
| `h` | なし | 今の位置を目標として送り、サーボが動かずに保つかを確かめる |

- 型番が `known_models` になく、`m` か `n` で目標に届いたときは、表に足す 1 行を出力します。
- 試験中にサーボが 300 カウント（約 26°）を超えて動くと、トルクを切ります。
- 書き込むのはレジスタ 40〜47（トルクの有効化と位置の指令）だけです。ID や通信速度などの EEPROM の設定は書き換えません。
- AtomS3 Lite にはボタン B がありません。
