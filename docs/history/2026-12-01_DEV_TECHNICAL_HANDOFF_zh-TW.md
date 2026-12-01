# 2026-12-01｜MSU2 Mini DEV 完整技術交接

技術工作以 `36d2b84383984eb83e12b5f84e6428c1fcaa8042` 為基線。本文按任務保存 DEV 回報、QA 證據及原件位置。後續的實驗和 MCU 映像來源見[DEV 下一步](../MSU2_MINI_DEV_NEXT_STEPS_20261201_zh-TW.md)。App 與共用核心在這一輪保持原樣。

## #002｜同步基線

原本本機 main 是 `202bac6`，落後遠端 25 個 commit。先保存未提交的 `AGENTS.md` 原文與 patch，確認共同祖先，再以 fast-forward only 同步；新版已有 `hc ls`，只補回以 `HC_TERMINAL_ID` 對 `address`、以 `where` 查群組及 `hc --help`。當時 `git rev-parse HEAD origin/main`、`git ls-remote origin refs/heads/main` 都對到 `36d2b84383984eb83e12b5f84e6428c1fcaa8042`；`git status --short --branch` 只有未暫存的 `AGENTS.md`，`git diff --check` 通過。原件 `AGENTS.md.original`、`AGENTS.md.patch` 在原機暫存備份目錄，未進 Git。

## #003｜選擇現有診斷，制定 Pair bars24 首輪

- 11/05 桌面 Pair24 在成功 36 幀後 window ACK 等約 3 秒、RX 0。10/31 桌面 Pair28 兩次在成功 50／56 幀後失敗，RX 分別對照該輪來源記錄為 210／12 B（依[當時的 STATUS](https://github.com/xdxd-lab/msu2-mini-studio/blob/36d2b84383984eb83e12b5f84e6428c1fcaa8042/docs/STATUS_zh-TW.md)）。內容未固定，歷史曝露上界約 56 幀、1.62 MB payload、2.03 秒。各輪 RX 特徵有別。
- 診斷 level 2 足以找出主機首個 `fail/<stage>/exception`，核對 `tx/window_write`、`rx/window_ack`、`rxclass`、`rxread`、`tx/payload_chunk`、`payload/write`、`frame/done`，區分握手、清 RX、window 寫、ACK 逾時和 payload 部分寫入。window write 已返回但 RX 0 的含義是這次等待沒讀到 bytes。只有 fail 而無 timeout 列時亦可能為讀取例外。`log,begin/end`、列數、lost／write_failed、`stream_1.csv` 和 CLI exit 一起核對；`stream/end/ok` 也可出現在錯誤清理。payload 失敗時列明已成功返回的 offset／長度，失敗 chunk 實際進度未知。
- QA 的離線 `test_session_trace` 通過，涵蓋 fake transport 的 ACK 無 RX 逾時、payload synthetic write failure、正常和分段 ACK、握手 banner／echo 逾時及 trace 不含 payload。編碼探針通過，bars tick 0／1 固定，全幅 RGB565 25,600 B、Pair 100 頁、payload 33,600 B、window 18 B、合計 33,618 B，60 B 分段 560 次；FNV-1a `d530288ed0c3d533`。R/G 互換後同長、頁長和編輯索引序列相同，hash `2d2378bf1c43e8d3`。solid 同為 100 頁、payload 1,200 B、20 次分段。R/G、降 FPS、solid、同圖 Raw 都是留待後續控制的候選，只有離線編碼結果。
- Host trace 足以規劃短測，因而沒有開產品分支。裝置是否收齊、解碼或完成 LCD 顯示須有獨立證據。診斷不留未知 RX 原始 bytes，也未量 `TCIFLUSH` 丟掉幾 bytes。

以原機專案根目錄重現 #003 離線檢查（需取得 `results/pair-01-20261201-qa/`）：

~~~sh
qa=results/pair-01-20261201-qa
clang++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Imsu2_linux_v0_3/include \
  "$qa/probe.cpp" msu2_linux_v0_3/src/image.cpp msu2_linux_v0_3/src/protocol.cpp \
  -o "$qa/pair_probe"
"$qa/pair_probe"
clang++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -pthread -Imsu2_linux_v0_3/include \
  msu2_macos_app/tests/test_session_trace.cpp msu2_linux_v0_3/src/session.cpp \
  msu2_linux_v0_3/src/protocol.cpp -o "$qa/test_session_trace"
"$qa/test_session_trace"
~~~

## #004–#006｜內建 bars、A1、等位元組 bars PPM

三輪同一 ad-hoc App 凍結 CLI，SHA256 `07f48d32bcbf0860304173dc2249c67eea9b9f37afd67020f3f99e5b65b362df`。共同條件為診斷 2、Pair 全幅 160×80、24 FPS、priority off、15 秒設定、window timeout 3000 ms、hold-open 1 ms。沒有 `--raw`／`--reconnect`。CLI 進入 streaming 才計 15 秒並自行收尾。裝置前後檢查 cu／tty 及共用 lock 檔，路徑作個別引數（含空格），CLI 自己持有同一 guard。`ps` 權限不足或 `lsof` 路徑／結果不確定的嘗試在開埠前停止。三次硬體操作均由另行授權的 QA 執行。

| 實機輪次（台北時間） | 來源／結果 | 證據 |
| --- | --- | --- |
| 20:56:06–20:56:21 | 內建靜態 bars，360 sent／0 錯，exit 0，12,096,000 B payload／12,102,480 B 主機命令，1 次佇列取代（缺 ID 54），0 capture slot miss | 206,293 診斷列，201,600 成功 payload chunks，360 ACK。沒有已記錄 LCD 光學觀察。 |
| 21:08:23–21:08:26（距上輪約 12:02） | A1 固定 moving tick 0 PPM，握手成功，3 sent，98,856 B payload／98,910 B 成功幀命令。第 4 window 另有 18 B write 返回，3,000,723 µs、RX 0、無該幀 payload，exit 1。 | 1,929 診斷列，76 source callbacks、4 frame takes。71 次取代發生於第 4 window 開始等待之後、逾時回報之前。前四個取用 frame ID 為 0–3。B1 尚未跑，亦無 B2/A2 補跑。 |
| 21:20:20–21:20:35（距 A1 約 11:54） | 等輸出的 bars PPM，360 sent／0 錯，exit 0，12,096,000 B payload／12,102,480 B 主機命令，1 次佇列取代（缺 ID 33），0 capture slot miss。 | 206,293 診斷列；QA 未重插，沒有系統層紀錄核實間隔中其他操作者的狀態。第 4 window ACK 成功。 |

三輪日誌 begin/end 齊全、lost／write_failed 均 0。A1 和兩種 bars 的第 4 個 window 寫入返回相對 `session/meta/stream_begin` 分別約 +126.366、+126.396、+126.273 ms。A1 前三個 ACK 為 306／289／322 µs，payload writes 35.305／36.263／36.042 ms。內建 bars 為 292／288／286 µs 及 37.025／35.303／37.372 ms。A1 第 3 個 payload 寫完至第 4 window 返回約 5.307 ms，內建 bars 約 4.002 ms。沒有看到 ACK 持續遞增的前兆。bars PPM 第 4 ACK 在 +126.587 ms，前三幀 `frame/done` 在 +35.909／79.658／121.032 ms，A1 是 +35.719／79.544／121.060 ms。bars 首三幀累計 100,800 B，超過 A1 的 98,856 B。

#004 的 A/B 原規格用內建 moving 同一色條圖樣，A 固定 tick 0 P6 PPM，B 每 tick 移動。底圖白、黃、青、綠、洋紅、紅、藍、黑各 20 px；在 28 ≤ y < 52 裡有寬 12 px 的反色帶，tick 0 為 0 ≤ x < 12，每槽向右移 1 px 回繞，160 相位循環。先 A1→B1，有差異後才 B2→A2，輪次間固定 30 秒，同一路徑、鎖、起始處理。動態成功對照須確認至少 160 種相位（以診斷來源 ID 對 160 取餘數），各輪至少跨過歷史失敗窗；若只在動態重現仍須區分相位內容、切換與負載。A1 首錯後依當輪調整先做等輸出 bars PPM。#004 離線用共用 `read_ppm`／`resize_crop` 驗 A 起始像素；A 32,952 B、550 次預估分段，B 32,808–33,600 B、547–560 次分段、完整週期平均 33,125.25 B。眾數 33,060 B，360 幀中 64 次；相鄰 359/359 次 payload 皆變。

#005 檢查 CLI 的 `--input` 只在開埠前載一次，送出時複製固定 RGB。內建 bars 每個來源槽生成相同 RGB，兩者下游共用 producer、queue、RGB565、全幅 Pair 與 Session，沒有在 ACK 等待中才讀 PPM。#006 用 macOS 真正 `load_image`、RGB565、`DeltaPlanner` 和 `Session::send`，fake transport 回握手與 ACK，記錄 `Transport::write_all`。同素材的內建和 PPM 路徑，其 RGB/RGB565、18 B window、payload 和逐筆 write 邊界及內容全相等。bars 560×60 B，tick 0 為 549×60+12 B。兩個素材 window 相同，payload 不同。離線 write 表與實機前 3 幀的分段長度／offset 一致；主機 diagnostics 僅保留分段資訊。

獨立 Python 解碼驗證每個 6 B 命令的預設值填充、索引範圍／次序／唯一性與末尾長度及保留欄位。bars 解 100×256 B、5,400 個覆寫，頁長 336 B；tick 0 也解 100×256 B、5,292 個覆寫，頁長 300–336 B。各自與產生時的 25,600 B RGB565 相等。8/8 注入的畸形 payload 拒絕（重複／失序／越界索引、長度、保留欄位、缺填值兩例、尾部多餘資料）。這涵蓋主機產生的資料；USB 封包、韌體解碼、面板完整性仍未測。

### 實驗命令與原件

以下以專案根目錄為起點。`serial_port`、`serial_alias` 由當次硬體 QA 實際辨認。`run_dir` 必須是新輪次的輸出目錄。硬體命令是歷史重現規格。

~~~bash
base=results/macos/pair_01_20261201
# 歷史 BUILD_DIR 為 "$PWD/$base/first_hardware/build"；重建時指定新路徑
BUILD_DIR="$fresh_build_dir" bash msu2_macos_app/scripts/build.sh
frozen_cli="$PWD/$base/first_hardware/frozen/MSU2 Mini Studio.app/Contents/MacOS/msu2ctl"
shared_lock_root="$PWD/results/macos/.device-locks"
source_args=(--source bars)
# A1 改為 source_args=(--input "$PWD/$base/next_control/fixture/moving_tick000.ppm")
# 動態 B 的規格為 source_args=(--source moving)
MSU2_SHARED_LOCK_ROOT="$shared_lock_root" MSU2_DIAGNOSTICS=2 \
  "$frozen_cli" stream --port "$serial_port" "${source_args[@]}" --fps 24 \
  --full --priority off --duration 15 --timeout-ms 3000 --hold-open-ms 1 \
  --log-root "$run_dir/logs" >"$run_dir/stdout.txt" 2>"$run_dir/stderr.txt"
run_exit=$?
printf '%s\n' "$run_exit" >"$run_dir/exit_status.txt"
# bars PPM QA 單輪，腳本自行留存 exit、命令與前後檢查
bash "$base/bars_ppm_control/run_single_bars_ppm.sh" "$serial_port" "$serial_alias"
~~~

~~~bash
fixture="$base/next_control/fixture"
xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Imsu2_linux_v0_3/include \
  "$fixture/probe.cpp" msu2_linux_v0_3/src/image.cpp msu2_linux_v0_3/src/protocol.cpp \
  -o "$fixture/probe"
"$fixture/probe" "$fixture"

control="$base/bars_ppm_control"
bash "$control/probe.sh"
python3 "$control/decode_pair.py" --directory "$control/artifacts"
bash -n "$control/run_single_bars_ppm.sh"
(cd "$control" && shasum -a 256 -c SHA256SUMS.txt)
~~~

| 本機路徑（專案根目錄相對，均留在原機） | 內容 |
| --- | --- |
| `results/pair-01-20261201-qa/` | #003 REPORT、探針原始碼、probe 與假傳輸執行檔、命令與雜湊 |
| `results/macos/stream_trace_20261105/` | 11/05 歷史原件 |
| `results/macos/pair_01_20261201/SPEC_zh-TW.md` | #003 受控短測及最初的等長異色對照 |
| `results/macos/pair_01_20261201/first_hardware/` | `BUILD_ENV.txt`、`build.*`、`frozen/`、`COMMAND.txt`、`REPORT_zh-TW.md`、`PRECHECK_BLOCKED_zh-TW.md`、`logs/20261201T205606_52381_1/` |
| `results/macos/pair_01_20261201/next_control/` | A/B 規格、`fixture/probe.cpp`、`moving_tick000.ppm`、`moving_tick_typical.ppm`、`moving_ticks_000_359.csv`、`probe_summary.txt` |
| `results/macos/pair_01_20261201/next_control/hardware/A1/` | A1 的命令、報告、雜湊、退出狀態、前後 owner、`logs/20261201T210823_53189_1/` |
| `results/macos/pair_01_20261201/bars_ppm_control/` | 規格、報告、`probe.sh`／`probe.log`、`decode_pair.py`／`decoder_report.txt`、`SHA256SUMS.txt`、`artifacts/` 下素材、window、payload、RGB565、write CSV |
| `results/macos/pair_01_20261201/bars_ppm_control/hardware/bars_ppm_01/` | bars PPM QA 命令、報告、檢查與執行證據、`logs/20261201T212020_54446_1/`；額外前後檢查在同層控制目錄的 `hardware_preflight_bars_ppm_01/` |

每個實機 log 目錄包含 `events.log`、`stream_1.csv`、`diagnostics.csv`；輪次根目錄保留 stdout／stderr、退出碼、開始／結束時間、前後 owner／雜湊。Git 中只有摘要與命令，未上傳原始日誌、裝置識別碼、個人絕對路徑、App、探針產物、PPM、第三方工具或 MCU 映像。從原機移交時按各輪 `SHA256SUMS.txt` 的相對根驗證。

~~~text
bars PPM          4992f805d8fc7c93b2f20d3e46b998afa44e0a08a34325395769c9fdfea4903c
moving tick 0 PPM 93ed5fc2ea4ef655de0b67cc3cb28ac8688d3e4c581921056d1777b3e29023c6
moving tick 1 PPM e7894b8cb09a9b0650c7baf089d88a796a49d57dc95acf10b5c6881acac80f89
bars Pair         a19975cec812a573635b5ecfa29a19675320108d5722fe27c8ef27adbb9cadff
tick 0 Pair       84c46774ed713ad11fb56201731229c2c1fe712243a848fa06c04545ca7adf9a
bars RGB565       e9ebcb96c59b740e03b8f9def528fe4aad3e4537d8e60c76b2d9c1061aba321a
tick 0 RGB565     db724b7b2d1942aeece45196ec48947f7293f849639d9817ec61ad48a4db8ab8
~~~

## #007–#009｜實際吞吐與恢復

- 從 `session/meta/stream_begin` 到末幀 `frame/done/sent` 算正常速率。bars PPM 15.038865 秒得到 23.94 主機幀/s、804,316 payload B/s、804,747 含 window B/s。bars 回報 payload write 中位 37.18 ms，window ACK 中位 0.304 ms，24 FPS 時槽約 41.667 ms。A1 的前三幀 payload 至第 4 個 window 返回為 98,856 B／0.126366 秒，約 0.782 MB/s；把後續 3.000723 秒等待算入，約 0.0316 MB/s。後者主要反映停滯，無法估正常寫入率。
- USB 2.0 Full-Speed 12 Mbit/s 線速，理想 bulk 為每毫秒最多 19×64 B，即 1.216 MB/s；本機 60 B 分段是 Session 呼叫，不能當 USB 封包尺寸，`usbmodem` 或 19200 baud 也不代表 USB 線速。USB ACK／NAK 和硬體層重試屬鏈路，應用 3 秒 window timeout 是主機等裝置回傳協定 bytes。尚無 USB 匯流排量測、裝置內部處理或 LCD 光學 FPS。零錯短輪與一次 A1 也不足以估日常逾時率。[USB-IF 規範](https://www.usb.org/document-library/usb-20-specification)
- [基線 Session](https://github.com/xdxd-lab/msu2-mini-studio/blob/36d2b84383984eb83e12b5f84e6428c1fcaa8042/msu2_linux_v0_3/src/session.cpp#L180-L231) 清 RX、寫 window、等 `02 03` 前綴，才寫 payload。例外使 Session 失效。[基線 Controller](https://github.com/xdxd-lab/msu2-mini-studio/blob/36d2b84383984eb83e12b5f84e6428c1fcaa8042/msu2_macos_app/src/controller.cpp) 記失敗、清 planner/committed 參考，再依 Session、transport fd、lease 順序釋放。關閉 auto_reconnect 時結束。啟用時可用 0.5／1／2 秒退避、最多 3 次，可被 Stop 終止。識別已知時以同一裝置為目標，重新接受 MSN banner 和正確 MSNCN echo，首個更新全幅。完整主機更新後才重設連續嘗試預算。`reconnects` 亦涵蓋 idle renewal。傳輸恢復未同步推進 `resume_time`，可能使用握手前已排的來源 frame。
- 安全恢復提案是關閉舊 Session、重新確認裝置身分和握手、選新來源幀全幅重建、成功後再用差分。晚到 ACK、遺失 ACK、payload 部分寫入皆可能留下不明 parser／window／LCD 狀態；禁止依舊 offset、window 或差分直接重送。假傳輸先立有效參考再注入逾時，驗資源序列、超時幀無 payload、晚 ACK 無法冒充握手、第一個完整更新才建立新參考、有 Stop 或錯誤時行為。尚未實作或執行這組新回歸。
- 日常不採首次逾時即停。原建議為代表性長跑至少 100 萬個 windows，≤10 應用 ACK timeout／百萬、可恢復事件 ≥99%、逾時判定至全幅主機交付 P95≤3 秒、首個可見完整幀無殘區／錯色。另報從使用者視角的中斷長度。這些為未核定、未量測的驗收提案。

## #010–#022｜外部資料交叉審核與文件提交

- #010 提出外查五問，詳下方原回報。#011–#013 核對三塊界線。WCH 範例 `FE0C` 可共用，板型未核實只能把料號／接線當候選。同板第三方 `FE0D`／`OPMSU/OKMSU` 的 ACK、恢復、FPS、OTA 與初始化都不能移植至原版 `FE0C`／`MSN/MSNCN`。MCU ISP 和 App 寫外部圖片 Flash 為獨立路徑。
- #014–#015 審核主機速率、Rust bench 和他人重掃行為、USB／MCU 工具來源及公開鏈結。Unix serial I/O timeout 連續 3 次的其他專案只計其明列 I/O，握手失敗另處理。Rust synthetic legacy bench 用同一 Rust CLI 切方法，KDE 桌面為另一觀察。CMD v3.60 program／verify 需相符的 Windows WchIspStudio `Config.ini`。詳細來源及更正見[外部研究頁](../MSU2_MINI_EXTERNAL_EVIDENCE_20261201_zh-TW.md)。
- #016–#018 只提交研究頁與文件索引 `3ac73449a62e3d0dd4f852368aa856998a8334a5`。#019–#022 補 MCU 備份可行性，`641a4dbe2a05bcd54de35ba42f4d510b79b701d0` 後 amend 為 `f633cc5313caceb422d3af0018c29a12bbec26cd`。PM 各次完成推送及遠端驗證。讀回路徑仍是候選；`wlink` 可輸出 dump 檔案，不寫 Flash 的讀取也可能暫停 MCU。解除讀保護會自動擦除主程式區。本輪沒有原廠 Mini 恢復映像、使用者裝置 MCU dump、還原或實機 ISP 驗證。

## DEV 的 hcmsg 原回覆

以下逐則保留已送達 PM 的 DEV 回覆內容，將傳送格式中的換行轉成實際換行，並泛化原機暫存目錄名稱。#008/#009 併入 #007，#011/#013 等僅有 PM 補充的訊息無獨立 DEV 回覆。回報所述行號、當時工作狀態與待決事項均為歷史記錄。

### t38>t37#002 ↔ RE t37>t38#002 OK

~~~text
SYNC-BASE：本機 main 由 202bac6 快轉 25 個 commit；HEAD、本機 origin/main 與 GitHub refs/heads/main 均為 36d2b84383984eb83e12b5f84e6428c1fcaa8042，ahead/behind 0/0。
新版 AGENTS.md 已涵蓋 hc ls 查窗格及群組，已補回 $HC_TERMINAL_ID 對 address、用 where 查群組和 hc --help。原文及 patch 保存在 原機暫存備份目錄。
git status 僅 AGENTS.md 未暫存，git diff --check 通過。未推送、未額外改動產品碼、未執行產品測試。
~~~

### t38>t37#003 ↔ RE t37>t38#003 OK

~~~text
PAIR-01：基線 main 36d2b84。現有 diag 2 足以定位主機失敗階段並核對累計幀／bytes／時間；單跑 bars 無法定因，規格提供等長、不同顏色的 Pair 對照與判讀。無需產品改動。
首輪 24 FPS／Pair 全幅／priority off／15 秒／3000 ms／禁自動重連，首次失敗即停。離線探針確認 bars 每幀固定 33,600 B payload、100 頁、560 chunks；R/G 互換後等長且內容不同。假傳輸 test_session_trace 通過。
規格 results/macos/pair_01_20261201/SPEC_zh-TW.md；驗證 results/pair-01-20261201-qa/REPORT_zh-TW.md。未開裝置、未改碼、未 commit 或推送；實機仍待指派。
~~~

### t38>t37#004 ↔ RE t37>t38#004 OK

~~~text
PAIR-01B：基線 36d2b84。首輪 bars 360 幀無錯後，最小對照選 A 靜態 moving tick0 PPM、B 內建 moving，沿用首輪凍結 CLI 與 Pair24 全幅、15 秒、診斷 2。先 A1→B1；有差異或重現才 B2→A2，每輪首錯即停。
離線 probe 通過：A 與 B tick0 payload 逐 byte 相同，32,952 B；B 32,808–33,600 B／幀，160 相位週期。以實際幀、bytes、時間與 ACK 階段對齊；若只有 B 重現，仍需區分相位內容、切換與小幅負載差異。
QA 命令、判讀和素材：results/macos/pair_01_20261201/next_control/SPEC_zh-TW.md，素材與逐幀表在同目錄 fixture/。未開硬體、改產品碼或推送。
~~~

### t38>t37#005 ↔ RE t37>t38#005 OK

~~~text
PAIR-01C：已唯讀比對 36d2b84、A1 與首輪 bars 原始診斷，凍結 CLI SHA256 07f48d32bcbf0860304173dc2249c67eea9b9f37afd67020f3f99e5b65b362df。image 開埠前讀 PPM 一次，之後複製固定 RGB；bars 每槽生成相同 RGB；下游共用 producer/queue、RGB565、Pair 全幅與 Session。A1 前三個 ACK 306/289/322 µs，payload 35.305/36.263/36.042 ms，每幀 32952 B；bars 前三個 ACK 292/288/286 µs，payload 37.025/35.303/37.372 ms，每幀 33600 B。A1 到第4個 window 在 stream_begin +126.366 ms，距前一 payload 主機寫完約 5.307 ms，bars 第4個 window +126.396 ms、間隔約 4.002 ms 且成功。A1 第4個 18 B window 主機寫入返回後 RX0 逾時約 3000.723 ms，沒有該幀 payload。失敗前 frame 0–3 無缺號／取代；71 次取代都在等待期間。日誌完整，兩輪前三幀無明顯 ACK 遞增或傳輸阻塞前兆。TCIFLUSH 丟棄量與裝置收包/解碼不可見。建議下一輪先離線建立 bars PPM、以實際 load_image 驗證 RGB565、Pair window 及 payload 逐 byte 等於內建 bars；獲准實機後先跑一輪 --input bars.ppm，沿用原設定、共享鎖、獨立日誌、首錯即停。若 bars PPM 成功，再於另行授權下重跑固定 tick0 形成同 image 路徑對照；若 bars PPM 也失敗，tick0 不是重現必要條件，優先在相同起始條件重複內建 bars / bars PPM。判讀以握手、第一失敗階段、RX、前置 payload 與 bytes/時序為準；差異須獨立重複，內容和其壓縮／分塊成本仍共變。B1 延後，本輪未開埠、未寫素材或改產品碼、未推送。
~~~

### t38>t37#006 ↔ RE t37>t38#005

~~~text
PAIR-01C：前則過長，摘要如下。已唯讀核對 36d2b84 與 A1／首輪 bars diagnostics.csv。圖片只在開埠前讀取一次，bars 每槽生成；下游共用全幅 Pair 與 Session。A1 前三幀 ACK 0.306/0.289/0.322 ms，寫入 35–36 ms，與 bars 量級相近。第4個 window 在 +126.366 ms 寫入返回，RX0 等約 3 秒；未送該幀 payload，71 次佇列取代全在等待期間。
下一步先離線驗證 bars PPM 與內建 bars 的 RGB565、Pair window/payload 逐 byte 一致；獲准後以相同參數測一輪 --input bars.ppm，首錯即止。成功則重跑固定 tick0 建立同路徑對照；也失敗則重複同內容的 bars PPM／內建 bars 對照。裝置狀態、實際收包與 RX flush 丟棄量仍未知。
待決定：是否授權 QA 執行 bars PPM 對照。此輪唯讀，未開埠、改碼或推送。
~~~

### t38>t37#007 ↔ RE t37>t38#006 OK

~~~text
PAIR-01D：36d2b84 離線驗證通過。實際 load_image 載入 bars PPM 後，RGB565、18 B window、33,600 B payload、560×60 B Session writes 與內建 bars 逐位元組相同。獨立解碼 bars/tick0 各 100 頁，索引及頁尾有效，各還原相同於自身 RGB565 的 25,600 B；8/8 負例遭拒。
交付：results/macos/pair_01_20261201/bars_ppm_control/（REPORT_zh-TW.md、SPEC_zh-TW.md、SHA256SUMS.txt、probe.log、decoder_report.txt）。bars.ppm SHA256 4992f805d8fc7c93b2f20d3e46b998afa44e0a08a34325395769c9fdfea4903c。雜湊清單與 QA 腳本 Bash 語法檢查通過。未開硬體、改產品碼或推送。
待決定：是否授權硬體 QA 執行 bars PPM 單輪。
~~~

### t38>t37#008 ↔ RE t37>t38#007 OK

~~~text
PAIR-RECOVERY：36d2b84 唯讀完成，併答 #008/#009。window ACK timeout 後 Session 失效，Controller 清畫面參考，再關 fd／釋放鎖。重連開啟時退避 0.5/1/2 s，最多三次，須 MSN banner＋echo；首個更新全幅，僅完整交付後重設預算。現版未排除握手前排隊畫面。
bars 0.804 MB/s、23.94 主機更新/s，payload write 中位 37.18 ms、ACK 0.304 ms。A1 逾時前 0.782 MB/s，含等待 0.0316 MB/s；USB 底層 ACK/重試與應用 3 秒 ACK 分層，LCD 未量測。
日常建議有限重連，同一已識別裝置握手後用新幀全幅重建，不直接重送失敗 window／payload 或差分。離線新增先建立參考、再失敗的 fake 案，驗資源順序、零失敗幀 payload、晚到 ACK 不觸發、首幀全幅、成功後才恢復差分。首錯停止只用於診斷。
待決定：建議驗收逾時 ≤10/百萬 windows、事件恢復率 ≥99%、逾時判定至全幅主機交付 P95 ≤3 s、光學抽測首個完整幀零殘區。此輪未開發、實機、執行新增測試或推送，交付後暫停。
~~~

### t38>t37#009 ↔ RE t37>t38#010 OK

~~~text
SPEC-RESEARCH｜36d2b84 建議外查 5 問：
① 哪個原廠型號／PCB／韌體對應 VID:PID、bcdDevice、MCU/橋接、USB 速率及端點？② 18 B window 的 02 03 何時回、確認哪一步，是否有 payload 完成回覆？③ ACK 遺失／payload 中斷時，close/open、DTR、MSN→MSNCN、USB reset 各會清哪些 parser/buffer/window/LCD 狀態？
④ 同機版 Pair/raw 全幅的 host payload、USB bus、LCD 更新率能否分開實測？⑤ 同版故障案例是否保留前一 payload、USB 擷取及復原軌跡，能區分內容、累計、時序？
本機 bars 360/0、約 0.804 MB/s 主機 payload；A1 第四 window write 返回後 3.001 s RX0、未送第四 payload。usbmodem／19200／60 B write 均無法識別晶片、線速或封包；02 03 無 LCD 完成證據。兩輪無法歸因或估逾時率。僅唯讀。
~~~

### t38>t37#010 ↔ RE t37>t38#012 OK

~~~text
SPEC-CROSSCHECK｜若板照、版號與料號可交叉核對，MSU2M-24Q3 第三方資料可佐證 MCU／LCD／接線候選；WCH fe0c 範例只證明 ID 可共用，無法單獨確認本機晶片、韌體或實際 USB 速率。FE0D 的 OPMSU/OKMSU 不能推定 FE0C 的 ACK 語意；36d2b84 主機走 MSN/MSNCN，等到 window 的 02 03 才送 payload，沒有整幀完成回執。主機失敗時清參考、關埠、選擇性重握手後送全幅，不能據此認定裝置清掉 parser／緩衝、可原封重送或保證恢復時間。第三方 FPS、USB 線速與本機 bars 約 23.9 幀/s 主機送出率，各自都不能當成本機 LCD 光學 FPS。
~~~

### t38>t37#011 ↔ RE t37>t38#014 OK

~~~text
SPEC-REVIEW｜必要修正：
L18 用診斷 stream_begin→末幀 15.038865 s，報 804,747 B/s 主機命令、804,316 B/s payload；66% 只作條件式理想 bulk 比值。
L20 合成 bench 的 vendor method 是同一 Rust CLI 切 legacy，KDE 為 README 另列的桌面觀察；表格連結改到 README L212–218。
L27 三次限連線中納入計數的 serial I/O timeout，握手失敗另走關閉重試；原始碼連結涵蓋 L261–305，勿讀成三次 Pair window ACK。
L29 加上「啟用 auto_reconnect 時」，並註明 02 03 是 payload 前匹配的 window 回覆前綴，無整幀完成回執。
L35 CMD v3.60 的 program/verify 另需相符 Config.ini，手冊記載用 Windows WchIspStudio 產生；原廠指南另含解除保護步驟，現有映像能否備份／回復未驗證。僅唯讀。
~~~

### t38>t37#012 ↔ RE t37>t38#015 OK

~~~text
RESEARCH-PUBLISH｜docs/README.md 現有相對連結均已追蹤；加一列直連 MSU2_MINI_EXTERNAL_EVIDENCE_20261201_zh-TW.md。研究頁 L18 bars PPM、L23 A1 的兩個 ../results/ 連結在 GitHub 都會 404；改成摘要＋本機路徑純文字，或連到先去識別化、同批提交的 docs/evidence/2026-12-01/ 摘要，再補證據索引。
補 WCH CLI 官方下載 https://www.wch.cn/downloads/WCHISPTool_CMD_ZIP.html；FE0C 直接引 openwch/arduino_core_ch32@a37a834 的 cores/arduino/usbfs_x035/usb_desc.h:26–29；L29 可連 36d2b84 的 Session/Controller 原碼。原廠 PDF 用 Gitee 原始來源及已追蹤的 reference/public_research_20261010/SOURCE.txt；未核實再散布權利前維持上游連結及摘要，不強制加入 PDF、工具二進位或 MCU 映像。未改檔、未 commit/push。
~~~

### t38>t37#013 ↔ RE t37>t38#016 OK

~~~text
RESEARCH-COMMIT｜本機 main 已提交 3ac73449a62e3d0dd4f852368aa856998a8334a5，父 commit 36d2b84。僅 docs/MSU2_MINI_EXTERNAL_EVIDENCE_20261201_zh-TW.md、docs/README.md；Git diff/check 無錯，88 個本機文件連結零錯。暫存區空，AGENTS.md 位元組雜湊與提交前相同且仍未暫存；main 領先 origin/main 1，未 push。Git 使用此機預設 committer AI Task。
~~~

### t38>t37#014 ↔ RE t37>t38#019 OK

~~~text
MCU-READBACK-DOC｜#020 到達前已本機提交 641a4dbe2a05bcd54de35ba42f4d510b79b701d0，只含研究頁；88 個相對連結與 Git check 通過。JP1 復用、dump 候選與 §20.5.4 擦除表述可留；wlink 原始碼也列 CH32X033F8P6。補版可加 -o/--out 的 changelog 來源，並說明「唯讀」指不寫 Flash，讀記憶體需 MCU 停止執行，非運作中被動擷取。AGENTS.md 原樣未暫存，main ahead 1，未碰硬體、未推送。
~~~

### t38>t37#015 ↔ RE t37>t38#021 OK

~~~text
MCU-READBACK-AMEND｜641a4db 已 amend 為 f633cc5313caceb422d3af0018c29a12bbec26cd，父 commit 3ac7344，僅含研究頁。wlink changelog 確認 dump -o/--out，原始碼支持讀取需 MCU 暫停的界線；88 個相對連結與 Git diff/check 通過。AGENTS.md 內容原樣未暫存，暫存區空，main ahead 1；未推送。
~~~
