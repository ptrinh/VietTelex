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
"""
}
