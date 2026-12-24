**Tiếng Việt** | [English](README.en.md)

# 9Dragons NX (Cửu Long Tranh Bá — Phiên Bản Nintendo Switch Homebrew)

Bản port offline dành cho máy Nintendo Switch đã hack của tựa game kiếm hiệp kinh điển **9Dragons (Cửu Long Tranh Bá)** (`9dragons_nx.nro`), đi kèm công cụ chỉnh sửa file save & thông số server offline song ngữ Việt/Anh (**9Dragons Admin Tool**, `9d_admin.nro`).

> **Ghi chú:** Xây dựng trên nền devkitA64 / libnx / deko3d cùng lớp tương thích runtime Android-ARM64 (`libil2cpp.so` + `libunity.so` + các hook native/IL2CPP tùy biến) nhằm phục vụ trải nghiệm offline một người chơi trên Nintendo Switch.

---

## Tính Năng Nổi Bật

### Game Client (`9dragons_nx.nro`)
- **Chơi Offline Hoàn Chỉnh**: Giả lập máy chủ cục bộ cho toàn bộ luồng tạo nhân vật, đăng nhập, chuyển map, spawn quái & AI chiến đấu, nhiệm vụ, võ công, linh dược, cường hóa/khảm nạm, danh hiệu, hòm thư và sự kiện.
- **Tự Động Lưu An Toàn (`saves/`)**: Tự động lưu có debounce khi thay đổi hành trang, trang bị, võ công, thành tựu, cấp độ, nhiệm vụ, danh vọng, danh hiệu, thư tín, kho tài khoản — đồng thời móc nối hook thoát/vào chế độ ngủ/nhấn HOME để không mất dữ liệu khi đóng ứng dụng.
- **Hỗ Trợ Tay Cầm Thuận Tiện**: Điều khiển di chuyển, xoay camera, chuyển trang chiêu thức, Khinh Công, Vận Công, mở túi đồ/nhân vật và thao tác **`A`** ngữ cảnh thông minh (Nói chuyện NPC / Nhặt đồ rơi / Đánh quái gần nhất).
- **Đồng Bộ HUD & Hồi Chiêu Chuẩn Xác**:
  - Hiển thị animation đếm ngược hồi dược phẩm đồng bộ trên toàn bộ các ô thuốc cùng loại trong ba lô.
  - Hiển thị đếm ngược hồi chiêu võ công và đồng bộ điểm kinh nghiệm võ công (`SkillExp.ExpRate`).
  - Bổ sung đồng bộ điểm Huyết (`BloodPointHud`), Nộ khí (`Fury`), cơ chế `HoaHauDan`, thẻ đổi tên/vé (`ChangeTickets`, `RenameCard`) và fix khung hiển thị ô quà (`GameWindows.TryPearl`).
- **Thiết Lập Đồ Họa Mặc Định & Ép Xung An Toàn**: Chuyển sang trình dựng hình **deko3d Maxwell native** (`dkgles3` + `shaders.dkpack`, không dùng Mesa/Nouveau), tích hợp ép xung an toàn (`CPU 1224 MHz / GPU 460 MHz` ở chế độ cầm tay, tự trả về mặc định khi thoát/sleep/HOME) và cấu hình đồ họa mặc định chất lượng cao 60 FPS (`Độ phân giải Gốc`, `Địa hình & Hiệu ứng Rất cao`, `MSAA 4x`, `60 FPS`, `Phản chiếu`, `Hậu kỳ / Bloom`, `Lọc màn hình 100`, `Loá sáng`, `Bóng nhân vật`, `Đồ họa mới`, `Cỏ 69 + lay động`, `Độ sáng 47`).
- **Màn Hình Khởi Động 3 Giây Mã Hóa**: Hiển thị ảnh khởi động 3 giây trước khi nạp Unity runtime.

### Công Cụ Admin (`9d_admin.nro`)
- **Song Ngữ Việt / Anh**: Chuyển đổi ngôn ngữ tức thì bằng nút **`R3`** (ấn cần Analog phải), chạm nút **`[VI] R3` / `[EN] R3`** trên thanh tiêu đề hoặc dòng đầu tiên trong tab **Hệ Thống / System**; tự động lưu tùy chọn vào `admin_lang.cfg`.
- **Công Cụ Save Editor Trên PC (`9D_SaveEditor_PC.exe`)**: Phiên bản chạy trực tiếp trên Windows để mở thư mục `saves/` trên PC, thừa hưởng toàn bộ tính năng của bản Switch cùng giao diện kéo-thả, bảng icon màu phẩm chất và thao tác hàng loạt bằng chuột/phím.
- **7 Tab Quản Lý Toàn Diện**:
  - **Nhân Vật (`Char`)**: Tạo mới, nhân bản, chuyển đổi, đổi tên (hỗ trợ tiếng Việt Unicode), dịch chuyển map, chỉnh Level, EXP, Bạc, Kim Long, điểm tiềm năng/thành tựu, HP/MP, nội ngoại thương, Huyết điểm, mở rộng ô túi & kho.
  - **Danh Hiệu (`Title`)**: Chỉnh Thiện Danh, Ác Danh, rửa Ác Danh, PK Thắng/Thua và duyệt ban toàn bộ 656 danh hiệu (có bộ lọc theo **Phái**).
  - **Vật Phẩm (`Bag`)**: Quản lý Hành Trang, Đang Mặc, Kho Tài Khoản; hỗ trợ phân loại đầy đủ (**Vũ Khí**, **Áo**, **Quần**, **Đai / Bao Tay**, **Giày**, **Phụ Kiện**, **Set Trang Bị** theo bộ cộng hưởng, **Ngoại Trang**, **Bí Kíp**, **Đan Dược**, **Đá Khảm**, **Linh Dược**, **Nhiệm Vụ**, **Nguyên Liệu**, **Túi Đeo**); hiển thị chi tiết chỉ số & **màu phẩm chất** trong tên đồ, lọc theo **Phái (`[-]`)** / **Giới tính (`[+]`)**, và **chọn nhiều món** để thêm/xóa hàng loạt.
  - **Server (`Server`)**: Tùy chỉnh tỉ lệ EXP quái, EXP võ công, tỉ lệ rơi đồ/bạc, tỉ lệ cường hóa & chống vỡ/tụt cấp, giới hạn cấp, thời gian hồi sinh quái & Boss (`mod_rates.json`).
  - **Admin (`GM`)**: Mở khóa bảng GM gốc trong game, Bất tử, Khóa HP/MP, 1 Hit Max Damage, Không Hồi Chiêu, Không tăng độc dược, Tự nhặt đồ, tốc độ chạy/game, và gửi thư kèm quà vào Hòm Thư.
  - **Sự Kiện (`Event`)**: Bật/tắt hoặc chỉnh sửa phần thưởng và giftcode của các sự kiện offline.
  - **Hệ Thống (`Sys`)**: Đổi ngôn ngữ giao diện, tạo/khôi phục snapshot thư mục `saves/`, xem nhanh `logs/latest.log`, bật/tắt cờ `debug.cfg`.

---

## Hướng Dẫn Thao Tác Nút & Cảm Ứng

### 1. Trong Game (`9dragons_nx.nro`)

| Nút / Thao Tác | Chức Năng |
| :--- | :--- |
| **`Analog Trái` (Left Stick)** | Di chuyển nhân vật |
| **`Analog Phải` (Right Stick)** | Xoay góc nhìn camera |
| **`A`** | Hành động ngữ cảnh theo khoảng cách gần nhất: **Nói chuyện NPC** (khi icon thoại đang hiện) / **Nhặt vật phẩm rơi** gần nhất / **Đánh thường quái** gần nhất |
| **`ZL`** | Vận Công / Vận Khí (hồi phục HP / MP) |
| **`ZR`** | Bật / Tắt Khinh Công |
| **`L3` (Ấn Analog Trái)** | Chuyển về trang thanh kỹ năng trước (QuickBar) |
| **`R3` (Ấn Analog Phải)** | Chuyển sang trang thanh kỹ năng tiếp theo (QuickBar) |
| **`+` (Plus)** | Mở / Đóng Túi Đồ (Hành trang) |
| **`-` (Minus)** | Mở / Đóng bảng Nhân Vật |
| **Màn hình cảm ứng** | Hỗ trợ đa điểm (tối đa 4 ngón) thao tác toàn bộ HUD, thanh chiêu thức, dược phẩm, nhiệm vụ, bản đồ, cửa hàng và hội thoại |

### 2. Trong Công Cụ Admin (`9d_admin.nro`)

| Nút / Thao Tác | Chức Năng |
| :--- | :--- |
| **`L` / `R`** | Chuyển qua lại giữa 7 tab chính (Nhân Vật, Danh Hiệu, Vật Phẩm, Server, Admin, Sự Kiện, Hệ Thống) |
| **`D-Pad Lên / Xuống`** | Di chuyển chọn dòng (`ZL` / `ZR` cuộn nhanh theo trang khi ở kho vật phẩm / danh hiệu) |
| **`D-Pad Trái / Phải`** | Tăng / giảm giá trị trực tiếp (giữ thêm **`ZR`** để chỉnh theo bước **`×10`**) |
| **`A`** | Chỉnh sửa / mở bàn phím nhập / xác nhận / mở chi tiết mục đang chọn |
| **`B`** | Quay lại / đóng hộp thoại |
| **`X`** | Thêm mới / mở kho vật phẩm / kho danh hiệu / soạn thư / nhập từ khóa tìm kiếm trong hộp thoại |
| **`Y`** | Chuyển tab phụ (Hành Trang ↔ Đang Mặc ↔ Kho TK; Thiện Danh ↔ Danh Hiệu; Quyền GM ↔ Hòm Thư) hoặc thao tác nhanh (nạp Gói VIP ở tab Nhân Vật, đặt lại bộ lọc tìm kiếm) |
| **`L` / `R`** / **`-` / `+`** (trong hộp thoại tìm kiếm) | Khi mở Kho Vật Phẩm / Danh Hiệu: nhấn **`[-]`** (hoặc chạm) để lọc theo **Phái**, nhấn **`[+]`** để lọc theo **Giới tính**, hoặc dùng **`L` / `R`** để chuyển bộ lọc |
| **`ZL`** | Mở hộp thoại Quản Lý Nhân Vật (`A` Chọn, `X` Tạo mới, `Y` Nhân bản, `-` Xóa) |
| **`R3` (Ấn Analog Phải)** hoặc chạm **`[VI] R3` / `[EN] R3`** | Đổi ngôn ngữ giao diện **Tiếng Việt ↔ English** (tự động lưu vào `admin_lang.cfg`) |
| **`+` (Plus)** | Lưu toàn bộ thay đổi xuống thẻ nhớ (`saves/`) |
| **`-` (Minus)** | Thoát công cụ Admin (hoặc xóa nhân vật khi đang ở hộp thoại Quản Lý Nhân Vật) |
| **Màn hình cảm ứng** | Chạm để chọn/mở dòng, chạm các nút chức năng trên thanh tiêu đề/chân trang, vuốt danh sách hoặc kéo thanh cuộn bên phải |

---

## Thay Đổi Phiên Bản v1.0.9

### Game Client (`9dragons_nx.nro` — NACP `1.0.9`)
- **Chính thức chuyển sang trình dựng hình `deko3d` native (`dkgles3`)**: Thay thế hoàn toàn `switch-mesa` bằng `deko3d` + gói shader biên dịch sẵn `shaders.dkpack` (0 symbol Mesa/Nouveau), tăng mạnh FPS và độ ổn định.
- **Tích hợp ép xung an toàn (`clkrst`)**: Tự động boost **CPU `1224 MHz` / GPU `460 MHz`** (giữ nguyên GPU 768 MHz khi Dock), tự động hoàn trả xung gốc khi mất focus / sleep / nhấn HOME / thoát game.
- **Thiết lập đồ họa mặc định mới (60 FPS chất lượng cao)**: `Độ phân giải Gốc`, `Địa hình & Hiệu ứng Rất cao`, `MSAA 4x`, `60 FPS`, `Phản chiếu`, `Hậu kỳ / Bloom`, `Lọc màn hình 100 (k 0.750)`, `Hiệu ứng loá sáng`, `Bóng nhân vật`, `Đồ họa mới`, `Số lượng cỏ 69 (tầm 80 m) + Cỏ lay động`, `Độ sáng 47 (gamma 1.21)`.
- **Sửa triệt để lỗi đồ họa `deko3d`**: Xóa bỏ hoàn toàn sọc xanh nhấp nháy 4×8 trên Switch thật (biên dịch shader bằng `uam` đã vá lỗi dual-issue/barrier), khắc phục sai texture địa hình (Thạch Gia Trang) và nâng bảng FBO lên `1024` slot giúp sửa lỗi bóng nhân vật/quái bị sọc/khối đen ở các map đông quái (Đại Đồng...).
- **Dọn log chẩn đoán tạm thời**: Gỡ bỏ toàn bộ log debug 1 lần (`GF#0`, `TF#0`, `FRAME`, `UP`) cho bản phát hành sạch.

> **Lưu ý khi nâng cấp từ v1.0.7 / v1.0.8:** Phiên bản v1.0.9 **bắt buộc** cần cả `9dragons_nx.nro` và file `shaders.dkpack` đi kèm trong `base.zip` hoặc `update_from_v1.0.7_v1.0.8.zip`.

---

## Thay Đổi Phiên Bản v1.0.8

### Game Client (`9dragons_nx.nro` — giữ NACP `1.0.7`)
- **Sửa lỗi cường hóa tại NPC thợ rèn (Mạc Thái Lan...)**: Khắc phục lỗi *"Chưa kết nối máy chủ."* khi **Tinh Luyện Vũ Khí**, **Tinh Luyện Y Phục** và **Mở / Đổi Ẩn Thuộc Tính (Khảm Ấn)** — hoạt động đầy đủ offline kèm thanh chạy tinh luyện, hiệu ứng và tự động lưu nhân vật.
- **Sửa lỗi kẹt cầu thang Bá Vương Động (Tầng 3 → Tầng 4)**: Đi qua cổng từ tầng 3 xuống tầng 4 sẽ đặt nhân vật ngay nền hành lang thoáng ở chân cầu thang tầng 4, không còn bị kẹt dưới gầm cầu thang.
- **Sửa lỗi icon Boss trên Minimap (Bá Vương Động & các map khác)**: Loại bỏ các icon Boss đỏ hiển thị nhầm cho quái ảnh/miniboss và spawner chưa xuất hiện, chỉ giữ lại đúng các Boss thực sự (như *Vệ Tướng Quân* tầng 4 và các Boss dã ngoại lớn).
- **Sửa lỗi thỉnh thoảng mở game bị đen màn hình**: Tăng vùng nhớ khởi tạo luồng khi khởi động, khắc phục tình trạng thỉnh thoảng mở game bị treo màn hình đen và văng khi nhấn nút HOME.

---

## Thay Đổi Phiên Bản v1.0.7

### Game Client (`9dragons_nx.nro`)
- **Hệ thống 44 Linh Thú (Pet 3D) offline**: Triệu hồi tối đa **3 Linh Thú cùng lúc** (phím `L` hoặc nút **Linh Thú**), gồm **4 Linh Thú Tuyệt Thế** (*Lãnh Mỹ, Lãnh Mỹ Bikini, Xà Hạt Mỵ Cơ, Bạch Phát Ma Nữ*), tự đánh mục tiêu, tự nhặt đồ, chỉnh kích thước, nâng cấp (`1–99`), cường hóa (`+0..+15`), cộng chỉ số trực tiếp và **6 Kỹ năng Hộ vệ** có icon buff 30 phút. **Hồn năng**, **Hồn Năng Cầu** và **Đồ giám khuếch trương phù** rơi từ quái/boss và bán tại NPC Ngân lượng.
- **Trang bị, Vũ khí & Võ công 9Dragons Awaken**: Thêm **20 Ngoại Trang Awaken**, **20 Vũ khí Awaken**, **20 Vũ khí Dark Soul & Eclipse** (icon chuẩn PC), **10 tuyệt kỹ vũ khí 12 thành**, **2 đại chiêu AoE**, Khinh công *Vô Ảnh Hưởng Tiễn* và mở cường hóa lên **`+25` (`+20+5`)** kèm hiệu ứng mới cho `+21..+25`.
- **202 võ công tầng cao 6 môn phái & võ công đặc biệt**: Mở khóa trọn bộ võ công tầng cao học trực tiếp tại NPC Sư phụ 6 phái, cùng **9 võ công đặc biệt**, **11 tuyệt kỹ giang hồ** và bộ bí kíp tương ứng.
- **Hào quang Ngoại Trang & Đồ Giám offline**: Thêm **15 bộ hào quang** cho hơn **168 ngoại trang**, mở khóa **Đồ Giám** offline và hiển thị cấp thành (`1–12`) ngay trên thanh kỹ năng.
- **Sửa lỗi (so với v1.0.6)**: Sửa bản đồ hiện icon Boss giả; sửa nút **`A`** tự đánh thường khi đang chọn Chiêu Thức Kỹ; sửa crash **Thanh Long Bảo Rương** / uống Linh Dược lúc bật *Không tăng độc tố*; sửa mất hiệu ứng/kỹ năng vũ khí trên `+20`, **Lọc màn hình** tự tắt khi khởi động lại, khựng lần đầu khi ra chiêu/Khinh Công; khôi phục model 3D, chỉ số, biểu tượng và động tác đánh cho hơn **600 trang phục/ngoại trang** (*Hàn Tích, Hoàng Long Y, Hắc Long Y, Diêm La y, Huyết Tiên y...*) và hàng trăm vũ khí cũ; sửa vòng hào quang dưới chân **Tu La Ma Hậu Y** bị méo, lơ lửng và bị cắt trên địa hình dốc.
- **Tối ưu hiệu năng**: Build với LTO + PGO (`render_scale=0.85`) giúp chiến đấu và chuyển cảnh mượt hơn.

### Công Cụ Admin (`9d_admin.nro`) & Save Editor PC (`9D_SaveEditor_PC.exe`)
- Thêm ảnh xem trước 2D, nhãn **(Đã có) / (Đã học)**, thêm nhiều vật phẩm liên tiếp, hỗ trợ cường hóa đến **`+25`**, đồng bộ icon Dark Soul/Eclipse, 26 bí kíp mới, chỉ số trang bị Awaken, mục **Linh Thú & Đồ Giám** và chỉnh trực tiếp **Vải Đồ Giám**.

---

## Thay Đổi Phiên Bản v1.0.6

### Game Client (`9dragons_nx.nro` — giữ NACP `1.0.5`)
- **Map mới — Côn Lôn Sơn (`ConLon_Play`)**: Hoàn thiện địa hình, quái vật, boss, NPC (tên, danh hiệu, icon chức năng, cửa hàng, hội thoại) và 4 điểm dịch chuyển tiêu cục (*Đông Đạo Thiên Đường*, *Thăng Thiên Đường Môn*, *Dược Thôn*, *Bến Đò*).
- **Sửa lỗi & Ổn định chuyển map**: Sửa lỗi crash khi chuyển map từ Côn Lôn Sơn sang map khác (như Viêm Ma Sơn); bổ sung cơ chế quản lý tải map tổng quát và bảo vệ `DestroyWorld` giúp hạn chế crash khi chuyển cảnh.
- **Sửa Tiêu Cục Bá Vương Động**: Sửa lỗi *"Di chuyển tiêu cục thất bại."* khi dùng vé di chuyển làng tới Bá Vương Động (tầng 3 và Lối vào Bá Vương Quyết).

### Công Cụ Admin (`9d_admin.nro`) & Save Editor PC (`9D_SaveEditor_PC.exe`)
- Bổ sung map **Côn Lôn Sơn (`ConLon_Play`)** vào danh sách dịch chuyển và cập nhật dữ liệu vật phẩm mới.

---

## Thay Đổi Phiên Bản v1.0.5

### Game Client (`9dragons_nx.nro` — NACP `1.0.5`)
- **Mở khóa & Sửa lỗi các Map Lớn**: Khắc phục crash tràn RAM khi tải **Bắc Hải Băng Cung** và **Tây Tạng**; sửa lỗi *"Di chuyển tiêu cục bị thất bại."* để dịch chuyển trực tiếp tới **Lâu Lan** (hỗ trợ đầy đủ 5 điểm đến).
- **Tối ưu FPS Toàn Bộ Map (Giữ Nguyên Đồ Họa)**: Giới hạn tầm nhìn camera mặc định ở `150m` (`view_distance=150` trong `debug.cfg`, chỉnh `0` để về mặc định gốc) kèm kéo đồng bộ sương mù tự nhiên, giúp tăng FPS rõ rệt khi quay góc nhìn xa trên mọi bản đồ mà không làm giảm chất lượng chi tiết gần/trung.
- **Hiển thị Icon Boss trên Minimap & Map Lớn**: Hiển thị icon đầu lâu đỏ đánh dấu vị trí Boss dã ngoại trên cả minimap và bản đồ lớn giống bản mobile (giữ nguyên cơ chế & thời gian hồi sinh gốc).
- **Thoát Phụ Bản An Toàn & Chống Mất Save**: Nếu thoát game hoặc gặp sự cố khi đang ở trong phụ bản (Tử Vong Cốc/Sinh Tử Quyết, Diêm Vương Cốc, Ngục Băng Giá, Hoàng Kim Thành, Kim Vương/Hắc Chu...), nhân vật tự động quay về map bên ngoài tương ứng khi vào lại game và không lưu vàng/vật phẩm nhặt giữa chừng trong phụ bản; đồng thời bổ sung cơ chế chống ghi đè mất đồ/vàng/nhiệm vụ.

### Công Cụ Admin (`9d_admin.nro`) & Save Editor PC (`9D_SaveEditor_PC.exe`)
- **Cập nhật Map Lâu Lan**: Bổ sung **Lâu Lan (`LauLan_Play`)** cùng tọa độ mặc định vào danh sách dịch chuyển trên cả bản Switch và PC.

### Trạng Thái Các Map Còn Lại
- Các map **Côn Lôn Sơn**, **Đông Thần Điện**, **Tây Thần Điện** hiện chưa có dữ liệu gói map cục bộ.

---

## Thay Đổi Phiên Bản v1.0.4

### Game Client (`9dragons_nx.nro` — NACP `1.0.4`)
- **Sửa lỗi Đóng góp môn phái**: Đóng góp bạc/vật phẩm vào môn phái hoạt động bình thường, không còn báo lỗi *"Chưa kết nối máy chủ."*
- **Sửa lỗi Học kỹ năng môn phái**: Cho phép học chiêu thức ngay khi đạt đủ cấp độ yêu cầu, đồng thời hiển thị đầy đủ phân loại kỹ năng và cảnh giới/cấp độ yêu cầu trên giao diện học võ công.
- **Giữ % thanh Nộ khi thoát game**: Lưu và khôi phục chính xác mức % Nộ đang có khi thoát ra vào lại game.
- **Sửa vũ khí Đao bị đánh tay không**: Sửa lỗi một số thanh Đao (Ma Giáo) khi trang bị vào nhân vật lại xuất chiêu đấm tay không.
- **Âm thanh NPC & Bản đồ**: Bổ sung âm thanh khi trị thương và sửa vũ khí tại NPC; khắc phục lỗi âm thanh môi trường (tiếng sói hú, chim ưng...) bị lặp lại liên tục.
- **Điều hướng hội thoại NPC bằng Joy-Con**: Hỗ trợ dùng Analog/D-Pad trái để di chuyển qua các mục nhiệm vụ, mua bán, chữa trị, rèn/sửa, trò chuyện, kết thúc và bấm **`A`** để chọn.
- **Mở rộng tầm Auto Đánh & Hỗ trợ gói Map mới**: Tăng bán kính tự tìm quái đánh tự động, nạp đầy đủ toàn bộ 31 gói map cục bộ từ Data Pack, đồng thời tối ưu dọn bộ nhớ khi chuyển map.

### Công Cụ Admin (`9d_admin.nro`) & Save Editor PC (`9D_SaveEditor_PC.exe`)
- **Ra mắt Save Editor cho PC (`9D_SaveEditor_PC.exe`)**: Ứng dụng chạy trên Windows mở trực tiếp thư mục `saves/` với đầy đủ tính năng tương đương bản Switch, song ngữ Việt/Anh và hiển thị **màu phẩm chất** trong tên trang bị/vũ khí/ngoại trang.
- **Bổ sung mục Đai & 7 Tab vật phẩm mới**: Thêm mục **Đai / Bao Tay** cùng các tab **Bí Kíp**, **Đan Dược**, **Đá Khảm**, **Linh Dược**, **Nhiệm Vụ**, **Nguyên Liệu**, **Túi Đeo**.
- **Hoàn thiện Set Trang Bị Cộng Hưởng**: Tách riêng mục **Set Trang Bị** gom đúng nguyên bộ có kích hoạt cộng hưởng trang bị (hỗ trợ thêm nhanh cả bộ).
- **Chọn nhiều món & Hiển thị đầy đủ chỉ số**: Cho phép chọn nhiều vật phẩm cùng lúc để thêm hoặc xóa khỏi hành trang/kho; hiển thị chi tiết chỉ số **Phụ Kiện** / **Ngoại Trang** và sửa lỗi hiển thị sai icon / ẩn các item thử nghiệm không dùng được trong game.

### Data Pack — Bổ Sung 20 Map Mới (Tổng 31 Map)
- **Map chính & Luyện cấp**: Hàng Châu, Đại Đồng, Liêu Đông, Nam Xương, Tế Nam, Bá Vương Động, Bắc Hải Băng Cung, Tây Tạng, Lâu Lan.
- **Map phó bản, Boss & Đặc biệt**: Diêm Vương Cốc, Hắc Chu, Kim Vương, Hoàng Kim Thành, Ngục Băng Giá, Tỷ Võ Trường, Phó bản Boss Hàng Châu (2 map), Phó bản Boss Nam Xương (2 map), Phó bản Boss Liêu Đông.

### Trạng Thái & Vấn Đề Đã Biết (Sẽ Khắc Phục Ở Bản Tiếp Theo)
- Map **Bắc Hải Băng Cung** và map **Tây Tạng** hiện vẫn bị **crash** khi tải vào chơi trên Switch.
- Các map **Lâu Lan**, **Côn Lôn Sơn**, **Đông Thần Điện**, **Tây Thần Điện** hiện **chưa thể truy cập được**.
- Các vấn đề trên sẽ được tiếp tục kiểm tra và sửa trong bản cập nhật kế tiếp.

---

## Thay Đổi Phiên Bản v1.0.3

### Game Client (`9dragons_nx.nro` — giữ NACP `1.0.2`)
- **Sửa lỗi Icon NPC hiển thị thành ô vuông trắng trên Minimap & Map lớn mở rộng**: Gắn `HideFlags.HideAndDontSave` (`61`) cho cả `8` texture icon NPC `16×16` để không bị `Resources.UnloadUnusedAssets()` thu hồi ngay sau khi tải bản đồ; chuyển sang `Texture2D(16, 16, RGBA32, mipChain=false)` (`Clamp` + `Point`) kèm `Apply(false, false)`; kiểm tra con trỏ native (`+0x10`) và tự khôi phục texture khi cần; dọn bằng `Object.Destroy` trong `nd_reset_mini_npc_pool()` khi thu gọn/mở rộng bản đồ và kiểm tra `RawImage.get_texture()` trước khi bật hiển thị pin.

---

## Thay Đổi Phiên Bản v1.0.2

### Game Client (`9dragons_nx.nro` — NACP `1.0.2`)
- **Icon NPC theo chức năng trên Minimap & Map lớn mở rộng**: Tự sinh `8` texture pixel `16×16` phân biệt `Thợ rèn / Sửa đồ`, `Kho`, `Dược / Y quán`, `Cửa hàng`, `Dịch chuyển`, `Sư phụ / Môn phái`, `Sự kiện / Thu thập` (cùng chấm thoại nhỏ khi mở Map lớn `_miniExpanded`) qua `NpcRoleDatabase.Get(uid)` (fallback theo tên/chức danh tiếng Việt), hiển thị trên `_miniMapRt` theo tọa độ `MiniUV`.
- **Khóa chặt Balo theo túi đang gắn & Cảnh báo đầy túi**: Thay thế trực tiếp (`hook_arm64`) `PlayerItems.BagCellOpen`, `Inventory.FirstEmpty`, `Inventory.FreeCells` theo các túi đang trang bị (`Worn[23/24/21/22]`, giữ nguyên rương Kho NPC) và phát thông báo *"Túi đồ đã đầy, không còn chỗ trống."* khi nhặt đồ vượt quá sức chứa mở; vẫn giữ hiển thị các trang cũ đang còn sẵn vật phẩm để người chơi di chuyển/bán/cất kho mà không mất đồ.
- **Thanh Nộ mượt, cân bằng tốc độ tích & duy trì âm thanh suốt 50 giây**: Chặn cộng tràn khi thanh Nộ đang tự tụt ở `Mode 1`; hạ mức tích Nộ offline về `+25` đánh trúng / `+20` bị đánh / `+80` hạ quái (`Max = 10,000`, giữ chuẩn bản Mobile `Mode 1 = 200s`, `Mode 2 = 50s`); tự phát lặp `AngerFire01.wav` (`12.50s`) mỗi `12.4s` khi `Mode 2` còn trên `12s` (`Value > 2400`) để âm thanh không bị ngắt giữa chừng.
- **Hạ hàng Icon Buff ngang thanh HP**: Dịch `HudBuffBar` xuống `+ scale * 31.0f` (`+10` → `+41`), không còn che khuất chỉ số `[Lv]` của nhân vật.
- **Sửa Độ bền hiển thị lệch (`100`) & giữ chuẩn hao mòn Mobile**: Tự động chuyển các trang bị cũ bị kẹt `durMax == 100` (từ save cũ / `9d_admin` v0.1) sang đúng `dm` thực tế của `equip_rt` (chấm dứt lỗi hiển thị đầy nhưng nhấp nháy sắp hư và tụt quá nhanh), giữ nguyên tốc độ hao mòn chuẩn gốc Mobile v0.3.61 (`1×`).

### Công Cụ Admin (`9d_admin.nro` — NACP `0.2`)
- **Tôn trọng ô Balo đang mở**: `admin_add_item()` kiểm tra túi đang gắn ở `worn[23/24/21/22]` và báo đầy túi khi hết ô mở thay vì ghi tràn sang ô `50..124`.
- **Chuẩn hóa Độ bền vật phẩm**: Thêm đồ mới với mặc định `durCur = 0, durMax = 0` để game tự khởi tạo đúng `dm` từ `equip_rt`, sửa chức năng Phục hồi độ bền và hiển thị đúng giá trị UI `(v + 99) / 100`.

---

## Thay Đổi Phiên Bản v1.0.1

### Game Client (`9dragons_nx.nro` — NACP `1.0.1`)
- **Sửa lỗi Âm thanh Chiến đấu & Tự động đánh (Đao / Kỹ năng)**: Khắc phục tình trạng đánh trúng quái nhưng phát âm thanh vù gió như đánh hụt (cả khi đánh tay và khi treo Auto với vũ khí Đao / chiêu thức), sửa nhân vật nữ phát nhầm giọng nam (`CombatAudio.female`), tạo kênh `AudioSource` 2D ổn định và đảm bảo âm thanh chạy **Khinh Công** lặp liền mạch không bị ngắt nhịp.
- **Hiển thị đầy đủ Hiệu ứng ở Màn hình Chọn Nhân vật**: Hiển thị trọn vẹn hào quang cường hóa vũ khí (gồm cả cộng + cực hạn), hiệu ứng cường hóa trang phục (`Clothes >= +7`) và hiệu ứng hào quang đủ bộ set ngoài sảnh chọn nhân vật.
- **Animation Chuyển Thế Hòa Bình ↔ Chiến Đấu**: Bổ sung động tác rút/thu vũ khí mượt mà theo môn phái/giới tính/vũ khí khi bật tắt chế độ chiến đấu.
- **Sửa lỗi Mua / Bán Shop NPC Offline**: Xử lý trực tiếp thao tác mua và bán vật phẩm tại cửa hàng NPC (không còn báo lỗi *"Chưa kết nối máy chủ."*), tự đồng bộ tiền, âm thanh và lưu nhân vật.
- **Khóa Chéo Vận Công ↔ Khinh Công**: Chặn kích hoạt Khinh Công khi đang Vận Công và ngược lại (hỗ trợ cả nút tay cầm `ZR`/`ZL`, HUD cảm ứng và QuickBar), tránh xung đột trạng thái; bấm lại chính trạng thái đang bật để tắt bình thường.
- **Tối Ưu Hiệu Năng, Tải Map & Chống Khựng Lần Đầu**: Khôi phục đầy đủ `5/5` hook đếm ngược hồi chiêu (`ADRP` relocation), nâng cache `data_pack.bin` lên `128 MB`, thay bộ đệm đọc file bằng block cache `64 KB` bền vững (`512 KB` read-ahead tuần tự) kèm bộ nạp nền RAM tự động cho 14 gói bundle hành động (`~320.5 MB`), giúp loại bỏ hiện tượng khựng `~1.5 giây` ở lần đầu rút vũ khí / tấn công / dùng chiêu / khinh công / vận khí và tăng tốc tải map.
- **Đồ Họa Mặc Định v2**: Điều chỉnh cấu hình mặc định mượt hơn trên Switch (`Địa hình Trung`, `Khử răng cưa Tắt`, giữ `Độ phân giải Cao`, `Hiệu ứng Cao`, `30 FPS`).

### Công Cụ Admin (`9d_admin.nro`)
- **Bộ Lọc Theo Phái & Giới Tính**: Mở rộng nhận diện môn phái trong dữ liệu vật phẩm (`994` vật phẩm gắn thẻ môn phái rõ ràng trên tổng số `7,797` món), bổ sung thanh lọc song ngữ Việt/Anh theo **Phái** (`[-]`) và **Giới tính** (`[+]`) trong **Kho Vật Phẩm**, cùng bộ lọc **Phái** trong **Kho Danh Hiệu**.

---

## Hướng Dẫn Cài Đặt (Từ Release)

Tải đầy đủ các file nén tại trang [Releases](../../releases) (gói `packs_maps` được chia thành 2 phần để đáp ứng giới hạn `2 GiB` mỗi file của GitHub Releases; nếu đang dùng sẵn **v1.0.7** bạn chỉ cần tải gói cập nhật nhỏ `9dragons_nx_v1.0.8_update_from_v1.0.7.zip`):
1. `9dragons_nx_v1.0.8_base.zip` — gồm `9dragons_nx.nro`, `9d_admin.nro`, dữ liệu Linh Thú/icon mới (`data_pets*`, `data_awaken_icons.bin`), thư viện `.so`, font chữ, file cấu hình và dữ liệu `assets/` cơ bản.
2. `9dragons_nx_v1.0.8_packs_core.zip` — gồm `maps.json` và toàn bộ các gói dữ liệu lõi (giao diện, nhân vật, kỹ năng, hiệu ứng `data_fxv4_awaken.bundle`, âm thanh, vật phẩm...).
3. `9dragons_nx_v1.0.8_packs_maps_part1.zip` — bộ gói map phần 1.
4. `9dragons_nx_v1.0.8_packs_maps_part2.zip` — bộ gói map phần 2 (cùng phần 1 tạo thành đủ **39 gói map**, gồm cả map **Côn Lôn Sơn**).
5. `9dragons_nx_v1.0.8_pc_save_editor.zip` *(tùy chọn)* — công cụ **9D Save Editor PC** (`9D_SaveEditor_PC.exe`) dành cho Windows để chỉnh sửa trực tiếp thư mục `saves/` trên máy tính.

Giải nén toàn bộ các gói Switch (`base`, `packs_core`, `packs_maps_part1`, `packs_maps_part2`) vào **thư mục gốc của thẻ nhớ Switch (`sdmc:/`)**, chọn ghi đè/gộp thư mục khi được hỏi để có cấu trúc như sau:

```text
sdmc:/
└── switch/
    ├── 9dragons_nx/
    │   ├── 9dragons_nx.nro
    │   ├── debug.cfg
    │   ├── lib*.so
    │   ├── fonts/
    │   └── assets/
    │       ├── bin/
    │       ├── packs/
    │       └── *.json / *.txt
    └── 9d_admin/
        └── 9d_admin.nro
```

Khởi chạy **9Dragons NX** hoặc **9Dragons Admin Tool** trong Homebrew Menu (khuyên dùng chế độ giữ `R` mở game để có toàn quyền RAM — Applet Override).

---

## Tự Biên Dịch Từ Mã Nguồn

Yêu cầu cài đặt **devkitPro** (`devkitA64`, `libnx`, `deko3d`, `switch-tools`) trên MSYS2 hoặc Linux:

```bash
# Biên dịch 9dragons_nx.nro
cd work/game_nx
make -j4

# Biên dịch 9d_admin.nro
cd ../savemod_nx
make -j4
```

> Lưu ý: File `work/game_nx/source/nd_vidcal_lut.inc` được sinh cục bộ từ `startup.png` thông qua `tools/pack_startup_asset.py` và không đưa lên GitHub.

---

## Contributor

- https://github.com/BanhMi93P
