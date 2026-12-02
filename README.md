# GYRO DODGE - STM32F429 Discovery 🎮

![University](https://img.shields.io/badge/Trường-ĐH%20Công%20Nghệ%20Thông%20Tin-blue)
![Course](https://img.shields.io/badge/Môn%20Học-Thiết%20Kế%20Hệ%20Thống%20Nhúng-green)
![Status](https://img.shields.io/badge/Trạng%20Thái-Hoàn%20Thành-success)

> **"Rèn luyện phản xạ như một game thủ chuyên nghiệp."**
> Một tựa game sinh tồn trên nền tảng nhúng, lấy cảm hứng từ các minigame "Dodge" (né chiêu) trong Liên Minh Huyền Thoại, sử dụng cảm biến con quay hồi chuyển để điều khiển.

---

## 🎓 Thông Tin Sinh Viên

| Mục | Chi tiết |
| :--- | :--- |
| **Trường** | **Đại học Công nghệ Thông tin (UIT) - ĐHQG TP.HCM** |
| **Môn học** | **Thiết kế hệ thống nhúng (Embedded System Design)** |
| **Bài tập** | **Bài Lab / Đồ án môn học** |
| **Sinh viên** | **Hồ Thiện Nhân** |
| **MSSV** | **23521073** |

---

## 📖 Giới Thiệu

**Gyro Dodge** là dự án game được xây dựng trực tiếp trên kit phát triển **STM32F429I-Discovery**. Khác với các game truyền thống dùng nút bấm, dự án này tận dụng cảm biến **Gyroscope (L3GD20)** có sẵn trên mạch để mang lại trải nghiệm tương tác thực tế.

Người chơi phải nghiêng bo mạch để di chuyển nhân vật, né tránh các quả cầu lửa bay từ bốn phía và sử dụng kỹ năng đặc biệt để sống sót. Dự án thể hiện khả năng lập trình giao tiếp ngoại vi mức thấp (Low-level), xử lý đồ họa trực tiếp lên SDRAM và tối ưu hóa hiệu năng hệ thống.

---

## 🛠 Phần Cứng & Công Cụ

* **Vi điều khiển:** STM32F429ZIT6 (ARM Cortex-M4).
* **Board mạch:** STM32F429I-Discovery Kit.
* **Màn hình:** LCD TFT 2.4" tích hợp (Giao tiếp qua LTDC).
* **Cảm biến:** L3GD20 (Cảm biến con quay hồi chuyển MEMS).
* **Bộ nhớ:** SDRAM ngoài 64Mbit (Làm bộ đệm hiển thị Video).
* **Debug:** Cổng UART1 (PA9/PA10) để xuất log điểm số ra Terminal máy tính.

---

## 🎮 Gameplay & Hướng Dẫn

### 1. Mục tiêu
Bạn điều khiển chấm tròn màu **Xanh Cyan** (Player). Nhiệm vụ là sống sót càng lâu càng tốt trước sự tấn công dồn dập của các quả cầu lửa (**Fireballs**) bay ra từ mép màn hình.

### 2. Cơ chế điều khiển
| Hành động | Thao tác trên mạch | Mô tả |
| :--- | :--- | :--- |
| **Di chuyển** | **Nghiêng bo mạch** | Nghiêng mạch theo 4 hướng (Lên/Xuống/Trái/Phải). Cảm biến Gyro sẽ đọc vận tốc góc để di chuyển nhân vật mượt mà (có quán tính). |
| **Tốc Biến (Flash)** | **Nút User (Xanh dương)** | Dịch chuyển tức thời một đoạn ngắn theo hướng đang di chuyển để thoát hiểm (giống Tốc Biến trong LoL). Kỹ năng này có thời gian hồi chiêu. |
| **Reset Game** | **Nút User** | Nhấn lại nút User sau khi Game Over để chơi lại từ đầu. |

### 3. Trạng thái đèn LED
* 🟢 **LED Xanh sáng:** Kỹ năng Tốc Biến đã sẵn sàng.
* 🟢 **LED Xanh tắt:** Kỹ năng đang hồi chiêu.
* 🔴 **LED Đỏ sáng:** Game Over (Đã va chạm).

---

## 🐛 DevLog: Các Thách Thức & Giải Pháp Kỹ Thuật

Trong quá trình thực hiện bài lab này, em đã gặp phải nhiều lỗi nghiêm trọng liên quan đến phần cứng và thư viện. Dưới đây là nhật ký cách khắc phục (Bug Fixing):

### 1. Lỗi thiếu thư viện LCD
* **Vấn đề:** Khi bắt đầu project, việc hiển thị lên LCD gặp lỗi do thiếu các file thư viện BSP (`stm32f429i_discovery_lcd`, `sdram`). Code không biên dịch được hoặc màn hình trắng xóa.
* **Giải pháp:** Phải import thủ công đầy đủ các file `.c` và `.h` driver của màn hình và SDRAM vào project, đồng thời cấu trúc lại thư mục Include trong IDE.

### 2. Tràn bộ nhớ SDRAM (Memory Corruption)
* **Vấn đề:** Framebuffer được đặt tại địa chỉ SDRAM. Khi vẽ hình ở sát mép màn hình, thuật toán ghi đè lên các địa chỉ bộ nhớ nằm ngoài vùng quản lý, gây treo chip (Hard Fault) hoặc rác màn hình.
* **Giải pháp:** Viết hàm vẽ an toàn (`Safe Drawing`). Hàm này kiểm tra tọa độ `(x, y)` trước khi vẽ, nếu pixel nằm ngoài kích thước màn hình (240x320) thì sẽ bỏ qua, không ghi vào bộ nhớ.

### 3. Lỗi UART không xuất được log lên Terminal
* **Vấn đề:** Dù đã cấu hình UART1 đúng baudrate, nhưng khi chạy lệnh `printf`, màn hình Terminal trên máy tính vẫn trống trơn.
* **Giải pháp:**
    * Nguyên nhân do bộ đệm (buffer) của thư viện C tiêu chuẩn.
    * **Fix:** Thêm lệnh `setvbuf(stdout, NULL, _IONBF, 0);` ngay đầu hàm main để tắt bộ đệm. Đồng thời thực hiện `Force Reset` UART trước khi khởi tạo để đảm bảo ngoại vi hoạt động sạch sẽ.

### 4. Lỗi "Bóng ma" ở viền & Xóa nhầm nhân vật (Khó nhất)
* **Vấn đề:**
    * Đạn khi bay ra mép màn hình thường bị dính lại (không xóa hết được), tạo thành vệt đen.
    * Khi cố gắng xóa đạn ở sát viền, nếu nhân vật (Player) đang đứng gần đó thì sẽ bị xóa mất một phần (do vùng xóa hình chữ nhật bị chồng lấn), gây hiện tượng nhấp nháy hoặc mất hình.
* **Giải pháp cuối cùng:** **Tạo Vùng An Toàn (Safe Margin)**.
    * Tạo một vùng đệm (khoảng 5 pixel) xung quanh 4 cạnh màn hình.
    * **Logic:** Cấm tuyệt đối nhân vật (Player) di chuyển vào vùng sát mép này. Bóng sẽ dừng lại trước khi chạm vào viền bộ nhớ thật sự.
    * Nhờ vậy, việc xóa đạn ở viền không bao giờ ảnh hưởng đến nhân vật, và đạn cũng được xóa sạch sẽ khi bay ra khỏi vùng hiển thị.

---

## 🤝 Lời Cảm Ơn & Tham Khảo (Acknowledgements)

Dự án này được hoàn thiện với sự nỗ lực cá nhân và sự hỗ trợ từ các nguồn tài liệu:

* **Tài liệu chính:** Datasheet STM32F429ZIT6, Reference Manual RM0090, và thư viện BSP từ STMicroelectronics.
* **Công cụ AI hỗ trợ:**
    * **Chat GPT Plus 5.2** & **Gemini Pro 3.0:** Hỗ trợ giải thích các thanh ghi (Registers), gợi ý giải thuật xử lý va chạm (Collision Logic), phân tích nguyên nhân lỗi tràn bộ nhớ SDRAM và tối ưu hóa code.
* **Cộng đồng:** StackOverflow và STM32 Community.

---

## ⚖️ Bản Quyền & Lưu Ý (License)

### Tác giả: Hồ Thiện Nhân (MSSV: 23521073)
Dự án này thuộc bài tập môn **Thiết kế hệ thống nhúng** tại trường **Đại học Công nghệ Thông tin (UIT)**.

1.  **Bảo vệ bản quyền:** Mã nguồn này là công sức lao động của cá nhân sinh viên. Bất kỳ ai sử dụng lại mã nguồn này (cho mục đích tham khảo, học tập) **vui lòng ghi rõ tên tác giả** hoặc phải có sự đồng ý của tác giả.
2.  **Miễn trừ trách nhiệm:** Tác giả không chịu trách nhiệm về các vấn đề phần cứng nếu người dùng nạp code sai cách.
3.  **Tranh chấp:** Tác giả giữ quyền khiếu nại nếu phát hiện bài làm bị sao chép trái phép cho mục đích nộp đồ án/bài tập mà không dẫn nguồn.

---

## 🚀 Hướng Dẫn Build & Chạy

1.  Mở project bằng **STM32CubeIDE**.
2.  Kết nối mạch Discovery qua cổng Mini-USB (ST-Link).
3.  Nhấn **Build (Ctrl+B)** để biên dịch. Đảm bảo không còn lỗi thiếu thư viện.
4.  Nhấn **Run/Debug** để nạp code xuống mạch.
5.  Mở phần mềm Terminal (như Putty, TeraTerm), chọn cổng COM tương ứng, Baudrate 115200 để xem điểm số.
6.  Nhấn nút **Đen (Reset)** trên mạch và bắt đầu chơi!

> Project CubeIDE trỏ HAL/CMSIS vào `STM32Cube_FW_F4_V1.28.3` trong thư mục
> Repository của STM32CubeIDE. Nếu máy bạn để ở chỗ khác, sửa lại đường dẫn
> trong *Project Properties → C/C++ Build → Settings → Include paths*.
> Font LCD (`Utilities/Fonts`) đã có sẵn trong repo.

### Build bằng dòng lệnh (không cần CubeIDE)

Cần `arm-none-eabi-gcc` và `make`:

```sh
make CUBE_F4=/duong/dan/STM32Cube_FW_F4_V1.28.3
# hoặc dùng các repo HAL/CMSIS của ST trên GitHub:
make HAL_DIR=../stm32f4xx-hal-driver CMSIS_DEV_DIR=../cmsis-device-f4 \
     CMSIS_CORE_DIR=../cmsis-core/CMSIS/Core
```

Kết quả ở `build/gyro_dodge.{elf,bin,hex}`. GitHub Actions (`.github/workflows/build.yml`)
build lại firmware ở mỗi lần push.

---
*Happy Coding & Dodging!*