# Kế hoạch Port 9Dragons Mobile (9D Origin v0.3.61) sang Nintendo Switch (Offline + Save/Rate Modder)

## Tóm tắt kiến trúc & quyết định kỹ thuật đã chốt
1. **Đồ họa (`switch-mesa`)**: Dùng `switch-mesa` (`-lEGL -lGLESv2 -lglapi -ldrm_nouveau`), ẩn `libvulkan.so` để Unity `6000.3.27f1` (URP Mobile) chạy đường OpenGL ES 3.0/3.1 có sẵn (`#version 300 es`, `#version 310 es` đã kiểm chứng trong `globalgamemanagers.assets` và `shared_mats_0.bundle`). Không viết lớp dịch GLES→deko3d.
2. **Tài nguyên Loose Files + Bundle LZ4 gốc**:
   - Giải nén toàn bộ `assets/` ra thẻ nhớ dưới dạng loose files (thông qua `vapk.c` trình bày cấu trúc ZIP STORED ảo tại đường dẫn `base.apk`) để bỏ hoàn toàn bước giải nén ZIP DEFLATE và không phải giữ file APK 2.28 GB trùng lặp.
   - **Giữ nguyên 69 file `.bundle` ở định dạng UnityFS v8 LZ4 chunked gốc** (1,938.9 MB; ví dụ `map_huyetsabinh_play.bundle` 81.8 MB nén / 136.5 MB giải nén gồm 1,093 chunk độc lập): Unity stream giải nén từng chunk 128 KB theo nhu cầu (chỉ tốn ~256 KB buffer tạm, **không** ngốn RAM hơn giải nén trước; thực tế đọc 81.8 MB từ thẻ nhớ Switch + giải nén LZ4 ARM64 nhanh hơn đọc 136.5 MB không nén và tiết kiệm ~1.2–1.5 GB thẻ nhớ).
3. **Preset đồ họa Switch**: Áp dụng preset tối ưu cho Switch (720p handheld, tắt MSAA/SSAO nặng) **chỉ ở lần khởi động đầu tiên** khi chưa có thiết lập người dùng; mọi tùy chọn đồ họa trong game (`GraphicsQuality`, `GameOptions`) vẫn mở hoàn toàn để người chơi tự chỉnh lại.
4. **Quy trình cập nhật APK tương lai (Future APK Update Pipeline)**:
   - Toàn bộ hook logic game dùng **reflection theo tên tại runtime (`il2cpp_class_from_name`, `il2cpp_class_get_field_from_name`, `il2cpp_class_get_method_from_name`)** kết hợp `RegisterNatives` theo tên cho `libunity.so` — **không phụ thuộc RVA cố định**.
   - Dùng `tools/hook_manifest.json` + `tools/update_from_apk.py`: khi có APK mới, chỉ cần chạy kiểm tra tương thích và `--deploy` để cập nhật `.so`, `assets/`, bảng ItemDB/SkillDB mà vẫn bảo toàn tuyệt đối `saves/`, `logs/`, `debug.cfg`, `controls.ini`.
5. **Công cụ Admin/Mod (`9d_savemod.nro`)**: Bao phủ toàn bộ thông số người chơi (`CharacterSave`, `AccountSave`, `CharacterRecord`) và toàn bộ tỉ lệ / GM flags của server cục bộ (`mod_rates.json`, `CombatRuntime.Gm*`, `SkillExp.ExpRate`, `RefineSystem`, `LootRoller`, `GmPanel`).

---

## Lộ trình 7 Giai đoạn

### Giai đoạn 0: Thẩm định tài nguyên, ELF64 & IL2CPP v39 (Hoàn tất)
- Phân tích `input/9D_Mobile_Test_0.3.61.apk` (ARM64-v8a, Unity `6000.3.27f1`, IL2CPP metadata v39 không mã hóa, 657 class `NineD.*`, 69 AssetBundle ~1.94 GB gồm 11 bản đồ).
- Tạo bộ công cụ trong `tools/`:
  - `tools/audit_apk.py`: xuất ma trận 502 symbol `UNDEF` (`temp/symbol_matrix.md`) — 439 có trong `sd2-nx`, 406 có trong `cwkingdom_nx`, 57 liên kết nội bộ giữa các `.so`, chỉ còn 6 symbol mới cần shim/stub.
  - `tools/dump_il2cpp_v39.py`: dump type/field/method/RVA (`temp/il2cpp_v39_dump.txt`) và sinh `tools/hook_manifest.json`.
  - `tools/extract_game_dbs.py`: giải nén `data_text_0.bundle` và `shared_text_0.bundle` (`assets/itemdb/item_db_unity.txt` 1.74 MB).
  - `tools/update_from_apk.py` & `tools/crash_decode.py`: công cụ cập nhật APK mới & giải mã crash log.

### Giai đoạn 1: Khung Loader ARM64 + Debug Log + Crash Handler (Milestone 1)
- Xây dựng `work/game_nx/` kế thừa nền tảng `sd2-nx` + `cwkingdom_nx` (MIT):
  - `debug_log.c/.h` (ghi `sdmc:/switch/9dragons_nx/logs/latest.log`, `fflush`/`fsync`, ring buffer 256 dòng, `debug.cfg`, `Exit OK`).
  - `crash_handler.c/.h` (`__libnx_exception_handler`, dump thanh ghi `X0..X30`, `PC/LR/SP`, quy đổi `module + offset`, stack trace, giữ tối đa 5 `crash_*.log`).
  - `so_util.c/.h`, `dl_emu.c/.h`, `vmem.c` với vùng VA >= 256 MB cho 6 thư viện `.so` (`libil2cpp.so` 74.8 MB + `libunity.so` 23.0 MB + `libc++_shared.so` + `lib_burst_generated.so` + `libgame.so` + `libmain.so`).
  - `vapk.c/.h`, `android_fs.c/.h`, `libc_shim.c/.h`, `imports.c/.h`, `jni_fake.c/.h`, `fmod_audio.c/.h`, `nd_il2cpp.c/.h`.
- **Kiểm chứng**: Build sạch `work/game_nx/9dragons_nx.nro` trên `devkitA64`; test trên Switch ở Title Override để kiểm tra nạp 6 `.so` + `vapk` + `latest.log`.

### Giai đoạn 2: Bring-up Unity 6000.3.27f1, GLES3 (`switch-mesa`) & FMOD Audio
- Hoàn thiện boot Unity 6 (`JNI_OnLoad`, `initJni` 4 tham số, `nativeRecreateGfxState`, `nativeUnityPlayerSetRunning(true)`, vòng lặp `nativeRender`).
- Xử lý cầu nối `UnityPlayerGameActivity` / `libgame.so` (nếu `libunity.so` yêu cầu trong runtime) và FMOD (`org/fmod/FMODAudioDevice` → `audren`/SDL2 audio).
- **Kiểm chứng**: Vào được màn hình logo/đăng nhập của `9D Origin` có hình + tiếng trên Switch thật.

### Giai đoạn 3: Chế độ Offline 100% & Lưu Save Game trên thẻ nhớ
- Đọc/lưu toàn bộ tiến trình vào `sdmc:/switch/9dragons_nx/saves/` (`9D_characters.json`, `account_save.json`, `char_<id>.json`).
- Giải quyết đường đi `GameBackend.get_Current()` (`RemoteBackend` mặc định `http://localhost:5080`) + `FrontEndFlow`:
  - Triển khai **local HTTP loopback stub ngay trong tiến trình `.nro` (`127.0.0.1:5080`)** qua socket shim + reflection hook `NineD.Service.GameBackend` / `Progression.ServerOwnsExp = false` / `ZoneSession.RestoreLocalMobs()`, giúp đăng nhập, tạo/xóa nhân vật, vào 11 map, đánh quái, lên cấp, nhặt đồ, làm quest, học võ, dùng kho và luyện vũ khí hoạt động **hoàn toàn offline trong Airplane Mode**.
- Rà soát và mở khóa từng nhánh báo `"chưa có trong bản offline"` (quest `RankDecide`, `LifeClient`, kho đồ/luyện đồ).

### Giai đoạn 4: Hệ thống Mod Rates Runtime & Hook Admin (`mod_rates.json`)
- Đọc `sdmc:/switch/9dragons_nx/saves/mod_rates.json` và áp dụng bằng **reflection theo tên** + ARM64 runtime hook an toàn:
  - **% EXP quái**: `CombatRuntime.GmExpMul` + `Progression.ComputeKillExp` / `AdjustKillExp`.
  - **% EXP kỹ năng**: `CombatRuntime.GmSkillExpMul` + `SkillExp.ExpRate`.
  - **% Rơi đồ & Rơi vàng**: `CombatRuntime.GmDropMul` + `LootRoller.DropPpm` / `IDropOverrides.GoldAmountMul`.
  - **% Luyện vũ khí / Y phục**: hook `RefineSystem.Refine` / `RefineSystem.ShownChance` / `ClothRefine.Roll`, kèm cờ **không vỡ (`refine_no_break`)** và **không tụt cấp (`refine_no_downgrade`)**.
  - **Tiện ích GM / Server**: `enable_gm_panel` (`GameBackend.GmRole = "admin"`, mở `NineD.UI.GmPanel`), `gm_max_damage` (`CombatRuntime.GmMaxDamage`), `gm_no_cooldown`, `gm_god_mode` (`GmPanel.GodMode`), `gm_lock_hp_mp` (`GmPanel.LockFullHpMp`), `gm_clock_speed` (`GmClockSpeed`), `elixir_tox_disable`, `bag_capacity_override`, `storage_slots_override`.

### Giai đoạn 5: Điều khiển Switch, Preset Đồ họa Lần Đầu & Tối ưu RAM/FPS
- Map Joy-Con / Pro Controller (analog trái di chuyển, analog phải xoay camera / con trỏ chuột ảo, phím bấm gán vào QuickBar, mục tiêu, nhặt đồ, khinh công, menu) kết hợp cảm ứng gốc, cấu hình qua `controls.ini`.
- Preset Switch chỉ áp dụng lần đầu (khi chưa có `PlayerPrefs`/config lưu trước đó): `9d_res`, `9d_msaa=0`, `9d_ssao=0`, giữ nguyên khả năng chỉnh lại trong Options của game.
- Kiểm thử chuyển đổi Handheld ↔ Docked và chuyển liên tục qua 11 map không rò rỉ bộ nhớ.

### Giai đoạn 6: App Homebrew Mod Save & Server Rates (`9d_savemod.nro`)
- Xây dựng ứng dụng độc lập trong `work/savemod_nx/` (C++17 + SDL2 + Dear ImGui + font tiếng Việt + `nlohmann/json`):
  - **Quản lý Save & Auto-Backup**: Tự sao lưu trước khi sửa, khôi phục 1 chạm.
  - **Tab Nhân vật (`CharacterSave`)**: Tên, giới tính, ngoại hình (`face`, `hair`, `outfit`), môn phái (`clan`, `clanName`), chức trách (`classId`, `grade`), Level, EXP, máu/nội lực gốc & hiện tại (`hp`, `mp`, `baseLife`, `baseForce`, `baseConc`), nội/ngoại thương (`externalInjury`, `internalInjury`), linh dược (`elixirBonus`, `elixirMaxGrade`, `elixirTox`), điểm tiềm năng (`freePoints`), điểm thành tựu (`masteryPoints`), `spentPoints`, `allocStr/Dex/Int/Zen/Con`, `luck`, bạc (`gold`), cống hiến (`contribution`), danh tiếng/ác danh (`fameBook`), huyết điểm (`bloodPoint`), `masterPoints`, `bagCapacity`, `playSeconds`, vị trí & điểm hồi sinh (`scene`, `x`, `y`, `z`, `respawnScene`).
  - **Tab Tài khoản & Kho (`AccountSave`)**: Kim Long (`kimLong`), Bạc trong kho (`storageGold`), số ô kho (`storageSlots`), thời hạn kho (`storageExpiryUtc`), chỉnh toàn bộ vật phẩm trong `storage`.
  - **Tab Hành trang & Trang bị (`SaveItem`)**: Duyệt túi (`bag`) và trang bị (`worn`) theo **tên tiếng Việt từ `item_db_unity.txt`**, thêm/xóa item, sửa số lượng (`qty`), **cấp luyện vũ khí/y phục (`refine`, `extreme`)**, lỗ ngọc (`holes`, `gems`, `gemRec`), độ bền (`durCur`, `durMax`), dòng thuộc tính ẩn/luyện (`optState`, `optValue`, `optGrade`, `optLevel`, `optRefine`, `optLock`, `sealSlots`), `cuuThan`, `bound`.
  - **Tab Kỹ năng & Nhiệm vụ (`skills`, `skillStep`, `skillExp`, `mastery`, `quests`, `collectionsDone`)**: Mở khóa/chỉnh tầng chiêu thức, điểm kinh nghiệm chiêu, tiến độ sưu tập & nhiệm vụ.
  - **Tab Tỉ lệ Server & GM (`mod_rates.json`)**: Thanh trượt trực quan cho % EXP quái, % EXP kỹ năng, % Rơi đồ, % Rơi vàng, % Luyện vũ khí, công tắc Chống vỡ / Chống tụt cấp, GodMode / Lock HP-MP / Max Damage / No Cooldown / Bật `GmPanel` gốc / Tốc độ đồng hồ game.

### Giai đoạn 7: Đóng gói, Kiểm thử Toàn diện & Tài liệu
- Đóng gói hoàn chỉnh tại `output/9dragons_nx/` (`9dragons_nx.nro`, `9d_savemod.nro`, các `.so`, loose `assets/`, `saves/`, `logs/`, `debug.cfg`, `controls.ini`, `HUONG_DAN_CAI_DAT.txt`).
- Hoàn thiện `technical.md`, `HUONG_DAN_CAI_DAT.txt`, và kiểm thử quy trình `tools/update_from_apk.py` giả lập nâng cấp APK.
