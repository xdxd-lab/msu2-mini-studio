# MSU2 Mini 規格、使用經驗與韌體工具：證據整理

研究日期：2026-12-01。這份文件用於判讀目前 macOS App 的傳輸、逾時與恢復策略；沒有操作裝置或更新韌體。來源中的「主機 FPS」、「USB 吞吐」與「LCD 可見 FPS」分開記錄。

## 硬體與識別

| 證據 | 可支持的結論 | 界線 |
| --- | --- | --- |
| [墨砺工作室 v1.10 原廠指南](https://gitee.com/mo-li-gong/msu2-series-usb-screen/raw/master/说明文档/使用及开发指南-MSU2系列可编程USB屏幕_20241102224357.pdf)，印刷頁 1、5、13–14、21–22 | MSU2 Mini 設計採 CH32X033F8P6、P25D80 1 MiB 外部 Flash、ST7735S 0.96 吋 160×80 LCD、RGB565 圖像 | 這是系列設計文件；未拆解或重新讀取使用者手上實物。原檔與本地留存副本的 SHA256 均為 `0b242b6e30b7907f52825df16ed9bc7a955e82cc1d807a2640148130ee85d185`；下載與核對方式見[來源紀錄](../reference/public_research_20261010/SOURCE.txt)。 |
| [WCH CH32X035/X033 資料](https://www.wch.cn/downloads/CH32X035DS0_PDF.html)、[WCH USB CDC 範例描述符](https://github.com/openwch/arduino_core_ch32/blob/a37a834/cores/arduino/usbfs_x035/usb_desc.h#L26-L29) | 此晶片系列有 USB 2.0 Full-Speed 裝置介面；WCH 範例沿用 `1a86:fe0c`，USB CDC 的 baud 設定不等於實體 USB 線速 | 本機列舉字串 `CH32x035`、VID:PID `1a86:fe0c` 不能單獨證明精確 MCU、韌體版本或端點配置。 |
| 本機 2026-10-11 [驗證紀錄](../msu2_macos_app/VALIDATION_zh-TW.txt) | 使用者的正常顯示模式裝置曾列舉為 `CH32x035`／`1a86:fe0c` 並以 MSN/MSNCN 握手 | 未取得實際晶片標記、bcdDevice 或 USB 匯流排擷取。 |

社群對 `MSU2M-24Q3` 板的[實板整理](https://github.com/hsushjk/Open_MSU2_MINI)可佐證 CH32X033、P25D80H、ST7735S 是合理候選；其[自製韌體協定](https://github.com/hsushjk/Open_MSU2_MINI/blob/main/PROTOCOL.md)明列 PID `fe0d`、`OPMSU/OKMSU` 握手，且宣告原廠韌體不在範圍。其 ACK 語意、端點配置、重送與約 10 FPS 的自述，都不能移植到本機 `fe0c`／`MSN` 協定。

## 吞吐與 FPS 的合理界線

- [USB-IF USB 2.0 §5.8.4 表 5-9](https://www.usb.org/document-library/usb-20-specification)給 Full-Speed 12 Mbit/s 線速、每毫秒最多 19 筆 64-byte bulk 資料交易的理想模型：`19 × 64 × 1000 = 1,216,000 B/s`，尚未計 bit stuffing、韌體、LCD、主機排程或其他流量。這是上限模型，不是本機實測；本機端點型態尚未核實。
- 本機 2026-12-01 bars PPM Pair24 實測（原始資料留在本機 `results/macos/pair_01_20261201/bars_ppm_control/hardware/bars_ppm_01/`）：設定 15 秒、送 360 幀；每幀 33,600 B payload 加 18 B window。以診斷中的 `stream_begin` 到末幀約 15.039 秒計，成功主機命令量約 `804,747 B/s`，其中 payload 約 `804,316 B/s`。若實際 USB 路徑符合上述理想 bulk 模型，前者約為其 66%；本機端點及 USB bus 佔用尚未量測。單以 `33,618 B/幀` 相除，理想資料上限約 36.2 幀／秒，實際處理能力必然另受條件影響。
- 全幅 Raw 是 `39,018 B/幀`，用同一模型約 31.2 幀／秒的資料上限；Raw 全幅 60 FPS 單憑命令量就超過 Full-Speed 線速。Pair 的內容相依壓縮和局部更新可以大幅降低 bytes，因此沒有單一適用所有內容的「裝置最高 FPS」。
- 獨立 [Rust 上位機作者的 bench 表](https://github.com/TomTheDragon/Open-MSU2_MINI/blob/fd81cbb5b854e84bf90367bbacf9040c33c86f67/README.md#L212-L244)以同一工具比較 legacy vendor method／其實作：random noise 23.5／24.8、捲動圖 30.3／32.7 FPS；README 另列 KDE 桌面約 20／43–55 FPS 的觀察。其實作只送變動區域且不逐筆等 ACK；README 未附逐幀原始資料或光學量測。數字可支持「內容與策略大幅影響主機送出率」，不能當成本機原樣設定的對照或 LCD 上限。
- [另一位 macOS 使用者的 issue](https://github.com/Cass-ette/msu2-controller/issues/4)記錄 `fe0c`／`MSN01` 真機，以合成移動白塊、目標 10 FPS 跑 60 秒，共 591 幀，幀間隔 P99 約 145 ms、最長約 743 ms；無斷線，原因未定位。它沒有桌面擷取成本，亦不是本機 Pair24 ACK 逾時率。

本機 2026-12-01 另有 A1 靜態 moving 圖的測試（原始資料留在本機 `results/macos/pair_01_20261201/next_control/hardware/A1/`）：第 4 次 window write 返回後 3 秒未收到 ACK、RX 0、未送第 4 幀 payload；相同 `--input` 路徑的 bars PPM 完成 360 幀。兩次不同內容與時間的單輪測試不能判定內容、裝置狀態或韌體機制，也不能推導每日逾時次數。USB 底層 NAK/重試和這個應用層 ACK 逾時是不同事件。

## 恢復經驗與對本專案的作用

- [Linux `msu2-ip-display` 程式](https://github.com/kxn/msu2-ip-display/blob/ed0ac7618a39c0f430256d587f02388df81c27cf/host-usb/src/runtime.rs#L261-L328)在 I/O 明確斷線時 close／重掃；連線中納入計數的 serial I/O timeout 連續 3 次才視為斷線，握手失敗另有關閉重試路徑，並有[模擬測試](https://github.com/kxn/msu2-ip-display/blob/ed0ac7618a39c0f430256d587f02388df81c27cf/host-usb/src/runtime.rs#L859-L930)。這不是 3 次 Pair window ACK 的規則；其場景是低頻 IP/QR，無長期桌面投屏恢復率。
- [Windows Msu2Player](https://github.com/hupo376787/Msu2Player/blob/7af481c25c5fdd4f6435f63b9c48cd70cc89e5d8/README.md#L20-L45)記載約每 5 秒重掃並處理 COM 改號、恢復播放狀態；沒有公布量化成功率。
- t38 對本機 `36d2b84` 的 [Session](https://github.com/xdxd-lab/msu2-mini-studio/blob/36d2b84383984eb83e12b5f84e6428c1fcaa8042/msu2_linux_v0_3/src/session.cpp) 與 [Controller](https://github.com/xdxd-lab/msu2-mini-studio/blob/36d2b84383984eb83e12b5f84e6428c1fcaa8042/msu2_macos_app/src/controller.cpp) 唯讀核對：window ACK 逾時使 Session 失效，Controller 清已提交影像參考、關 fd／釋放鎖；**啟用 `auto_reconnect` 時**，既有路徑最多 3 次退避，重新 MSN 握手後先全幅。主機在 payload 前匹配 `02 03` window 回覆前綴，沒有整幀完成回執。尚待驗證晚到 ACK、握手前排隊舊幀、跨連線裝置狀態與長時間無法重連的行為。研究支持把「暫時失敗後能否自行恢復」列為產品驗收，而非要求零逾時；不能從他人程式推定本機成功率。

## MCU 韌體燒錄工具與外部素材 Flash

| 用途 | 網路上可找到的工具／來源 | 對本機的判讀 |
| --- | --- | --- |
| 更新 CH32X033 的 MCU 程式 | 原廠指南印刷頁 2–4 指定 [WCHISPTool](https://www.wch.cn/downloads/WCHISPTool_Setup_exe.html)。WCH 的 [WCHISPTool_CMD 下載](https://www.wch.cn/downloads/WCHISPTool_CMD_ZIP.html)及[手冊鏡像](https://device.report/m/dad92b59d9fb01614cedc4cadf480331454e10414fac45336f85a7ce6a71a202_optim.pdf)列 macOS x64/arm64 與 CH32X03x。 | 須進入 MCU ISP 模式並取得相符的 `.hex`／`.bin`；CMD v3.60 的 program／verify 還需相符的 `Config.ini`，手冊指示以 Windows WchIspStudio 產生。正常串流的 `fe0c` 序列埠不是 ISP 已就緒的證據。此輪未取得、驗證或寫入原廠 MCU 映像。 |
| 保存現有 MCU 程式 | [WCH-Link](https://www.wch.cn/downloads/WCH-LinkUserManual_PDF.html) 接除錯腳位，使用具備 [Flash dump 功能的 `wlink`](https://github.com/ch32-rs/wlink) 可嘗試讀出；其 [changelog](https://github.com/ch32-rs/wlink/blob/main/CHANGELOG.md)列出 `dump -o/--out` 輸出檔案。第三方同板[腳位整理](https://github.com/hsushjk/Open_MSU2_MINI/blob/main/PINOUT.md)指出 JP1 空焊盤有 PC18／PC19（SWDIO／SWCLK）；需對照使用者實板。 | 必須先核對晶片、接點與讀保護狀態。這裡的「唯讀」指不寫 Flash；除錯器讀記憶體可能暫停 MCU 執行，並非運作中被動擷取。若晶片已啟用讀保護，不能以「解除保護」當備份步驟；[WCH CH32X035 系列參考手冊 §20.5.4](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035RM.PDF#page=249)記載解除讀保護會自動擦除主程式區。此路徑尚未在使用者裝置實測，也未證明成功讀出後可完整還原。 |
| 第三方 MCU 燒錄 | [`CHISP-Flasher`](https://github.com/jarczakpawel/CHISP-Flasher)宣稱 macOS GUI/CLI、CH32X033、原生 USB ISP；[`wchisp`](https://github.com/ch32-rs/wchisp)的 [changelog](https://github.com/ch32-rs/wchisp/blob/main/CHANGELOG.md)列出 CH32X033 支援、README 有 macOS 建置方式，但公開實測晶片清單沒有列 CH32X033。 | 工具支援宣稱不等於已驗證這塊板；操作前須確認晶片、ISP 進入方式、映像、復原路徑。 |
| 替代 MCU 韌體 | [`Open_MSU2_MINI_FW`](https://github.com/hsushjk/Open_MSU2_MINI_FW)提供獨立實作及對應[刷寫說明](https://github.com/hsushjk/Open_MSU2_MINI/blob/main/FLASHING.md)。 | 它使用不同協定與 PID `fe0d`，現有 Mac App 不相容；不能當作原廠韌體更新或本次 ACK 逾時修補包。 |
| 寫圖片到外部 P25D80 | 本專案 [Flash 協定紀錄](../msu2_macos_app/docs/FLASH_PROTOCOL.txt)與 App 的素材寫入/下載功能；另一個 [`MSU2 Flasher`](https://github.com/kxn/msu2-ip-display#1-刷写小屏资源) 的 README 也明指「刷寫小屏資源」 | 這不是 MCU 程式燒錄；本專案圖片讀回已有實機證據，擦寫仍待驗收。 |

## 公開文件與程式來源索引

索引保存上游網址與適用範圍。第三方程式以原專案或固定 commit 連結供核對，未將程式碼、二進位或替代韌體放入本儲存庫。2026-10-10 的較早閱讀紀錄見[歷史研究](history/EXTERNAL_RESEARCH_20261010_zh-TW.txt)。

| 類別 | 來源 | 適用範圍／用途 |
| --- | --- | --- |
| 原廠產品文件 | [墨砺 MSU2 系列開發指南 v1.10 PDF](https://gitee.com/mo-li-gong/msu2-series-usb-screen/raw/master/说明文档/使用及开发指南-MSU2系列可编程USB屏幕_20241102224357.pdf)、[原始文件庫](https://gitee.com/mo-li-gong/msu2-series-usb-screen/tree/master/说明文档) | Mini 規格、MCU ISP、外部 Flash、Python API；下載紀錄與雜湊見[本專案來源檔](../reference/public_research_20261010/SOURCE.txt)。 |
| 晶片／USB 規範 | [WCH CH32X035/X033 資料手冊](https://www.wch.cn/downloads/CH32X035DS0_PDF.html)、[WCH USB CDC 範例描述符](https://github.com/openwch/arduino_core_ch32/blob/a37a834/cores/arduino/usbfs_x035/usb_desc.h#L26-L29)、[USB-IF USB 2.0 規格](https://www.usb.org/document-library/usb-20-specification) | 晶片能力、可共用的 VID:PID、Full-Speed 理論值；不等於 MSU2 韌體性能。 |
| 原版協定的第三方上位機 | [Blackwood416 的 C# App](https://github.com/Blackwood416/MSU_Mini_UsbScreen/tree/ae303c6b783c7f5b3019d5993ce2438f9704e906)、[Carteahere 的 Android App](https://github.com/Carteahere/MSU2-USB-Screen-Android/tree/33ba32037ea301254803ea657240eaab5e6b48a4)、[GL-MineCode 的 Windows C++ App](https://github.com/GL-MineCode/USB-Screen/tree/5658128e8f820fcf8a4c304238b238b106ffd13a) | 對照 `MSN` 類協定與上位機處理方式；各自 ACK 接受、重試及 FPS 定義不同。 |
| 投屏速率與 macOS 經驗 | [TomTheDragon 的 Rust bench](https://github.com/TomTheDragon/Open-MSU2_MINI/blob/fd81cbb5b854e84bf90367bbacf9040c33c86f67/README.md#L212-L244)、[Cass-ette 的 macOS 長幀間隔 issue](https://github.com/Cass-ette/msu2-controller/issues/4)、[duma520 的主觀恢復回報](https://github.com/duma520/MSU2_MINI_V2/issues/10) | 主機端 FPS／延遲或使用者回報；無可比的 LCD 光學 FPS 或本機 Pair ACK 故障率。 |
| 自動重連範例 | [kxn Linux IP/QR 上位機](https://github.com/kxn/msu2-ip-display/blob/ed0ac7618a39c0f430256d587f02388df81c27cf/host-usb/src/runtime.rs#L261-L328)、[hupo376787 Windows 播放器](https://github.com/hupo376787/Msu2Player/blob/7af481c25c5fdd4f6435f63b9c48cd70cc89e5d8/README.md#L20-L45) | 主機端關閉、重掃與恢復策略；不是長時間桌面投屏驗收。 |
| 同板第三方硬體／韌體 | [Open_MSU2_MINI 硬體資料](https://github.com/hsushjk/Open_MSU2_MINI)、[獨立韌體](https://github.com/hsushjk/Open_MSU2_MINI_FW)、[其協定](https://github.com/hsushjk/Open_MSU2_MINI/blob/main/PROTOCOL.md)、[刷寫說明](https://github.com/hsushjk/Open_MSU2_MINI/blob/main/FLASHING.md) | 實板料號候選；自製 `fe0d`／`OPMSU` 協定不相容於目前 `fe0c`／`MSN` App。 |
| MCU ISP 工具 | [WCHISPTool](https://www.wch.cn/downloads/WCHISPTool_Setup_exe.html)、[WCHISPTool_CMD](https://www.wch.cn/downloads/WCHISPTool_CMD_ZIP.html)、[CHISP-Flasher](https://github.com/jarczakpawel/CHISP-Flasher)、[wchisp](https://github.com/ch32-rs/wchisp) | MCU `.hex`／`.bin` 更新；工具可取得不代表本機映像、ISP 進入與復原流程已驗證。 |
| MCU 讀出／保全 | [WCH-Link 手冊](https://www.wch.cn/downloads/WCH-LinkUserManual_PDF.html)、[wlink 的 dump 功能](https://github.com/ch32-rs/wlink)、[同板 JP1 腳位整理](https://github.com/hsushjk/Open_MSU2_MINI/blob/main/PINOUT.md)、[WCH 讀保護說明](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035RM.PDF#page=249) | 除錯探針讀取與 USB ISP 寫入是不同路徑；保護狀態未知時只做唯讀辨識，不解除保護。 |
| 外部素材工具 | [kxn 的 MSU2 Flasher](https://github.com/kxn/msu2-ip-display#1-刷写小屏资源) | 外部圖片資源寫入，不能當作 MCU 韌體燒錄器。 |

## 下一輪需要的證據

1. 在不改 MCU 韌體的前提下，核對實物／USB 描述符、裝置版本與目前握手；特別保留現有 `fe0c` 身分，避免把同 VID:PID 的其他 WCH 產品當成本機。
2. 用凍結執行檔與獨占序列埠做受控恢復測試：記錄 ACK 失敗階段、close/open、重新握手、第一個新全幅主機交付、來源幀新鮮度及 LCD 目視/光學結果。測試要有時間界限，日常產品策略則應避免暫時逾時後永久停止。
3. 若需追究第 4 次 window ACK 的根因，對相同硬體/韌體、內容與傳輸形狀做重複對照；必要時才加入 USB 匯流排擷取。現有主機端日誌沒有裝置內部 parser 與 LCD 完成訊號。
