# 開發交接入口

適用於同機換帳號或新電腦 clone。遠端來源為 [xdxd-lab/msu2-mini-studio](https://github.com/xdxd-lab/msu2-mini-studio)，預設分支 `main`。以實際 commit、工作樹及當次指示為準，不從舊聊天或候選檔名推斷目前狀態。

## 2026-12-13 接手順序

[PR #27](https://github.com/xdxd-lab/msu2-mini-studio/pull/27) 的 `4d6a9cfa` 已合併至 `47c2c97`。該候選在本機通過 Python 8 項測試及一般、ASan + UBSan 兩套 C++ 測試。重驗請依[離線工具說明](../scripts/offline/README.md)另跑 Python 測試，並為每輪 C++ 測試指定不同的建置目錄。以下三項實機工作均待另行授權。

1. **辨識主控。** 先看[板型與 ChipID 證據](STATUS_zh-TW.md)。向供應商索取本板的原始 32 位元讀值與取得方式，或對應現行韌體的無副作用查詢規格。若讀值與板圖或頂標衝突，保留兩方證據，暫停選用映像。另需確認讀保護、出廠校準與選項資料的保存方式，以及可在同版備板驗證的復原方案。
2. **保全素材。** 先查明外部 Flash 的實際擦除單位和韌體是否回填鄰頁。假傳輸即使完整讀回圖片，鄰頁仍可能已被擦除。實測前須確定可覆寫範圍涵蓋整個受影響區，並有經核對的備份。驗收分開比對目標與鄰頁、取消後內容、還原結果及重新上電後的內容。
3. **判定 USB 恢復。** 被動觀察到裝置仍掛載，只能證明取樣時可見。按下方「USB 待驗」分別記錄傳輸等待、ACK 期限、串流中斷與畫面恢復，對照[晚到回覆的正負案例](STATUS_zh-TW.md)。目前沒有實機證據可將歷史逾時歸因於晚到 ACK，勿據此放寬判定或改變排程。

## 2026-12-12 收尾交接

[PR #25](https://github.com/xdxd-lab/msu2-mini-studio/pull/25) 的 `e20bc680` 已合併至主線 `3192f32`。[分支推送檢查](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48922063166)、[PR 檢查](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48922098368)及[合併後主線檢查](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48922925852)均成功。

- **本機清理**　[前一批清理](evidence/2026-12-12/REMAINING_CLEANUP_zh-TW.md)之後，已移除 #19、#21、#23、#24 四個乾淨工作樹及一份獨立驗證用臨時 clone。四個分支與工作樹的父目錄均保留。#23、#24 的改動已由主線收錄，原提交並非主線祖先。
- **保留資料**　清理後仍有主工作樹、#20 和 #22 含 Git 忽略測試輸出的工作樹、#25 文件工作樹，以及外部 QA 的 `635c697` 分離式工作樹與對應分支。外部 QA 的六份內容代表和一份獨有研究紀錄仍保留。接手前重新核對工作樹及忽略檔案，勿整批刪除結果目錄。
- **離線驗證**　[PR #22](https://github.com/xdxd-lab/msu2-mini-studio/pull/22) 在假傳輸測試中同步溢位觀察、逾時與重連握手的時序，保留排空和恢復檢查。延遲對照可重現觀察時序問題，仍無法確定 [#21 首輪失敗](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48890844818/attempts/1)的根因。產品 ACK、逾時及顯示排程未改。USB 晚到 ACK 與串流恢復仍待實機驗收，詳見下方「USB 待驗」。
- **代理狀態**　登入或網路權限中斷時，先核對執行紀錄再接續未完成部分。工作樹盤點的子代理停在 `pending_init`，沒有可採用的結果。主代理完成逐項後核，本次交接另啟的子代理已能回覆，但不能據此認定先前任務已恢復或通過。

## 2026-12-12 開發交接

下文保留先前版本及當時的清理狀態。#19 工作樹後來已移除。

交接基準為 `main` 的 `5e69da3`。以下記錄當時狀態，接手時先核對最新主線與 [主線 CI](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48890346090)。

- [PR #19](https://github.com/xdxd-lab/msu2-mini-studio/pull/19) 由 `e8aa1389` 合併至 `806a027`。已從 GitHub 取回 [r3 patch 與研究工具](evidence/2026-12-12/remaining-sources/README_zh-TW.md)，依清單還原權限後核符 286 個一般檔及 1 個符號連結。重建不含原 Git 資料與時間戳。
- [PR #20](https://github.com/xdxd-lab/msu2-mini-studio/pull/20) 由 `6c9f3735` 合併至 `5e69da3`。新增[晚到 ACK 離線對照](STATUS_zh-TW.md)，並修正 10/31 兩輪接收量為 50 幀後 210 B、56 幀後 12 B。產品 ACK 判定、逾時及顯示排程均未改動。
- 兩個 head 的 push 與 PR 檢查均通過。#20 的 [push 首輪](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48881356416/attempts/1) 未取得執行器，[第二輪](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48881356416/attempts/2) 才成功。合併前另以 `806a027` 核對合併樹與文件，實際合併樹相符。[中間主線 CI](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48889660385) 已取消，不計為通過。

### USB 待驗

單次輪詢暫無資料可在原期限內繼續等待。分開記錄應用層 ACK 逾時、串流是否中斷與後續恢復。顯示回覆現須完整六碼，異常即停並手動恢復，見[架構](ARCHITECTURE_zh-TW.md#顯示回覆與手動恢復)。假傳輸在手動重連並送出新 window 後，若只交付上一筆完整合成回覆，主機仍會接受並寫出 32,952 B payload。無回覆對照則逾時，寫出 0 B。只有測試端知道回覆來源，無法據此判定實機發生率或歷史故障原因。

實機尚未驗收。另獲指派後，應分別確認同裝置重新握手、新全幅送出、後續持續更新與 LCD 實際顯示。僅有主機成功計數不足以證明恢復。

### 本機與驗證交接

- [先前清理](evidence/2026-12-12/LOCAL_CHECKOUT_CLEANUP_zh-TW.md)涵蓋三個工作樹及四個本機分支。[後續清理](evidence/2026-12-12/REMAINING_CLEANUP_zh-TW.md)已移除 r3 來源與 patch、研究工具、三個實驗分支及 50 份外部 QA 副本。保留實驗分支 `635c697`、#19／#20 工作樹及外部 QA 七份原件。#20 有忽略的測試輸出，外部 QA 混有備份、影像與研究資料。清理前逐項確認占用、唯一性、可還原範圍與授權。
- 登入失效與子代理網路權限中斷的回覆不列入測試結論。重新登入後已重新委派未完成項並核對回報。晚到 ACK 本機第二輪誤跑主線，已排除。採用第三輪候選測試，核對執行前後檔案雜湊與退出碼，並經獨立覆核。

12/1 的 Pair24 與 MCU 研究背景見 [PM 歷史交接](history/2026-12-01_PM_PROJECT_HANDOFF_zh-TW.md)與 [DEV 技術原回報](history/2026-12-01_DEV_TECHNICAL_HANDOFF_zh-TW.md)。

## 接手順序

1. 閱讀 [AGENTS.md](../AGENTS.md)、[現況與待辦](STATUS_zh-TW.md)、[證據索引](EVIDENCE_INDEX_zh-TW.md)、[經驗整理](LESSONS_zh-TW.md)、[架構](ARCHITECTURE_zh-TW.md)。待辦以代號 01–12 追蹤，接手前確認自己負責哪一項。確認這次任務、檔案修改者及測試者，避免同時修改同一範圍。
2. 記錄 `git rev-parse HEAD`、`git status --short --branch`、`sw_vers`、`uname -m`、`xcrun clang++ --version`。有未提交修改時，先辨識其擁有者與用途；不要清理未追蹤或被忽略的成果。
3. 依[README](../README.md)使用獨立 `BUILD_DIR` 建置與離線驗證。核對 App 絕對路徑、版本、簽章與 SHA256；不要覆寫別人正在使用的候選，也不要透過名稱搜尋啟動同名舊版。
4. 閱讀對應 CI run 和本機原始證據的限制，向接手者交代哪些是已觀察、哪些只是推論。離線通過不代表硬體或正式發行驗收完成。
5. 依現況文件的待辦選定下一個可驗證問題。文件中的實驗建議不是硬體執行指令；實機短測須由使用者或 PM 另行指派。

## 檔案與權限邊界

| Git 提供 | 必須另外交接或重新取得 |
|---|---|
| 程式、測試、建置腳本、合成測試圖、文件；`docs/evidence/` 的去識別化精選證據 | 本機 `results/` 完整原始日誌、App、其他實驗命令與執行檔 |
| CI 設定與公開 run 的結果 | 實際裝置狀態、序列埠、使用者圖片與素材配置 |
| bundle identifier 及預設 ad-hoc 建置方式 | 螢幕擷取授權、簽章身分與發行憑證 |

需要搬移證據時，只複製指定實驗目錄，保存檔案清單、雜湊及完整性判讀。不能把缺少原始資料的文件摘要當成可重算的量測。來源 commit 也不保證與既有凍結 App 相同。

## 實機工作規則

由指定測試者獨占 MSU2 序列埠；實機前檢查 cu／tty 兩別名及共用 serial guard。不同 clone 的預設鎖目錄可能不同，同機協作時須明確使用相同 `MSU2_SHARED_LOCK_ROOT`。已有擁有者時等待自然結束，不中斷或另開競爭連線。

每次使用凍結執行檔，保留前後 SHA256、設定、命令、退出碼、CSV 及日誌。不要於實驗中重建該 binary。素材 Flash 寫入會改變資料，測試範圍必須包含具體圖片、頁範圍及備份；不以寬鬆 ACK 或增加 timeout 掩蓋失敗。

## 新 clone 如何接手團隊工作

Git 只帶來程式、文件與 CI 設定；團隊的訊息紀錄、`results/` 原始證據、凍結 App 與實驗命令都留在原機器，不在儲存庫內。新 clone 接手時：

1. 依「接手順序」讀文件，並向上一位成員或使用者索取移交內容（見下方範本）及需要的 `results/` 實驗目錄（對照見[證據索引](EVIDENCE_INDEX_zh-TW.md)）；取得後核對檔案清單與雜湊，缺少原始資料的摘要不當成可重算的量測。
2. 角色以使用者當次指派為準（PM／DEV／QA1／QA2，見 [AGENTS.md](../AGENTS.md)）；不沿用舊的窗格、對話或模型設定，也不假設舊訊息 ID 仍有效。
3. 若團隊使用本機的 `hcmsg`：用 `CBK` 要求完成回報、`ACK` 要求收到回覆，回覆寫 `RE <原ID> <OK|FAIL|BLOCK|ACK>`；任務代號放內容第一個詞。這是團隊的本機工具，不是貢獻者的先決條件，沒有它時以 issue、PR 或當面移交代替。
4. 合併、發布、刪除、對外推送與改設定仍須使用者針對該對象明確同意。

## 每次移交要留下什麼

```text
任務與預期行為：
來源 commit／分支及未提交修改：
檔案修改者／測試者／審核者：
實際 App 路徑、簽章與 SHA256（如適用）：
已完成：變更、驗證命令、退出碼、CI run：
證據：Git 中的摘要；另外保存的本機路徑及完整性：
未完成：具體問題、下一步、停止條件：
當前硬體擁有者與裝置狀態（未檢查就寫未知）：
```

歷史同機換帳號紀錄保存在[歷史區](history/README.md)。其中模型、pane、session、App 路徑及授權狀態只供追溯；不能直接套用到新的工作階段。
