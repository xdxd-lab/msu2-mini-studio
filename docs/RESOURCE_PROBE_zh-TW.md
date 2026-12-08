# 非 sanitizer 假傳輸資源探針

`msu2_macos_app/scripts/resource_probe.sh` 建置並執行一個可指定時長（預設 120 秒）的 Controller 串流；fake source 產生 moving pattern，注入的 FakeTransport 回覆握手與 window ACK。測量過程不建立 `SerialTransport`、不列舉或開啟序列埠，也不擷取桌面。此工具不在一般測試套件中，因執行需 2 分鐘。

## 執行

從 repo 根目錄設定新的 project-local 目錄：

```sh
BUILD_DIR="$PWD/results/diag06-resource-probe-<run>/build" \
OUTPUT_DIR="$PWD/results/diag06-resource-probe-<run>/evidence" \
DURATION_SECONDS=1800 \
DIAGNOSTICS_LEVEL=1 \
bash msu2_macos_app/scripts/resource_probe.sh
```

這是 macOS 專用的非 sanitizer probe；`SANITIZERS` 必須保持 `0`。每次使用新的 `run` 名稱，避免覆蓋原始量測。

## 指標定義

- 起點：開啟 probe 的 `samples.csv` 後、建立 Controller 前取樣。RSS 使用 `MACH_TASK_BASIC_INFO.resident_size`；CPU 時間是 `getrusage(RUSAGE_SELF)` 的 user + system 累積秒數；FD 數來自 `proc_pidinfo(PROC_PIDLISTFDS)`；thread 數來自 `task_threads`。
- 運行中：串流開始後依固定一秒 deadline 取樣指定秒數；每個樣本都要求 Controller 仍 busy、streaming、connected、未暫停且沒有連線錯誤。已完成送幀計數若連續 2 秒沒有進展，probe 失敗。`summary.txt` 的 RSS、FD、thread 是 active 樣本的離散最大值（不含 baseline）；CPU 峰值是相鄰樣本的 process CPU 秒差除以該間隔牆鐘秒數，乘 100。多執行緒 CPU 百分比可能高於 100%。完整樣本、送幀與計數在 `samples.csv`。
- Stop 後：`stopped_connected` 在 Stop 完成後取樣；預期串流停止，但 Controller 仍保留已連線的 fake transport 與 lease。`disconnected` 在呼叫 disconnect 後取樣；`final_*` 在 Controller 解構後取樣。
- 輸出：基線與解構後 final 樣本都在 `samples.csv` 開啟時取樣，FD 值可直接對照。`summary.txt` 記錄事件日誌與 stream CSV 位元組數。`controller-logs/` 保留該次 `events.log` 和 `stream_1.csv`。

RSS 峰值僅代表每秒觀測到的最大值，不是瞬時最大值；CPU 百分比是取樣區間的 process 平均，不等於核心使用率圖。探針以 指定秒數加 60 秒的 alarm 限制停止或解構卡住的情況。量測包含 probe 程序、CSV 記錄及 Controller 測試 harness 的開銷。結果只可描述這個固定 fake 工作量與當次 macOS／工具鏈，不能推論長期無洩漏、真實硬體、ScreenCaptureKit、USB 背壓或 LCD 顯示表現。將兩輪結果比較前，應使用同一機器、OS、工具鏈、來源 commit、執行模式及無其他負載條件；這是資源基線觀察，不作自動 pass/fail 閾值。

`DURATION_SECONDS` 接受 1–86400 的整數秒；無效值會失敗。30 分鐘長跑用 `1800`。`measured_seconds` 為實際 active 時長；Stop/disconnect 樣本保留該次 active 結束時間。

`DIAGNOSTICS_LEVEL` 為 0（預設關閉）、1（摘要）或2（含每次 payload 寫入）。明確覆寫繼承的 `MSU2_DIAGNOSTICS`，摘要記錄實際選項。啟用時要求正常解構後存在 `log,begin` 與 `log,end`，後者的 v0/v1/v2 供分析 written、buffer overflow loss、write-failure loss；不能以檔案存在推定零遺失或成功排空。一般30分鐘診斷長跑使用1，不刻意注入 overflow；未觸發的故障路徑保持未驗。

等待超時要分開解讀：fake read 暫無資料不是應用層 ACK 逾時。此即時 ACK 工作量用無 ACK/握手/傳輸失敗與持續送幀作 harness 不變條件；不代表真實 USB2.0 裝置每次等待逾時都是故障。串流中斷、恢復與 ACK 錯誤須依記錄各自報告。此 probe 未注入 USB 背壓或恢復事件。
