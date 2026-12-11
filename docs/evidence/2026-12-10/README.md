# 舊文字 raw／報告的精確集合紀錄

本頁延續 [12/9 raw／source 方案](../2026-12-09/RAW_SOURCE_GROUP_PLAN_zh-TW.md)，針對舊非 main 輪次及 PR15 系列其餘原件，固定私有逐檔集合並公開去識別的來源、結果界線與集合 hash。原件已於公開固定集合後分兩段清理，2026-12-11獨立QA1最終核驗PASS；詳見[實際完成紀錄](legacy-artifacts/OLD_TEXT_CLEANUP_COMPLETION.md)。本次補記沒有再次刪除、重跑產品測試或操作硬體。PR15已於2026-12-11合併至main `8952053a874b4d9c86c175624df17271c9f4525f`；PR16仍為未合併候選。舊實驗仍歸原來源，不改標為目前main或後續整合版本的直接驗證。

## 選集邊界

輸入是既有私有 evidence-payload 索引；該索引原本混合文字、圖片及其他物件，不等於 raw-only 清單。只選已核一般檔案、link count 1、大小與 SHA256 相符且可識別用途的文字日誌、測試 CSV、stdout／stderr／exit／命令與報告 metadata。空輸出也可以是測試紀錄。父層報告與直接 run 資料分組，不以資料夾相鄰關係推定來源、設定或成功。

排除所有圖片及可能實機畫面、未知二進位、probe 執行檔／符號、source／helper／封存／patch、MCU／韌體與私有索引外的物件。即使圖片可能來自 fake fixture，本輪也不將其納入。已清理的 [30 分鐘長跑五檔](../2026-12-09/RAW_LONGRUN_SET_zh-TW.md) 另列歷史結果，不重新納入候選或回收量。此清單不代表整個 group／BUILD_DIR／results 可刪。

來源不明的已識別文字仍可固定集合；`unknown` 表示缺少當次直接來源或結果綁定，不表示 fake、成功或來自當前 checkout。某個計畫、靜態 review 的 SHA，也不能當成相鄰測試的執行來源。一般檔案／文字的分類不等於內容已去識別；原始逐檔 manifest、payload、帳號及本機路徑保持私有，不公開 raw 副本。

## 盤點分帳

清理前原私有索引 9,922 筆，當時逐檔核驗其中 9,917 個現存物件；缺失 5 筆恰為先前已清長跑集合，沒有另列未知缺失或 size／hash 失配。清理前文字候選 **9,605 檔、5,545,353 邏輯 bytes**，其中 raw payload 8,924 檔／4,106,685 bytes、support metadata 681 檔／1,438,668 bytes；另排除影像／可能畫面 310 檔及非文字待判 2 檔。這是索引範圍在清理前的分帳快照，不是目前存量、整個 results 容量或精確磁碟釋放量。

本批分為 **96 個精確集合**，涵蓋 26 個 scope／group 組合；清單按實際 BUILD_DIR／run 根及來源 mapping 拆分。來源未證實的集合共有 74 組，不能由目標目錄名稱推定為 fake 或成功。公開欄位與各集合 digest 見 [OLD_TEXT_RAW_SETS.csv](OLD_TEXT_RAW_SETS.csv)。公開 CSV 使用 UTF-8／LF，自身 SHA256 為 `5842ba7e5f9b50b42177f05c4a0239ab92918fec659f765ea9ef773233aa106c`。其中 scope-01／02／03 分別表示主專案、外部 checkout、外部兄弟資料區；這些都是位置別名，不是來源 branch。

同集合如含原始輸出及支援 metadata，兩者分列子計數；metadata-only 集合不稱為新測試。

## 集合識別與核驗定義

私有 manifest 是 UTF-8、無 BOM、LF 的 CSV，欄位依序 `relative_path,size_bytes,sha256`；路徑相對於該集合指定的私有 run 根（位於對應 scope 下），採 `/` 並按 UTF-8 路徑位元組排序；大小為十進位邏輯 bytes，逐檔 SHA256 為小寫十六進位。CSV 使用標準 quoting、每列含末尾 LF。公開集合 hash 是各固定 manifest 本身的 SHA256，不是 payload 串接 hash、去識別副本 hash 或舊混合 group hash。

公開 set ID 與 scope／run 別名只作對照，不能拿來拼接刪除路徑。外部 checkout 與其兄弟資料根分開；root scope 不表示測試來源在 main。沒有私有 manifest／原件的讀者不能獨立重算集合 hash。公開表亦不保證來源 commit 已由遠端 ref 持久保存，不提供未提交 patch 或凍結 binary 的重建能力。

## 結果與限制的讀法

不同 BUILD_DIR、normal／sanitizer、重跑及 probe 輪次分開；跨輪報告只陳述所引紀錄，不將多輪成功套給每個子目錄。早期 FOLLOWUP 失敗／timeout、下一輪編譯失敗、首次 normal 缺 wrapper exit 都保留，後續成功不補寫先前缺口。測試 log 列 PASS 不等於已存程序退出碼。

- Flash 候選 `1a59f3a` 的 normal／sanitizer 與 fake 備份重播屬該來源；重播是測試 recipe，不能推定產品存在任意範圍還原入口或實機 Flash 安全。
- 整合候選 `8af7bef` 只有當次 normal、docs 與 3 秒 fake probe；不能挪用 `22cc551` 的 30 分鐘長跑或另一來源的本機 sanitizer。
- 資源 probe 的不同 base-plus-uncommitted 修正版、120 秒 off 與 3 秒 on，來源和時長不同，不將差異全部歸因 diagnostics。長跑原 stdout／stderr 未分存、exit／命令為事後補記的限制保持不變。
- 實機短測計畫、owner 占用而未開埠的阻擋報告及 ACK 辨識限制分析是 metadata，沒有因此新增 fake 或實機測試結果。正常傳輸等待、應用層 ACK timeout 與真實中斷／恢復必須分開；本輪不放寬 ACK 或改顯示排程。

## 發布與後續清理條件

本頁表格保留清理前的96集合／9,605檔／5,545,353 bytes歷史快照，原件現已按固定選集清理，9,605原路徑全缺席、317未選基線狀態保留。先公開並核對同一 manifest digest後才執行，首輪外部PermissionError即停止，續跑重核後完成；不刪父目錄或清單外物件。占用檢查只是當次可見性快照，不能保證往後無人開啟。

若採目前摘要＋hash 後清理的預設，GitHub 不保存原始文字 payload。清理後已失去由所選 CSV／log 重算量測、重建事件時序、核閱完整 stdout／stderr 及重新判讀失敗的能力；hash 無法還原原件，摘要不能代替可重算資料。保留圖片或 binary 也不補回已刪文字證據。真實 USB／LCD、裝置恢復、真實磁碟故障及 Flash 斷電持久性均不由本輪文件驗證。

另見[下一批 probe／冗餘來源副本紀錄及實際來源保存](legacy-artifacts/README.md)：原artifact候選清單保留歷史快照；[A／B完成紀錄](../2026-12-11/AB_CLEANUP_COMPLETION_zh-TW.md)確認probe32及展開來源616一般檔＋2symlink已清，原摘要EXECUTING欄位未回寫，C兩tar已於12/12另批精確清理。2026-12-11已完成固定1007遠端實取及兩組各289來源payload／內部symlink重建核驗PASS；見[來源封存處置補記](../2026-12-11/README.md)的來源保全條件、原tar位元／metadata損失與清理前檢。[兩份tar的12/12完成紀錄](../2026-12-12/README.md)另列，不與本批文字清理重計。
