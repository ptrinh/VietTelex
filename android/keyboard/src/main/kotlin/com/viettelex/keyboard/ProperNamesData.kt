// Sinh bởi Scripts/gen-proper-names.py từ Scripts/proper-names.txt — KHÔNG sửa tay.
package com.viettelex.keyboard

/** Tên riêng (một dòng một tên, "@nhóm", "#" chú thích) — chỉ đọc khi bật Gợi ý tên riêng ([ProperNames]). */
internal object ProperNamesData {
    const val TEXT = """
# Tên riêng cho "Gợi ý tên riêng" (#191, khoá properNameSuggestions) — NGUỒN DUY NHẤT cho iOS + Android.
# Sửa file này rồi chạy: python3 Scripts/gen-proper-names.py  (--check: chỉ kiểm, exit 1 nếu lệch)
#
# Luật:
# - Mỗi dòng một tên, dạng viết hoa chuẩn, ≥ 2 âm tiết, cách nhau đúng một dấu cách, không gạch nối
#   ("Bà Rịa - Vũng Tàu" tách thành "Bà Rịa" và "Vũng Tàu"). Mỗi âm tiết viết hoa chữ đầu.
# - Không trùng (một tên vừa là người vừa là phố chỉ ghi một lần). Dấu thanh kiểu cũ ("Hòa", "Thủy");
#   so khớp không phân biệt vị trí dấu nên gõ "hoà" vẫn ra "Hòa Bình".
# - Thứ tự = ưu tiên: cùng tiền tố thì tên đứng trước được gợi ý trước. Nhóm (dòng "@…") chỉ để đếm/kiểm.
# - Chỉ ghi tên chắc chắn đúng chính tả. Không cá nhân còn sống ngoài đời tư; không tên thương hiệu.
# - Bỏ tên trùng một cụm từ thường gặp (giải phóng, thanh niên, độc lập, tự do, thống nhất, cách mạng…):
#   gõ cụm thường sẽ bị gợi ý viết hoa nhầm.

@tinh-thanh
# 63 tỉnh, thành phố trước 2025. Danh sách 34 đơn vị từ 01/07/2025 là tập con của danh sách này
# (trừ "Huế" — một âm tiết; vẫn có "Thừa Thiên Huế").
Hà Nội
Hồ Chí Minh
Hải Phòng
Đà Nẵng
Cần Thơ
An Giang
Bà Rịa
Vũng Tàu
Bắc Giang
Bắc Kạn
Bạc Liêu
Bắc Ninh
Bến Tre
Bình Định
Bình Dương
Bình Phước
Bình Thuận
Cà Mau
Cao Bằng
Đắk Lắk
Đắk Nông
Điện Biên
Đồng Nai
Đồng Tháp
Gia Lai
Hà Giang
Hà Nam
Hà Tĩnh
Hải Dương
Hậu Giang
Hòa Bình
Hưng Yên
Khánh Hòa
Kiên Giang
Kon Tum
Lai Châu
Lâm Đồng
Lạng Sơn
Lào Cai
Long An
Nam Định
Nghệ An
Ninh Bình
Ninh Thuận
Phú Thọ
Phú Yên
Quảng Bình
Quảng Nam
Quảng Ngãi
Quảng Ninh
Quảng Trị
Sóc Trăng
Sơn La
Tây Ninh
Thái Bình
Thái Nguyên
Thanh Hóa
Thừa Thiên Huế
Tiền Giang
Trà Vinh
Tuyên Quang
Vĩnh Long
Vĩnh Phúc
Yên Bái

@dia-danh
# Quận, huyện, khu đô thị, thành phố, thắng cảnh, vùng miền, quốc gia hay gõ.
# Hà Nội
Ba Đình
Hoàn Kiếm
Hai Bà Trưng
Đống Đa
Tây Hồ
Cầu Giấy
Thanh Xuân
Hoàng Mai
Long Biên
Từ Liêm
Nam Từ Liêm
Bắc Từ Liêm
Hà Đông
Sơn Tây
Gia Lâm
Đông Anh
Sóc Sơn
Thanh Trì
Mê Linh
Ba Vì
Thạch Thất
Quốc Oai
Chương Mỹ
Thường Tín
Phú Xuyên
Ứng Hòa
Mỹ Đức
Đan Phượng
Hoài Đức
Phúc Thọ
Thanh Oai
Mỹ Đình
Linh Đàm
Hồ Gươm
Hồ Tây
Văn Miếu
Quốc Tử Giám
Thăng Long
# TP. Hồ Chí Minh
Sài Gòn
Chợ Lớn
Bến Thành
Bến Nghé
Thủ Đức
Thủ Thiêm
Thảo Điền
Bình Thạnh
Gò Vấp
Phú Nhuận
Tân Bình
Tân Phú
Bình Tân
Bình Chánh
Hóc Môn
Củ Chi
Nhà Bè
Cần Giờ
Tân Định
Đa Kao
Hàng Xanh
Phú Mỹ Hưng
Tân Sơn Nhất
Thủ Dầu Một
Dĩ An
Biên Hòa
# Đà Nẵng
Hải Châu
Thanh Khê
Sơn Trà
Ngũ Hành Sơn
Liên Chiểu
Cẩm Lệ
Hòa Vang
Mỹ Khê
Non Nước
Bà Nà
Hải Vân
Lăng Cô
Hội An
Mỹ Sơn
# Thành phố, thắng cảnh
Hạ Long
Nha Trang
Đà Lạt
Phan Thiết
Mũi Né
Phú Quốc
Côn Đảo
Quy Nhơn
Buôn Ma Thuột
Mỹ Tho
Rạch Giá
Hà Tiên
Châu Đốc
Long Xuyên
Cao Lãnh
Sa Đéc
Tuy Hòa
Phan Rang
Tam Kỳ
Đồng Hới
Đông Hà
Sầm Sơn
Cửa Lò
Móng Cái
Cẩm Phả
Uông Bí
Việt Trì
Sa Pa
Tam Đảo
Mộc Châu
Điện Biên Phủ
Phong Nha
Tam Cốc
Tràng An
Bái Đính
Yên Tử
Cát Bà
Đồ Sơn
Cô Tô
Lý Sơn
Ba Bể
Bản Giốc
Mẫu Sơn
Tây Thiên
Hoàng Sa
Trường Sa
Mê Kông
Cửu Long
# Vùng miền
Tây Nguyên
Tây Bắc
Đông Bắc
Bắc Bộ
Trung Bộ
Nam Bộ
Tây Nam Bộ
Đông Nam Bộ
Nam Kỳ
Bắc Kỳ
Trung Kỳ
Đông Dương
# Quốc gia
Việt Nam
Trung Quốc
Hàn Quốc
Nhật Bản
Thái Lan
Ấn Độ
Hoa Kỳ
Đài Loan
Hồng Kông
Triều Tiên
Mông Cổ
Ai Cập
Thổ Nhĩ Kỳ
Na Uy
Thụy Điển
Thụy Sĩ
Phần Lan
Đan Mạch
Hà Lan
Bồ Đào Nha
Tây Ban Nha
Liên Xô

@nhan-vat
# Nhân vật lịch sử, văn hoá đã mất; phần lớn cũng là tên phố.
Hùng Vương
Lạc Long Quân
Âu Cơ
An Dương Vương
Thánh Gióng
Sơn Tinh
Trưng Trắc
Trưng Nhị
Bà Triệu
Lý Nam Đế
Mai Hắc Đế
Phùng Hưng
Ngô Quyền
Đinh Bộ Lĩnh
Đinh Tiên Hoàng
Lê Hoàn
Lê Đại Hành
Lý Công Uẩn
Lý Thái Tổ
Lý Thánh Tông
Lý Nhân Tông
Lý Thường Kiệt
Lý Chiêu Hoàng
Ỷ Lan
Tô Hiến Thành
Trần Thái Tông
Trần Thánh Tông
Trần Nhân Tông
Trần Hưng Đạo
Trần Quốc Tuấn
Trần Quang Khải
Trần Quốc Toản
Trần Khánh Dư
Trần Nhật Duật
Trần Khát Chân
Phạm Ngũ Lão
Yết Kiêu
Chu Văn An
Mạc Đĩnh Chi
Lê Văn Hưu
Lê Lợi
Lê Thái Tổ
Lê Lai
Lê Thánh Tông
Lê Thánh Tôn
Nguyễn Trãi
Nguyễn Xí
Nguyễn Chích
Ngô Sĩ Liên
Nguyễn Bỉnh Khiêm
Lương Thế Vinh
Lê Quý Đôn
Quang Trung
Nguyễn Huệ
Nguyễn Nhạc
Nguyễn Lữ
Ngô Thì Nhậm
Nguyễn Du
Hồ Xuân Hương
Đoàn Thị Điểm
Bà Huyện Thanh Quan
Hải Thượng Lãn Ông
Lê Hữu Trác
Tuệ Tĩnh
Nguyễn Công Trứ
Cao Bá Quát
Phan Huy Chú
Nguyễn Khuyến
Trần Tế Xương
Tú Xương
Nguyễn Đình Chiểu
Gia Long
Minh Mạng
Thiệu Trị
Tự Đức
Hàm Nghi
Duy Tân
Thành Thái
Bảo Đại
Lê Văn Duyệt
Nguyễn Hữu Cảnh
Nguyễn Tri Phương
Hoàng Diệu
Tôn Thất Thuyết
Trương Định
Nguyễn Trung Trực
Thủ Khoa Huân
Phan Đình Phùng
Hoàng Hoa Thám
Đề Thám
Đinh Công Tráng
Nguyễn Thiện Thuật
Phan Bội Châu
Phan Châu Trinh
Huỳnh Thúc Kháng
Trần Quý Cáp
Lương Văn Can
Nguyễn Thái Học
Phạm Hồng Thái
Đội Cấn
Nguyễn An Ninh
Nguyễn Ái Quốc
Nguyễn Tất Thành
Tôn Đức Thắng
Trần Phú
Lê Hồng Phong
Hà Huy Tập
Nguyễn Văn Cừ
Ngô Gia Tự
Nguyễn Đức Cảnh
Nguyễn Phong Sắc
Hoàng Văn Thụ
Tô Hiệu
Nguyễn Thị Minh Khai
Võ Thị Sáu
Nguyễn Thị Định
Lý Tự Trọng
Võ Văn Tần
Nguyễn Văn Trỗi
Kim Đồng
Bế Văn Đàn
Phan Đình Giót
Tô Vĩnh Diện
Cù Chính Lan
La Văn Cầu
Nguyễn Viết Xuân
Võ Nguyên Giáp
Phạm Văn Đồng
Trường Chinh
Lê Duẩn
Lê Đức Thọ
Nguyễn Lương Bằng
Hoàng Quốc Việt
Nguyễn Chí Thanh
Văn Tiến Dũng
Hoàng Văn Thái
Lê Trọng Tấn
Trần Đăng Ninh
Xuân Thủy
Phạm Hùng
Lê Văn Lương
Trần Duy Hưng
Nguyễn Văn Linh
Võ Văn Kiệt
Mai Chí Thọ
Nguyễn Hữu Thọ
Huỳnh Tấn Phát
Tôn Thất Tùng
Phạm Ngọc Thạch
Đặng Văn Ngữ
Trần Đại Nghĩa
Tạ Quang Bửu
Lương Định Của
Đặng Thai Mai
Tản Đà
Nam Cao
Ngô Tất Tố
Vũ Trọng Phụng
Nguyễn Tuân
Thạch Lam
Nhất Linh
Khái Hưng
Tô Hoài
Xuân Diệu
Huy Cận
Hàn Mặc Tử
Nguyễn Bính
Lưu Trọng Lư
Hoài Thanh
Tố Hữu
Xuân Quỳnh
Văn Cao
Trịnh Công Sơn
Phạm Duy
Bùi Xuân Phái
Tô Ngọc Vân
Nguyễn Phú Trọng

@duong-pho
# Phố, đường lớn Hà Nội / TP. Hồ Chí Minh / Đà Nẵng (tên người đã ở nhóm nhân vật).
Tràng Tiền
Tràng Thi
Hàng Bài
Hàng Đào
Hàng Ngang
Hàng Đường
Hàng Bạc
Hàng Gai
Hàng Bông
Hàng Buồm
Hàng Mã
Hàng Trống
Hàng Bè
Hàng Bồ
Hàng Chiếu
Hàng Khay
Hàng Thiếc
Hàng Lược
Hàng Than
Hàng Chuối
Hàng Bún
Hàng Da
Hàng Điếu
Hàng Đậu
Hàng Mắm
Hàng Muối
Hàng Quạt
Hàng Vải
Hàng Cân
Hàng Giấy
Hàng Tre
Kim Mã
Giảng Võ
Láng Hạ
Thái Hà
Tây Sơn
Xã Đàn
Liễu Giai
Đào Tấn
Kim Liên
Đại Cồ Việt
Bạch Mai
Minh Khai
Nghi Tàm
Thụy Khuê
Lò Đúc
Phủ Doãn
Quán Thánh
Phan Kế Bính
Nguyễn Khánh Toàn
Đồng Khởi
Nam Kỳ Khởi Nghĩa
Bùi Viện
Cống Quỳnh
Lê Văn Sỹ
Phan Xích Long
Phan Đăng Lưu
Nơ Trang Long
Xô Viết Nghệ Tĩnh
Bạch Đằng
Ung Văn Khiêm
Khánh Hội
Sư Vạn Hạnh
Lũy Bán Bích
Kha Vạn Cân
Nguyễn Oanh
Nguyễn Kiệm
Phan Văn Trị
Lê Quang Định
Trần Quốc Thảo
Tôn Thất Đạm
Hồ Tùng Mậu
Ký Con
Nguyễn Thái Bình
Cô Giang
Cô Bắc
Ông Ích Khiêm
Lê Văn Hiến

@quan-huyen
# Quận, huyện, thị xã, thành phố thuộc tỉnh (đơn vị cấp huyện trước 01/07/2025) chưa có ở trên. Bỏ tên
# một âm tiết, tên có dấu nháy (M'Đrắk…), tên viết liền (Đakrông) và tên trùng cụm thường gặp (Bình Minh,
# Thống Nhất, Vĩnh Cửu, Kế Sách, Duyên Hải, Bác Ái, Phú Quý, Đại Từ, Thanh Liêm, Tam Nông, Chợ Mới, Năm Căn…).
# Hải Phòng
Hồng Bàng
Lê Chân
Hải An
Kiến An
Dương Kinh
An Dương
An Lão
Kiến Thụy
Tiên Lãng
Vĩnh Bảo
Cát Hải
Thủy Nguyên
Bạch Long Vĩ
# Cần Thơ
Ninh Kiều
Bình Thủy
Cái Răng
Ô Môn
Thốt Nốt
Phong Điền
Thới Lai
Vĩnh Thạnh
# Hà Giang
Đồng Văn
Mèo Vạc
Yên Minh
Quản Bạ
Bắc Mê
Hoàng Su Phì
Vị Xuyên
Xín Mần
Bắc Quang
Quang Bình
# Cao Bằng
Bảo Lâm
Bảo Lạc
Hà Quảng
Trùng Khánh
Hạ Lang
Quảng Hòa
Hòa An
Nguyên Bình
Thạch An
# Bắc Kạn
Pác Nặm
Ngân Sơn
Bạch Thông
Chợ Đồn
Na Rì
# Tuyên Quang
Lâm Bình
Na Hang
Chiêm Hóa
Hàm Yên
Yên Sơn
Sơn Dương
# Lào Cai
Bát Xát
Mường Khương
Si Ma Cai
Bắc Hà
Bảo Thắng
Bảo Yên
Văn Bàn
# Điện Biên
Mường Lay
Mường Nhé
Mường Chà
Tủa Chùa
Tuần Giáo
Điện Biên Đông
Mường Ảng
Nậm Pồ
# Lai Châu
Tam Đường
Mường Tè
Sìn Hồ
Phong Thổ
Than Uyên
Tân Uyên
Nậm Nhùn
# Sơn La
Quỳnh Nhai
Thuận Châu
Mường La
Bắc Yên
Phù Yên
Yên Châu
Mai Sơn
Sông Mã
Sốp Cộp
Vân Hồ
# Yên Bái
Nghĩa Lộ
Lục Yên
Văn Yên
Mù Cang Chải
Trấn Yên
Trạm Tấu
Văn Chấn
Yên Bình
# Hòa Bình
Đà Bắc
Lương Sơn
Kim Bôi
Cao Phong
Tân Lạc
Mai Châu
Lạc Sơn
Yên Thủy
Lạc Thủy
# Thái Nguyên
Sông Công
Phổ Yên
Định Hóa
Phú Lương
Đồng Hỷ
Võ Nhai
Phú Bình
# Lạng Sơn
Tràng Định
Bình Gia
Văn Lãng
Cao Lộc
Văn Quan
Bắc Sơn
Hữu Lũng
Chi Lăng
Lộc Bình
Đình Lập
# Quảng Ninh
Bình Liêu
Tiên Yên
Đầm Hà
Hải Hà
Ba Chẽ
Vân Đồn
Đông Triều
Quảng Yên
# Bắc Giang
Yên Thế
Tân Yên
Lạng Giang
Lục Nam
Lục Ngạn
Sơn Động
Yên Dũng
Việt Yên
Hiệp Hòa
# Phú Thọ
Đoan Hùng
Hạ Hòa
Thanh Ba
Phù Ninh
Yên Lập
Cẩm Khê
Lâm Thao
Thanh Sơn
Thanh Thủy
Tân Sơn
# Vĩnh Phúc
Vĩnh Yên
Phúc Yên
Lập Thạch
Tam Dương
Bình Xuyên
Yên Lạc
Vĩnh Tường
Sông Lô
# Bắc Ninh
Từ Sơn
Yên Phong
Quế Võ
Tiên Du
Thuận Thành
Gia Bình
Lương Tài
# Hải Dương
Chí Linh
Nam Sách
Kinh Môn
Kim Thành
Thanh Hà
Cẩm Giàng
Bình Giang
Gia Lộc
Tứ Kỳ
Ninh Giang
Thanh Miện
# Hưng Yên
Văn Lâm
Văn Giang
Yên Mỹ
Mỹ Hào
Ân Thi
Khoái Châu
Kim Động
Tiên Lữ
Phù Cừ
# Thái Bình
Quỳnh Phụ
Hưng Hà
Đông Hưng
Thái Thụy
Tiền Hải
Kiến Xương
Vũ Thư
# Hà Nam
Phủ Lý
Duy Tiên
Kim Bảng
Bình Lục
Lý Nhân
# Nam Định
Mỹ Lộc
Vụ Bản
Ý Yên
Nghĩa Hưng
Nam Trực
Trực Ninh
Xuân Trường
Giao Thủy
Hải Hậu
# Ninh Bình
Tam Điệp
Nho Quan
Gia Viễn
Hoa Lư
Yên Khánh
Kim Sơn
Yên Mô
# Thanh Hóa
Bỉm Sơn
Nghi Sơn
Mường Lát
Quan Hóa
Bá Thước
Quan Sơn
Lang Chánh
Ngọc Lặc
Cẩm Thủy
Thạch Thành
Hà Trung
Vĩnh Lộc
Yên Định
Thọ Xuân
Thường Xuân
Triệu Sơn
Thiệu Hóa
Hoằng Hóa
Hậu Lộc
Nga Sơn
Nông Cống
Đông Sơn
Quảng Xương
# Nghệ An
Thái Hòa
Quế Phong
Quỳ Châu
Kỳ Sơn
Tương Dương
Nghĩa Đàn
Quỳ Hợp
Quỳnh Lưu
Con Cuông
Tân Kỳ
Diễn Châu
Yên Thành
Đô Lương
Thanh Chương
Nghi Lộc
Nam Đàn
Hưng Nguyên
# Hà Tĩnh
Hồng Lĩnh
Kỳ Anh
Hương Sơn
Đức Thọ
Vũ Quang
Nghi Xuân
Can Lộc
Hương Khê
Thạch Hà
Cẩm Xuyên
Lộc Hà
# Quảng Bình
Ba Đồn
Minh Hóa
Tuyên Hóa
Quảng Trạch
Bố Trạch
Lệ Thủy
# Quảng Trị
Hướng Hóa
Gio Linh
Cam Lộ
Triệu Phong
Hải Lăng
Cồn Cỏ
Vĩnh Linh
# Thừa Thiên Huế
Quảng Điền
Phú Vang
Hương Thủy
A Lưới
Phú Lộc
Nam Đông
# Quảng Nam
Tây Giang
Đông Giang
Điện Bàn
Duy Xuyên
Quế Sơn
Nam Giang
Phước Sơn
Hiệp Đức
Thăng Bình
Tiên Phước
Bắc Trà My
Nam Trà My
Núi Thành
Phú Ninh
Nông Sơn
# Quảng Ngãi
Bình Sơn
Trà Bồng
Sơn Tịnh
Tư Nghĩa
Minh Long
Nghĩa Hành
Mộ Đức
Đức Phổ
Ba Tơ
# Bình Định
Hoài Nhơn
Hoài Ân
Phù Mỹ
Phù Cát
An Nhơn
Tuy Phước
Vân Canh
# Phú Yên
Sông Cầu
Đồng Xuân
Tuy An
Sơn Hòa
Sông Hinh
Tây Hòa
Phú Hòa
Đông Hòa
# Khánh Hòa
Cam Ranh
Cam Lâm
Vạn Ninh
Ninh Hòa
Khánh Vĩnh
Diên Khánh
Khánh Sơn
# Ninh Thuận
Tháp Chàm
Ninh Sơn
Ninh Hải
Ninh Phước
Thuận Bắc
Thuận Nam
# Bình Thuận
La Gi
Tuy Phong
Bắc Bình
Hàm Thuận Bắc
Hàm Thuận Nam
Tánh Linh
Đức Linh
Hàm Tân
# Kon Tum
Đắk Glei
Ngọc Hồi
Đắk Tô
Kon Plông
Kon Rẫy
Đắk Hà
Sa Thầy
Tu Mơ Rông
# Gia Lai
An Khê
Ayun Pa
Đak Đoa
Chư Păh
Ia Grai
Mang Yang
Kông Chro
Đức Cơ
Chư Prông
Chư Sê
Đak Pơ
Ia Pa
Krông Pa
Phú Thiện
Chư Pưh
# Đắk Lắk
Buôn Hồ
Ea Súp
Krông Năng
Krông Búk
Buôn Đôn
Ea Kar
Krông Pắc
Krông Bông
Krông Ana
Cư Kuin
# Đắk Nông
Gia Nghĩa
Đắk Glong
Cư Jút
Đắk Mil
Krông Nô
Đắk Song
Tuy Đức
# Lâm Đồng
Bảo Lộc
Đam Rông
Lạc Dương
Lâm Hà
Đơn Dương
Đức Trọng
Di Linh
Đạ Huoai
Đạ Tẻh
Cát Tiên
# Bình Phước
Đồng Xoài
Bình Long
Phước Long
Bù Gia Mập
Lộc Ninh
Bù Đốp
Hớn Quản
Đồng Phú
Bù Đăng
Chơn Thành
# Tây Ninh
Hòa Thành
Trảng Bàng
Tân Biên
Tân Châu
Dương Minh Châu
Châu Thành
Bến Cầu
Gò Dầu
# Bình Dương
Thuận An
Bến Cát
Bàu Bàng
Dầu Tiếng
Phú Giáo
Bắc Tân Uyên
# Đồng Nai
Long Khánh
Định Quán
Trảng Bom
Cẩm Mỹ
Long Thành
Xuân Lộc
Nhơn Trạch
# Bà Rịa - Vũng Tàu
Phú Mỹ
Châu Đức
Xuyên Mộc
Long Điền
# Long An
Tân An
Kiến Tường
Tân Hưng
Vĩnh Hưng
Mộc Hóa
Tân Thạnh
Thạnh Hóa
Đức Huệ
Đức Hòa
Bến Lức
Thủ Thừa
Tân Trụ
Cần Đước
Cần Giuộc
# Tiền Giang
Gò Công
Cai Lậy
Tân Phước
Cái Bè
Gò Công Tây
Gò Công Đông
Tân Phú Đông
# Bến Tre
Ba Tri
Bình Đại
Chợ Lách
Giồng Trôm
Mỏ Cày
Mỏ Cày Bắc
Mỏ Cày Nam
Thạnh Phú
# Trà Vinh
Càng Long
Cầu Kè
Tiểu Cần
Cầu Ngang
Trà Cú
# Vĩnh Long
Long Hồ
Mang Thít
Vũng Liêm
Tam Bình
Trà Ôn
# Đồng Tháp
Hồng Ngự
Tân Hồng
Tháp Mười
Lấp Vò
Lai Vung
# An Giang
An Phú
Phú Tân
Châu Phú
Tịnh Biên
Tri Tôn
Thoại Sơn
# Kiên Giang
Kiên Lương
Hòn Đất
Tân Hiệp
Giồng Riềng
Gò Quao
An Biên
An Minh
Vĩnh Thuận
Kiên Hải
U Minh Thượng
Giang Thành
# Hậu Giang
Vị Thanh
Long Mỹ
Phụng Hiệp
Vị Thủy
# Sóc Trăng
Mỹ Tú
Cù Lao Dung
Long Phú
Mỹ Xuyên
Thạnh Trị
Vĩnh Châu
Trần Đề
# Bạc Liêu
Hồng Dân
Vĩnh Lợi
Giá Rai
Đông Hải
# Cà Mau
U Minh
Thới Bình
Trần Văn Thời
Cái Nước
Đầm Dơi
Ngọc Hiển

@nghe-si
# Ca sĩ, diễn viên, nghệ sĩ, nhạc sĩ, nhà văn, nhà thơ, hoạ sĩ nổi tiếng (tên thường gọi / nghệ danh).
# Bỏ nghệ danh trùng cụm thường gặp (Công Lý, Quang Minh, Hồng Nhung, Tóc Tiên…).
Mỹ Tâm
Đàm Vĩnh Hưng
Hồ Ngọc Hà
Sơn Tùng
Lệ Quyên
Đen Vâu
Hà Anh Tuấn
Tùng Dương
Thanh Lam
Trần Thu Hà
Mỹ Linh
Phương Thanh
Lam Trường
Quang Dũng
Bằng Kiều
Tuấn Hưng
Đan Trường
Cẩm Ly
Như Quỳnh
Quang Lê
Đông Nhi
Văn Mai Hương
Hoàng Thùy Linh
Bích Phương
Noo Phước Thịnh
Soobin Hoàng Sơn
Vũ Cát Tường
Hòa Minzy
Chi Pu
Trúc Nhân
Đức Phúc
Phan Mạnh Quỳnh
Khánh Ly
Lệ Thu
Thanh Thúy
Thái Thanh
Elvis Phương
Tuấn Ngọc
Ý Lan
Hương Lan
Phi Nhung
Chế Linh
Duy Khánh
Quang Linh
Ngọc Sơn
Vân Quang Long
Hoài Lâm
Hoài Linh
Trấn Thành
Trường Giang
Thu Trang
Hari Won
Việt Hương
Chí Tài
Xuân Bắc
Tự Long
Quang Thắng
Vân Dung
Chí Trung
Ngô Thanh Vân
Ninh Dương Lan Ngọc
Thành Lộc
Hữu Châu
Lý Hải
Lê Khanh
Lan Hương
Đặng Nhật Minh
Trần Anh Hùng
Victor Vũ
Trần Tiến
Phú Quang
Thanh Tùng
Dương Thụ
Nguyễn Văn Tý
Hoàng Việt
Lưu Hữu Phước
Phạm Tuyên
Đỗ Nhuận
Hoàng Vân
Lam Phương
Ngô Thụy Miên
Từ Công Phụng
Vũ Thành An
Đức Huy
Quốc Trung
Huy Tuấn
Lê Minh Sơn
Phó Đức Phương
Đặng Thái Sơn
Nguyễn Nhật Ánh
Bảo Ninh
Nguyễn Huy Thiệp
Ma Văn Kháng
Nguyễn Minh Châu
Kim Lân
Nguyễn Khải
Chế Lan Viên
Tế Hanh
Nguyễn Khoa Điềm
Phạm Tiến Duật
Lưu Quang Vũ
Bằng Việt
Hữu Thỉnh
Nguyễn Duy
Nguyễn Quang Sáng
Sơn Nam
Đoàn Giỏi
Thế Lữ
Hoàng Cầm
Trần Đăng Khoa
Nguyễn Ngọc Tư
Nguyễn Gia Trí
Nguyễn Tư Nghiêm
Nguyễn Sáng
Dương Bích Liên
Lê Phổ
Mai Trung Thứ
Vũ Cao Đàm

@nhan-vat-cong-chung
# Người của công chúng: lãnh đạo, nhà khoa học, vận động viên, doanh nhân (tên hay xuất hiện trên báo).
Tô Lâm
Phạm Minh Chính
Lương Cường
Trần Thanh Mẫn
Nguyễn Xuân Phúc
Nguyễn Tấn Dũng
Phan Văn Khải
Nguyễn Minh Triết
Trương Tấn Sang
Nguyễn Thị Bình
Nguyễn Thị Kim Ngân
Đỗ Mười
Lê Khả Phiêu
Nông Đức Mạnh
Trần Đức Lương
Lê Đức Anh
Võ Chí Công
Ngô Bảo Châu
Đặng Thùy Trâm
Phạm Tuân
Hoàng Xuân Vinh
Lê Quang Liêm
Lê Công Vinh
Đặng Văn Lâm
Nguyễn Quang Hải
Nguyễn Công Phượng
Công Phượng
Quang Hải
Đoàn Văn Hậu
Bùi Tiến Dũng
Lương Xuân Trường
Huỳnh Như
Nguyễn Thị Ánh Viên
Ánh Viên
Phạm Nhật Vượng
Trương Gia Bình
Nguyễn Thị Phương Thảo
"""
}
