# 串流診斷

診斷預設關閉。`MSU2_DIAGNOSTICS=1` 記摘要，`=2` 另記每次 payload 寫入時間與長度。透過 `open` 啟動時可用 `--env` 明確指定新實例的環境；已執行的程序不會因另一個 shell 改變變數而更新。啟動範例與核實方式見[架構](ARCHITECTURE_zh-TW.md)。

## 收集與完整性

從 App 的「工作紀錄」取得本次 Controller 的資料夾。核對實際 App 路徑、GUI／CLI SHA256、來源 commit（如可得）、啟動環境與測試設定，再收集：

| 檔案 | 用途 |
|---|---|
| `events.log` | 連線、工作、錯誤與診斷啟用狀態 |
| `stream_N.csv` | 來源幀、處理、區域、傳輸時間與 bytes |
| `diagnostics.csv` | 階段事件及 RX 分類；確認 `log,begin` 存在 |

Controller 正常解構後才會寫出 `log,end`。沒有結束列時視為不完整；lost 或 write_failed 非零時，分析要保留遺失／失敗範圍。異常終止可能遺失尾端事件，不能把提前複製的檔案當成最終日誌。

## 欄位與限制

- 記錄幀／patch 編號、矩形、bytes、時間、佇列取代與握手／ACK／寫入階段。完整契約在 [DiagnosticLog](../msu2_macos_app/src/diagnostic_log.hpp) 與 [TraceEvent](../msu2_linux_v0_3/include/msu2/trace.hpp)。
- `rxclass` 只分類既有 read 中的 banner、MSNCN 與 `02 03`，可跨 read；分類不改 ACK 接受規則。`rxread` 最多保留一次等待的前 32 筆非空 read 時間／長度，超限另計，單筆即成功時可省略。
- `connect/handshake/begin` 標記開埠與身分複查後的握手起點。由 `rx/handshake_banner` 的 first_byte_us 可知開始等待到首筆讀回的時間，無法據此確定廣播產生時刻。
- `io/handshake_ready` 在送出握手前記錄等待微秒與已收到的廣播數。`fresh` 是等到新廣播，`fallback` 是等到上限仍沒有。握手與回送之間是否撞上廣播，看 `rxclass/handshake_echo` 的 banner_count。`events.log` 的「握手時序」一行有相同資訊，不需啟用診斷。`cancelled` 表示送出前已停止。
- `io/window_precheck`、`io/window_tail`、`io/handshake_tail` 的 v0 是成功檢查殘留的微秒數。`io/orientation_tail` 記錄方向回覆餘碼的等待微秒、收到數與原缺數，`short` 表示未收齊但不影響結果。開窗不再清空輸入。`rx/window_ack/ok` 表示比對完整六碼，仍須通過尾端檢查才可傳像素。`unexpected` 是回覆不符，`late` 是返回已逾期，`timeout` 是期限內未收齊。
- `guard` 事件僅在啟用診斷時記錄。從首個異碼或多餘碼起，晚到或殘留則從該次 read 起，最多保留六碼於 rx_hex。v0 是該次 read 從取樣起點到結尾的長度，v1 為 1 表示樣本截斷。沒有繼續讀取以蒐證。輸入可能包含舊裝置資料，分享前請遮蔽。診斷關閉時，`events.log` 的錯誤行仍會保留 stage、frame、patch、長度及最多六碼的異常 RX。診斷不從傳送端複製桌面像素、Pair 顏色或 payload。
- 核對首筆 `fail` 的 stage、frame、patch、v0（該階段已完整寫完的 bytes）及 v1（微秒）。失敗呼叫內部分寫入量可能未知。串流 CSV 僅計完整矩形。回覆異常、ACK 逾時及其他傳輸錯誤分列 `error/reply_error`、`ack_timeout`、`transport_error`。握手失敗另計，來源排程漏取與佇列取代不算裝置錯誤。保護停送後須由使用者確認原裝置再手動連線，成功不會自動續送。
- 間隔用單調時鐘，牆鐘錨點僅精確到秒。`captured` 是 `Source::get` 返回時間，非 ScreenCaptureKit PTS；桌面靜止時可能重複回傳快取影像，佇列年齡會低估內容年齡。
- 背景 writer 使用有界緩衝，但 record 仍有鎖與複製成本。診斷不是零成本；比較效能需保留相同條件的關閉對照，等級 2 不宜作一般效能基準。

寫檔失敗與緩衝溢位的安全注入仍待驗證；Pair24／28 實機逾時仍未定位。結果與下一步以[現況](STATUS_zh-TW.md)為準，速率的意義見[量測定義](../msu2_macos_app/docs/STREAM_METRICS_zh-TW.md)。


## 02 離線候選：來源 metadata 與 callback 代理

CSV header 與既有事件欄位定義不變；新增以下事件，嚴格 stage 白名單讀取器需更新。三種事件 rx_len=0、rx_hex 空；不含影像或原始 RX。frame 是 producer 的排程序號，並非來源序號。

| kind/stage | result | v0..v5（未使用為0） |
|---|---|---|
| capture/identity | available/unavailable | 程序內 capture epoch、來源 sequence、producer 重讀快取(-1 unavailable/0新樣本/1重讀)、callback steady-clock **奈秒**絕對值、0、0 |
| capture/pts_opaque | numeric/invalid/unavailable | CMTime value、timescale、epoch、原 flags、0、0；不做 age |
| frame/callback_to_host | ok/invalid/unavailable | callback 到 worker 取幀代理微秒（無效=-1）、epoch、sequence、producer重讀標記、0、0 |

epoch 僅在當前程序內唯一，合併程序日誌需加 session 身分；sequence 每次接受並發布影像遞增，idle callback 不遞增。image/metadata 同鎖發布與複製；相同像素的新來源樣本仍是新 sequence。重讀標記相對前次 producer 讀取，不是前次實際傳送；queue replacement 不改其意義。

callback 時刻在 SCK delegate 入口採樣，與主機 trace 使用同一 steady_clock；它包含影像轉換、等待與佇列延遲，但不包含回呼之前的擷取/交付延遲。既有 frame/take v0 保持 Source::get 返回後的 queue-age。兩者都不是精確內容年齡，LCD 年齡未量測。PTS 時鐘域未證實，不與 host 相減；本輪不加入 displayTime。

來源無 metadata（圖片、合成或既有 fake source）明確記 unavailable，不能把零值當新鮮影格。callback 非正值或在 host 的未來時記 invalid；有效 callback age 不依賴 PTS 有效性。診斷關閉不產生新增事件；仍有 callback 時鐘讀取及固定大小 metadata 更新/傳遞成本，尚無效能量測。開啟後每次 producer 讀取多兩事件、每次 worker 取幀多一事件，需核對 lost 計數，不能宣稱不增加負載。

新增 capture 事件在 queue.put 後記錄，跨執行緒可能晚於對應 frame 事件寫入。解析需依 session、stream 邊界與 frame id 關聯，不能要求 CSV 中相鄰或固定先後；frame id 在每次 stream 會重設。

## 被拒絕的操作請求

Controller 忙碌、已有待處理工作或正在中斷連線時，新的連線、傳送、串流、Flash 或下載請求會被拒絕；拒絕規則與 `state.message`（「請先停止目前工作，再執行新操作」）不變。拒絕時另寫一行 `events.log`，例如 `拒絕新操作：connect（disconnecting）`，因此之後的中斷完成訊息覆蓋 `state.message` 時仍可查。開啟診斷時另記一列：

| kind/stage | result | 欄位 |
|---|---|---|
| request/rejected | busy／pending／disconnecting | frame、patch 為 -1；v0..v5 為 0；rx_len 0、rx_hex 空；detail 為請求種類（connect／send／stream／flash／download），不含埠或路徑 |

result 依序取第一個成立的原因：disconnecting、pending、busy。這只是記錄，不排隊、不重試，也不改變 UI 狀態。嚴格 stage 白名單讀取器需加入此事件。
