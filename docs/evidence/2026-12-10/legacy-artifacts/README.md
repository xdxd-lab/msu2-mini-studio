# Probe 與冗餘來源副本：下一批紀錄草稿

**2026-12-11後續補記：** 固定1007來源檔已從GitHub實取，兩組各289來源payload及內部symlink重建PASS，先前等待來源可取回的條件已滿足。詳見[來源封存處置補記](../../2026-12-11/README.md)，包括原tar位元及metadata損失與當時尚待執行的發布核對／清前檢查；[兩tar已於2026-12-12另批清理](../../2026-12-12/README.md)，原tar位元與metadata不可還原；本頁probe／expanded候選已按精確清單完成A／B清理，見[完成紀錄](../../2026-12-11/AB_CLEANUP_COMPLETION_zh-TW.md)的計數、原摘要EXECUTING欄位限制及獨立核驗。下方草稿／未驗遠端／保留tar敘述保留為當時快照，不代表後續核驗未做。

本資料夾保存去識別的歷史證據及來源內容，作為 PR16 的後續文件候選；尚未因本次文件更新推送或刪除 artifact。執行前須將審核通過版本放入同 PR16 的獨立後續提交，核對遠端同 SHA 檔案實際可下載與 digest 後，再由執行者按私有精確清單重核及處置。不是整組 results／worktree 刪除清單。

## 八組 probe 與能力損失

[PROBE_FILES.csv](PROBE_FILES.csv) 按公開別名列 8 組 probe 的 executable、Info.plist、DWARF 及 relocation map 共 32 檔、34,433,780 邏輯 bytes，含逐檔 SHA256、ARM64 UUID。8 個 executable／DWARF UUID 均配對；其餘成員不一定有 UUID，空欄表示不適用，不表示缺檔。實際位置與私有逐檔清單不公開。[ARTIFACT_GROUPS.csv](ARTIFACT_GROUPS.csv) 給各集合 metadata hash、大小及條件。

probe-01／02 是 base `62a65f9552ffc724185cd8a3330dc6f742512834` 加各自當時未提交版本的 120 秒 diagnostics-off fake 輪次；probe-03 是另一個早期 fake 輪次，不能把 final2 的來源修正套給它。probe-04／05 是後續 probe 嘗試／重試，精確來源與退出界線尚未由本批新增驗證，標為 unknown，不當成功長跑。probe-06 對應 `22cc551324f3c1f0dff5b610da4085ae872a12d1` 的 diagnostics-on fake 長跑 executable；probe-07 對應 `8af7bef9c5ab8f120c799ed870d8a047d09e96ea` 的 3 秒直接短測；probe-08 對應外部 `e67b78a3d75d5af8f22b590171e3c049209ebbec` 的 120 秒 off fake 輪次。原實驗結果不因本批 hash／UUID 核驗而重新驗證；此草稿不證明所有 executable 的當次完整 build command 或工具鏈均已持久保存。

八組均可在公開這份紀錄、用途確認及逐檔重核占用／類型／連結／size／SHA 後列清理候選。清後失去原 frozen executable 的位元與原 UUID 符號化能力；相同 source 重建不保證 binary、UUID、macOS 行為或量測可再現。先前長跑五份 raw 已另案清理，本批不再次計入；保留 binary 也不恢復已刪 raw。

## 展開來源副本與兩份 tar

[EXPANDED_SOURCE_GROUPS.csv](EXPANDED_SOURCE_GROUPS.csv) 只公開兩個展開集合的檔數／大小、私有一般檔與 symlink 清單 digest、保留 tar 的 hash。兩個展開集合合計 616 一般檔、11,022,208 bytes，另 2 個安全內部 symlink。私有清單含 `.git` 及隱藏 metadata，不公開其逐檔內容或本機設定。

每份 tar 的 289 一般 source payload 及內部 symlink，與對應展開副本的 size／SHA／mode／mtime 及 link target 相符；tar 另有 290 AppleDouble sidecars，展開各另有 19 個 `.git` 一般檔。只證明來源 payload 可互代，不能說完整目錄、metadata 或 tar 位元相同。先保兩份 tar，公開並核對本紀錄及保留 tar 後，可把兩展開副本按精確清單清理；不要直接整目錄 rm，亦不碰註冊 worktree。

- source-01 tar：6,275,584 bytes，SHA256 `f67429f2439634dfd0b466bcadad354292507bc2483f0ed3a718a86ec5d56cf3`。其中 probe cpp／文件是尚未被 main、e67／635、22cc 或 PR15 同路徑逐位元保存的版本。暫保最後來源封存，直到下述完整內容保存方案已發布、下載與重建核驗通過，再另案決定是否放棄原 tar／AppleDouble 的精確位元與 metadata。
- source-02 tar：6,275,584 bytes，SHA256 `5df6e9794c6b16d5848d297659dab371ffb1b1d52b59622c9670949e2e8dd02e`。其四個 probe 相關檔等 e67／635，其他來源採 base62a65，並非 e67／635 整樹。暫保 tar，待確切組合內容可取回、重建核驗與原 metadata 保留需求處理後再案決定。

## unique source-01 的實際內容保存方案

本草稿附上實際內容而非只有 hash：

1. `source-overlays/source-01/` 包含 base62a65 上的四個完整新增／修改檔：`docs/README.md`、`docs/RESOURCE_PROBE_zh-TW.md`、`msu2_macos_app/scripts/resource_probe.sh`、`msu2_macos_app/tests/controller_resource_probe.cpp`。unique cpp 與文件保留原始 bytes，沒有套用後續修正版。`source-overlays/source-02/` 同樣保留另一輪四個精確檔，使重建不依賴未持久化舊 branch。四份歷史 Markdown 以 `.md.txt` 保存原始 bytes，避免被當作目前文件入口；重建時按表中 `stored_relative_path` 取檔、寫回 `repository_path`，不得把儲存副檔名當原來源檔名。兩份 overlay 的 count／size／SHA／mode 見 [SOURCE_OVERLAY_FILES.csv](SOURCE_OVERLAY_FILES.csv)，兩個 script 草稿實體 mode 均為0755；後續提交須核 Git index 100755。重建後各289個一般來源檔的公開清單見 [source-01-payload.csv](source-01-payload.csv) 與 [source-02-payload.csv](source-02-payload.csv)；symlink 保留 base 的 `msu2_cpp_v0_2` → `MSU2_MINI_CPP_v0_2_20261010/msu2_cpp_v0_2`。
2. [source-01.patch](source-01.patch) 提供相對 base62a65 的完整文字差異，包含新增檔；不是相對 final2 的兩檔摘要。overlay 是主要重建來源，patch 是可核對替代途徑。兩者都僅保存來源，不含原日誌、binary、`.git`、AppleDouble 或 firmware。這些是歷史來源封存，不是目前產品入口；不要在發布流程自動執行其中 script。
3. base62a65 是 main 的祖先。發布時驗 GitHub 可實際取得該 commit 的 source archive，並從同一發布 commit 下載本資料夾所有 overlay／manifest／patch；記發布 commit SHA、GitHub blob URL、下載物 hash 及驗證結果。若無法取回 base，先把完整 289-source-payload 與安全 symlink 製成經審查的 source-only archive 隨同持久保存，核 exact manifest 後才可處置最後本機來源；不得僅留下失去 ref 的 SHA。
4. 在全新隔離目錄，以 base source archive 為底，依 `SOURCE_OVERLAY_FILES.csv` 的儲存路徑→原repo路徑映射，覆入選定 overlay 的四個完整檔，再依對應 payload manifest 為全部289個一般檔還原 mode（Git source archive 的預設 mode 不保證等於當時檔案系統快照），保留 base 的內部 symlink。逐檔核對還原後 289 個 source payload 的路徑／size／SHA／mode 與公開的 source-payload manifest；原 mtime／AppleDouble／tar 位元不在此重建承諾。source-01.patch 另以 base 執行 `git apply --check` 及套用；此文字 patch 不保存 executable mode，單獨 `git apply` 會將新增的 `msu2_macos_app/scripts/resource_probe.sh` 建為 `0644`，必須再依 `source-01-payload.csv` 將其恢復為 `0755`（並還原清單其餘 mode），才可作完整 path／size／SHA／mode 比對。只需來源重建核驗，不重跑120秒測試或操作硬體。

目前仍是本機草稿，GitHub 可取回性尚未驗證；因此兩個最後 tar 仍保留。原 repository 的權利／LICENSE 現況不因保存歷史來源而改變，本草稿不新增授權聲明，也不把子目錄個別 LICENSE 泛化至全庫；各來源依其適用權利與授權處理。必要的來源檔公開前仍須審查敏感資訊；若為去識別而改 bytes，須另記原／公開 hash 與能力界線，不能宣稱逐位元備份。

## 不納入本批與待決項

MCU helper、firmware、FOLLOWUP-r3 source／patch、外部 QA checkout／兄弟 results 的其餘成果、圖片及舊 branch refs 另案，不因本批可清而整組移除。helper 若另公開審核版，應保存原／公開 hash 與依賴說明。唯一來源實際內容發布、遠端下載重建成功及原 tar metadata 是否放棄，是最後來源清理的前置條件；probe與冗餘展開副本可分批，不必綁到所有 refs 整理。

## 前批文字清理完成補記

[舊文字原件完成紀錄草稿](OLD_TEXT_CLEANUP_COMPLETION.md) 記載9,605檔、5,545,353邏輯bytes、首輪外部PermissionError與受控續跑；2026-12-11獨立QA1最終核驗PASS，全部選定路徑缺席、317筆未選基線狀態保留。原manifest／CSV保持歷史快照，原文不能重建；本次只補公開文件與證據，未再次刪檔。
