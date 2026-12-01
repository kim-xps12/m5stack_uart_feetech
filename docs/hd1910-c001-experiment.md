# HD-1910-C001 の動作確認の手順と結果

## 目的

このリポジトリの掃引プログラム（`src/main.cpp`）で HD-1910-C001 を動かせるかを、実機で確かめます。

FEETECH の公式 wiki には、このサーボの通信プロトコルの系列（STS 系か HLS 系か）と番地表が載っていません（2026-12-01 時点）。番地表は、サーボ内部の設定値や指令値を置く番地の一覧です。そのため、まず probe で実機の応答を調べ、その結果に合わせて掃引を行います。

## 結果の要約（2026-12-01、AtomS3 Lite で実施）

- HD-1910-C001 は、動作モード（番地 33）が 4 でした。資料にない値です。
- モード 4 のまま、STS 形式の位置指令（`SMS_STS` クラス、番地 44 に 0）で目標に届きました。
- 掃引（環境 `atoms3lite`）は、80 秒、32 回の指令で、通信の失敗なく動きました。指令との差は最大 0.15° です。
- 比較に使った STS3215 は、180° 以上の移動の後に通信が途切れました。そのとき、サーボが測った電圧の値が下がっていました（下の記録表を参照）。

詳しい値は「記録表」にあります。

## 分かっていること

### 仕様（FEETECH wiki ほか）

| 項目 | 値 | 出典 |
|---|---|---|
| 通信方式 | 半二重の非同期 TTL シリアル | FEETECH wiki |
| 通信速度 | 38400 bps〜1 Mbps（初期値の記載なし。実機は 1 Mbps） | FEETECH wiki |
| ID | 0〜253（初期値の記載なし。実機は 1） | FEETECH wiki |
| 位置 | 0〜4095 で 360°、中立は 2048 | FEETECH wiki |
| 入力電圧 | 5〜8.4 V（メーカーの表では 4〜8.4 V） | FEETECH wiki |
| 停動電流 | 1.2 A（4.8 V 時） | OpenELAB の解説記事 |
| 動作モード | 製品ページでは「初期値はモード 0」。実機は 4 | FEETECH wiki、実機 |

### STS 系と HLS 系の違い

FTServo 2.0.0 の `SMS_STS.h` と `HLSCL.h`、および FEETECH wiki の番地表を比べた結果です。

| 項目 | STS 系（`SMS_STS`） | HLS 系（`HLSCL`） |
|---|---|---|
| 番地 44〜45 | 目標時間 | 目標電流（6.5 mA 単位）。位置制御のモードでは動作中の最大電流を制限する。電源投入時に番地 28〜29 の値が入る |
| 番地 7 | 予約 | SECOND_ID |
| 動作モード（番地 33） | 0 位置、1 定速、2 PWM、3 ステップ | 0 位置、1 定速、2 定電流、3 PWM |
| 速度の単位 | 1 step/s（STS3215 で指令 400 に対し実測 401 steps/s） | 0.732 rpm = 50 steps/s（番地表） |
| 加速度の単位 | 100 steps/s²（約 8.79°/s²） | 同じ |
| ほかの番地 | 同じ | 同じ |

`SMS_STS::WritePosEx` と `SMS_STS::RegWritePosEx` は、番地 44〜45 に常に 0 を書きます。

番地表の番地 25（積分の上限）の説明に、「位置モード 0 と モード 4 で有効（モード 4 は特注品で、特定の機種だけ）」とあります。モード 4 の動き方を説明した資料は見つかっていません。

## 準備するもの

- M5Stack Core2 または M5Stack AtomS3 Lite
- HD-1910-C001（最初は 1 台だけつなぐ）
- 半二重アダプタ。半二重とは、送信と受信を 1 本の信号線で切り替えて行う方式です。マイコンの TX と RX を、サーボの 1 本の信号線にまとめます。
- サーボ用の電源（5〜8.4 V）。1 台あたり 1.2 A（停動時、4.8 V）を見込みます。
- ホーンには何も取り付けません。掃引では -180°〜+180° を回るためです。

## 配線

- PORT.A をサーボ用の UART に使います。Core2 では G32 が RX、G33 が TX です。AtomS3 Lite では G2 が RX、G1 が TX です（`platformio.ini` の `[core2]` と `[atoms3lite]` で設定）。どちらも Grove コネクタ上の同じ位置です。
- サーボの電源は外部電源からとり、GND をマイコンと共通にします。
- コネクタのピン配置は、FEETECH wiki のインターフェース図で確かめます。線の色だけで判断しません。

## 手順

### 1. probe を書き込む

```sh
pio run -e m5stack-core2-probe -t upload   # Core2
pio run -e atoms3lite-probe -t upload      # AtomS3 Lite
pio device monitor -f log2file
```

`-f log2file` を付けると、シリアル出力がプロジェクトのフォルダに `platformio-device-monitor-*.log` として保存されます。

AtomS3 Lite には画面がないため、結果はすべて USB のシリアル出力で見ます。本体のボタンがボタン A にあたります。ボタン B はないので、再走査はシリアルで `s` を送ります。

macOS からシリアルポートを開くと、AtomS3 Lite が再起動して走査を最初からやり直します（2026-12-01 に確認）。`m` は `scan done` と番地の表示が出た後に送ります。走査中に送った `m` は、走査の後に実行されます。

### 2. バスを走査する（起動時に自動で行う）

起動すると、8 通りの通信速度（1 Mbps〜38400 bps）のそれぞれで、ID 0〜253 に Ping を送ります。Ping は、サーボに応答だけを求める命令です。所要時間は約 23 秒です（応答待ち 11 ms × 254 × 8 通りの計算値）。

見つかったサーボは `reply: baud=... id=...` と表示されます。

- `WARNING: more than 32 IDs replied` が出た場合は、送信した信号がそのまま受信側に戻っています（エコー）。アダプタの回路を確かめます。
- 何も見つからない場合は、電源、GND の共通化、TX と RX の向き、ピン配置を確かめます。

### 3. 番地表を記録する

見つかったサーボごとに、番地 0〜70 の値（16 進数）と、主な項目の読み（`decoded`）が出力されます。項目の名前は FTServo の定義によるもので、HD-1910-C001 の番地表と一致するかは確かめられていません。

下の記録表に写し、特に次の 3 点を確かめます。

- MODE（番地 33）。0 と 4 のときだけ動作試験を行います。
- 番地 44〜45 の初期値
- PRESENT_VOLTAGE（番地 62）の値。電源電圧の実測値と比べて単位を確かめます。

### 4. 動作試験を行う（ボタン A、またはシリアルで `m`）

見つかったサーボを 1 台ずつ、現在位置から中央（2048）の側へ 100 カウント（約 8.8°）動かし、元の位置に戻します。

1. Test 1（`sts`）では、`SMS_STS::WritePosEx` で指令します。番地 44〜45 には 0 が入ります。速度は 400 steps/s、加速度は 50 です。
2. Test 1 で目標に届かなかったときだけ、Test 2（`hls`）を行います。`HLSCL::WritePosEx` で指令し、番地 44〜45 には目標電流 500 が入ります。速度は 8（HLS 系の単位で 400 steps/s）、加速度は 50 です。

目標から 10 カウント（約 0.9°）以内に入ったら「到達」とします。10 ms ごとの位置と電流が、`trace,<試験名>,<時刻 ms>,<位置>,<電流>` の形で出力されます。

開始位置から 300 カウント（約 26°）以上動いたとき、または位置の読み出しが 5 回続けて失敗したときは、すぐにトルクを切って試験を中止します（`SAFETY STOP`）。

probe が書き込むのは番地 40〜47（トルクの有効化と位置の指令）だけです。EEPROM には書き込みません。EEPROM は、ID や通信速度など、電源を切っても残る設定の領域です。トルクの有効化の状態は、試験の後で元に戻します（安全停止のときは切ったままにします）。

判定は次の表のとおりです。

| Test 1（sts） | Test 2（hls） | 表示 | 掃引に使う環境 |
|---|---|---|---|
| 到達 | 行わない | `STS ok` | `m5stack-core2` / `atoms3lite` |
| 未到達 | 到達 | `HLS ok` | `m5stack-core2-hls` / `atoms3lite-hls` |
| 動いたが未到達 | 動いたが未到達 | `partial` | trace を見て原因を調べる（速度の単位の違いなど） |
| 動かない | 動かない | `no motion` | 電源、配線、MODE、TORQUE_LIMIT を確かめる |
| — | — | `SAFETY STOP` | trace を見て原因を調べてから、下の `h` と `n` を試す |

Test 1 で到達しても、STS 系だとは断定できません。この試験で分かるのは、どちらの形式の指令でこのコードが動くかです。

`SAFETY STOP` のときは、シリアルから次の 2 つの試験を行えます。どちらも安全停止は有効です。

- `h`（目標 = 現在位置）：現在位置を目標として STS 形式で送り、動かなければ HLS 形式でも送ります。それぞれ 1.5 秒間記録します。動かなければ、目標位置は現在位置と同じ尺度で読まれています。
- `n`（HLS 形式だけ）：Test 1 を飛ばして、Test 2（HLS 形式）だけを行います。

HL-2915 では、Test 1 が `SAFETY STOP` になり、`n` で目標に届きました（[hl2915-12v-experiment.md](hl2915-12v-experiment.md)）。

### 5. 掃引を行う

サーボの ID は、ソースを書き換えずにビルド時に指定できます（既定は 41, 42, 43）。通信速度は `src/main.cpp` の `servo_baud`（1 Mbps）です。

```sh
PLATFORMIO_BUILD_FLAGS="-DSERVO_IDS=1" pio run -e atoms3lite -t upload       # STS ok の場合
PLATFORMIO_BUILD_FLAGS="-DSERVO_IDS=1" pio run -e atoms3lite-hls -t upload   # HLS ok の場合
```

Core2 では `m5stack-core2` と `m5stack-core2-hls` を使います。複数台なら `-DSERVO_IDS=1,2,3` のように並べます。

各角度（-180°、-90°、0°、90°、180°）の指令から 2 秒後に、位置、書き込みと読み出しの成否、状態バイト、電圧と温度の生の値がシリアルに出力されます。Core2 では画面にも角度が出ます。

速度は steps/s で指定します（3400）。HLS 形式では 50 で割った値（68）を送り、目標電流は 500 にします。

複数台を同じバスにつなぐ場合は、先に 1 台ずつ ID を変えて、重複をなくします。ID の書き換えは EEPROM への書き込みなので、probe では行いません。FTServo の例（`examples/SMS_STS/ProgramEprom` など）か、FEETECH の FD ソフトを使います。

## 記録表

制御ボードは AtomS3 Lite、IF 基板は PORT.A に接続、FTServo は 2.0.0 です。STS3215 は、手順と probe の判定を確かめるための比較に使いました。

| 項目 | STS3215（比較） | HD-1910-C001 |
|---|---|---|
| 日付 | 2026-12-01 | 2026-12-01 |
| サーボの識別（シリアル番号など） | 記録なし | 記録なし |
| 電源電圧（実測） | 測っていない | 測っていない |
| 通信速度 | 1 Mbps | 1 Mbps |
| ID | 1 | 1 |
| MODEL（番地 3〜4） | 777（LeRobot の表で STS3215 の値） | 7946（0x1F0A） |
| 番地 7 | 0 | 253 |
| MODE（番地 33） | 0 | 4 |
| 番地 44〜45 の初期値 | 0 | 500（番地 28〜29 と同じ値） |
| TORQUE_LIMIT（番地 48〜49） | 1000 | 1000 |
| PRESENT_VOLTAGE（番地 62） | 62 | 62 |
| Test 1 の結果 | 到達。100 カウントで 314 ms。一定速度の区間は約 401 steps/s | 到達。100 カウントで 242 ms。一定速度の区間はなく、ピークは約 670 steps/s |
| Test 2 の結果 | 行わない | 行わない |
| 判定 | `STS ok` | `STS ok`（モード 4 のまま） |
| 掃引の結果 | 90° の移動は正確（差は最大 0.24°）。180° 以上の移動の後、約 2〜4.5 秒のあいだ書き込みと読み出しが応答なし。その直後の電圧の値は 46〜47 | 80 秒、32 回の指令で失敗なし。差は最大 0.15°。電圧の値は 61〜62 |

掃引の読みは、整理前の換算（1 回転を 4095、中立を 2047 として計算）で記録したものです。

## 未確認の点

- モード 4 の動き方は分かっていません。分かったのは、0〜4095 の位置指令が正しく効くことです。
- HD-1910-C001 の速度の単位は確かめていません。指令 400 に対して約 670 steps/s まで加速しました。
- STS3215 の通信の途切れの原因は特定していません。電源の電流不足を疑っています。
- HLS 形式の掃引（`*-hls`）は、実機ではまだ動かしていません。
- Core2 の環境は、M5Unified に移した後、ビルドだけを確かめました。実機では動かしていません。
- 番地の名前は FTServo の定義によります。HD-1910-C001 の番地表は公開されていません。
- HD-1910-C001 が HLS 系のファームウェアで動いている可能性があります（推測）。HL-2915（HLS 系）と、番地 7 = 253、電源投入時に番地 28 の値が番地 44 に入る動作、番地 0〜2 の値が共通です。また、STS 形式の速度 400 に対して約 670 steps/s まで加速していました。`n`（HLS 形式）と `atoms3lite-hls` の掃引での確認は、まだ行っていません。

## ログ

`docs/logs/2026-12-01/` にあります。

| ファイル | 内容 |
|---|---|
| `sts3215-scan.log` | STS3215 の走査（書き込み直後の 1 回目は応答なし、再走査で検出） |
| `sts3215-scan-after-reset.log` | STS3215 のリセット後の走査 |
| `sts3215-motion.log` | STS3215 の動作試験（`STS ok`） |
| `sts3215-sweep-1.log` | STS3215 の掃引（診断の出力を加える前。読み出しの失敗が 2700.79° と表示されている） |
| `sts3215-sweep-2-diagnostic.log` | STS3215 の掃引（診断の出力つき） |
| `hd1910-c001-scan.log` | HD-1910-C001 の走査と番地の値 |
| `hd1910-c001-motion.log` | HD-1910-C001 の動作試験（モード 4、`STS ok`） |
| `hd1910-c001-sweep.log` | HD-1910-C001 の掃引 |

## 出典

- FEETECH wiki, HD-1910-C001: https://ftservo.github.io/ftservo-wiki/en/products/models/hd-1910-c001/main/
- FEETECH wiki, HD-1910-C001 software: https://ftservo.github.io/ftservo-wiki/en/products/models/hd-1910-c001/software/
- FEETECH wiki, HLS memory table: https://ftservo.github.io/ftservo-wiki/en/reference/parameter/memory-hls/
- FEETECH wiki, STS memory table: https://ftservo.github.io/ftservo-wiki/en/reference/parameter/memory-sts/
- FTServo_Arduino: https://github.com/ftservo/FTServo_Arduino
- LeRobot, Feetech model number table: https://github.com/huggingface/lerobot/blob/297774fca4e3ad0aa34e7425fbf937111637e77b/src/lerobot/motors/feetech/tables.py
- OpenELAB, Microduck Servo Choice: https://openelab.io/blogs/learn/microduck-servo-choice-feetech-hd-1910-c001-diy-biped
