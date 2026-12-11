# 舊文字原件清理完成紀錄

本頁是已經獨立 QA1 核驗、尚未提交／發布的補記草稿。清理對應 PR16 已公開的 `7dcb346d5c42c365d3c84b51fb47d1aa08795ed7`：公開表 SHA256 `5842ba7e5f9b50b42177f05c4a0239ab92918fec659f765ea9ef773233aa106c`，私有精確 index SHA256 `cd7d039fbe3f97a467b43d0626ef83db9b292c54a37007af16f315e6d119abea`。原 CSV／manifest 保留選集固定時的歷史數值，不改成現存容量或宣稱原件仍可取得。

## 執行紀錄所載結果

| scope | 已清檔數 | 選集邏輯 bytes |
| --- | ---: | ---: |
| 主專案 | 8,373 | 4,615,811 |
| 外部 QA checkout | 626 | 592,154 |
| 外部 QA 兄弟資料區 | 606 | 337,388 |
| 合計 | 9,605 | 5,545,353 |

bytes 來自固定精確選集的逐檔大小，不是 APFS 可用磁碟增量。此集合包含 raw payload 8,924 檔／4,106,685 bytes 及支援文字 metadata 681 檔／1,438,668 bytes，不含圖片、probe binary、source 或 MCU。

第一輪執行退出碼為 2，在清主專案 8,373 檔後遇到外部目標的 `PermissionError: [Errno 1] Operation not permitted`，採 fail-closed 停止；當時仍有 1,232 外部選檔存在，不能將該輪記為完整成功。沒有為追求成功而整組刪除或越過當次失敗繼續嘗試。

後續受控續跑先驗證 8,373 個先前缺席路徑、其餘 1,232 個目標的 size／hash、317 筆未選基線狀態，再使用固定 runner 及 descriptor-relative 的逐檔操作。續跑記錄 exit 0、`DELETE_PASS`，1,232 個操作完成、errors 空；其 post-audit 記載全部選定 9,605 個原路徑缺席，317 筆未選基線保持原狀（312 個現存 hash／size 相符、5 個先前已清長跑原路徑仍缺席）。未刪父目錄。

2026-12-11 獨立 QA1 最終唯讀核驗結果為 **PASS**：重建96份 v3 manifest 的9,605個唯一選定路徑，index／逐份manifest及公開CSV digest、row count均相符，無重複；9,605個原路徑全缺席、每個選定路徑的父目錄仍在。317筆未選基線狀態逐項核對通過（312個現存size／hash相符、5個原缺仍缺），兩段執行摘要及逐檔／action logs留存。此獨立核驗與runner自帶post-audit分開；完整本機報告為 `FINAL_AUDIT.md`，原私有log未上傳。

## 追溯及能力損失

完整私有逐檔清單、執行 logs、受控續跑記錄與原始錯誤留在本機，未上傳原 logs；公開本頁只保留去識別數字、hash、過程及限制，沒有本機絕對路徑、帳號、PID 或原文 payload。來源 unknown／失敗輪次及原 stdout／stderr 缺漏限制仍沿用原公開集合說明。

GitHub 不保留這 9,605 個文字原件，摘要與 hash 不能還原原文；刪後無法由所選 CSV／log 重算量測、還原事件時序、完整核閱 stdout／stderr 或重新判讀失敗。保留圖片、binary 或來源不補回已刪文字。這不是產品測試、實機驗證或清單外物件的刪除紀錄；下一批 probe／source 草稿不因本頁而自動獲得執行。
