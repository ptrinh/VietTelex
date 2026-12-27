// "Tự nhận" (core/charset_convert.h detectEncoding, GitHub #235): which of Unicode, TCVN3
// (ABC) and VNI Windows a text is in, from the text alone. The contract these tests hold it
// to: a wrong encoding is never returned as sure — when the text does not say, the answer is
// "not sure". The rates of "sure" by length are printed, and held to a floor.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#include <viettelex/telex_engine.hpp>

#include "charset_convert.h"
#include "test.h"

using namespace vtx;
using vtx::charset::Detection;
using vtx::charset::Encoding;

namespace {

constexpr Encoding kUni = Encoding::Unicode, kTcvn = Encoding::Tcvn3, kVni = Encoding::VniWindows;

std::u16string to(const std::u16string& s, Encoding e) { return charset::convert(s, kUni, e); }
Detection detect(const std::u16string& s) { return charset::detectEncoding(s); }
bool sureIs(const Detection& d, Encoding e) { return d.sure && d.encoding == e; }
bool syllable(const std::u16string& s, bool tonedCaseless = false) {
    return charset::isVietnameseSyllable(s.data(), s.size(), tonedCaseless);
}
const char* name(Encoding e) { return e == kUni ? "Unicode" : e == kTcvn ? "TCVN3" : "VNI"; }

// Realistic text, written in Unicode; the legacy forms are made by the converter. Drawing
// labels, title blocks, names, all-capitals titles, lines with numbers and units, sentences.
const char16_t* const kCorpus[] = {
    // ---- one word
    u"Việt", u"đường", u"nước", u"người", u"trường", u"được", u"không", u"bản", u"móng", u"cột",
    u"dầm", u"sàn", u"tường", u"thép", u"cửa", u"mái", u"tầng", u"điện", u"nhà", u"xây",
    u"dựng", u"kết", u"cấu", u"kiến", u"trúc", u"vẽ", u"số", u"tỷ", u"lệ", u"hướng",
    u"bắc", u"đất", u"cầu", u"cống", u"đỉnh", u"đáy", u"rộng", u"dài", u"sâu", u"dày",
    u"lưới", u"trục", u"Nguyễn", u"Trần", u"Huế", u"ĐƯỜNG", u"TRƯỜNG", u"MÓNG", u"có", u"tôi",
    u"bà", u"là", u"gì", u"chính", u"quý", u"đã", u"đây", u"ở",
    // ---- two or three words
    u"Việt Nam", u"Hà Nội", u"Đà Nẵng", u"Hải Phòng", u"Cần Thơ", u"TP Hồ Chí Minh", u"Mặt bằng", u"Mặt đứng",
    u"Mặt cắt", u"Chi tiết", u"Bản vẽ", u"Tỷ lệ 1:100", u"Tỷ lệ 1:50", u"Ghi chú", u"Mặt bằng tầng 2",
    u"Chi tiết móng M1", u"Bê tông mác 250", u"Thép chủ Ø16 a200", u"Cột C1", u"Dầm D2", u"Sàn tầng 3",
    u"Cửa đi D1", u"Cửa sổ S2", u"Tường gạch 220", u"Mái tôn", u"Nền đất", u"Kết cấu thép", u"Kiến trúc sư",
    u"Kỹ sư", u"Chủ đầu tư", u"Nguyễn Văn An", u"Trần Thị Bình", u"Lê Hoàng Nam", u"Phạm Minh Đức", u"Võ Thị Sáu",
    u"Kính gửi", u"Trân trọng", u"Xin chào", u"Cảm ơn bạn", u"Độc lập", u"Tự do", u"Hạnh phúc",
    u"CỘNG HÒA", u"BẢN VẼ THI CÔNG", u"MẶT BẰNG TỔNG THỂ", u"KẾT CẤU MÓNG", u"THUYẾT MINH", u"Cao độ +3.600",
    u"Dày 200 mm", u"Dài 12 m", u"Rộng 4,5 m", u"Khoảng cách a200", u"Bước cột 6 m", u"Thép đai Ø8 a150",
    u"Lớp bảo vệ", u"Bê tông lót", u"Đá 1x2", u"Cát vàng", u"Xi măng PCB40", u"Gạch ống", u"Sơn nước",
    u"Trần thạch cao", u"Ống nước Ø27", u"Cáp điện 3x2.5", u"Hố ga", u"Rãnh thoát nước", u"Bể phốt",
    u"Cầu thang bộ", u"Thang máy", u"Lan can", u"Ban công", u"Sân thượng", u"Phòng khách", u"Phòng ngủ",
    u"Nhà bếp", u"Nhà vệ sinh", u"Số tờ 05", u"Ngày 15/03/2025", u"Quận 1", u"Phường 5", u"Đường Lê Lợi",
    u"Tỉnh lộ 8", u"Quốc lộ 1A", u"Trường tiểu học", u"Bệnh viện", u"chú ý", u"hoà bình", u"thuỷ lợi",
    u"quý khách", u"ở nhà", u"của tôi", u"toán học", u"tổ chức", u"học hỏi", u"Đắk Lắk", u"Thừa Thiên Huế",
    u"QĐ số 12", u"HĐND xã", u"Tiếng Việt", u"bản đồ", u"đo đạc",
    // ---- four words or more
    u"Mặt bằng kết cấu tầng 2", u"Chi tiết móng M1 tỷ lệ 1:25", u"Thép chủ Ø16 a200, thép đai Ø8 a150",
    u"Bê tông mác 250 đá 1x2", u"Mặt cắt A-A tỷ lệ 1:50", u"Ghi chú: kích thước ghi theo mm",
    u"Cao độ ghi theo mét", u"Mặt bằng bố trí cột tầng 1", u"Mặt bằng bố trí thép sàn lớp trên",
    u"Chi tiết cấu tạo dầm D1 (220x400)", u"Bảng thống kê cốt thép", u"Mặt đứng trục 1-5",
    u"Mặt bằng định vị công trình", u"Mặt bằng cấp thoát nước", u"Sơ đồ nguyên lý cấp điện",
    u"Chi tiết cầu thang bộ", u"Mặt bằng mái tỷ lệ 1:100", u"Lớp bê tông bảo vệ dày 25 mm",
    u"Cốt thép nhóm AII, Ra = 2800 kg/cm2", u"Bê tông lót móng mác 100 dày 100",
    u"Tường xây gạch đặc mác 75", u"Nền lát gạch ceramic 600x600", u"Trần thạch cao khung xương chìm",
    u"Cửa đi gỗ công nghiệp 900x2200", u"Cửa sổ nhôm kính 1200x1400", u"Ống thoát nước mưa PVC Ø90",
    u"Cộng hòa xã hội chủ nghĩa Việt Nam", u"Độc lập - Tự do - Hạnh phúc", u"TRƯỜNG ĐẠI HỌC XÂY DỰNG HÀ NỘI",
    u"CÔNG TY CỔ PHẦN TƯ VẤN THIẾT KẾ", u"HỒ SƠ THIẾT KẾ BẢN VẼ THI CÔNG", u"CỘNG HÒA XÃ HỘI CHỦ NGHĨA VIỆT NAM",
    u"ỦY BAN NHÂN DÂN THÀNH PHỐ", u"BỘ XÂY DỰNG - VIỆN KIẾN TRÚC", u"Kính gửi: Ban quản lý dự án",
    u"Chủ đầu tư: Công ty TNHH Hoàng Gia", u"Đơn vị thiết kế: Viện quy hoạch", u"Chủ trì thiết kế: KTS Nguyễn Văn An",
    u"Người vẽ: Trần Thị Bình", u"Kiểm tra: Lê Hoàng Nam", u"Địa điểm: phường 5, quận 3, TP Hồ Chí Minh",
    u"Công trình: Nhà ở gia đình", u"Hạng mục: Phần móng và thân", u"Tên bản vẽ: Mặt bằng tầng 1",
    u"Hôm nay trời đẹp quá", u"Tôi đang học tiếng Việt", u"Xin vui lòng liên hệ với chúng tôi",
    u"Cảm ơn anh chị rất nhiều", u"Chúc mừng năm mới an khang thịnh vượng", u"Anh ấy đi làm lúc bảy giờ sáng",
    u"Chị ấy mua hai cân cam và một quả dưa", u"Em bé ngủ rất ngon suốt đêm", u"Trời mưa to nên đường bị ngập",
    u"Chúng tôi sẽ gửi báo giá trong tuần này", u"Vui lòng kiểm tra lại số liệu", u"Hợp đồng có hiệu lực kể từ ngày ký",
    u"Thời gian thi công dự kiến 180 ngày", u"Tổng diện tích sàn xây dựng 1.250 m2", u"Chiều cao công trình 21,6 m",
    u"Mật độ xây dựng 45%", u"Hệ số sử dụng đất 2,5", u"Tải trọng gió vùng II-B", u"Sức chịu tải của cọc 60 tấn",
    u"Cọc bê tông cốt thép 250x250 dài 12 m", u"Đài móng cao 800, bê tông mác 300", u"Giằng móng 300x500, thép 4Ø18",
    u"Sàn dày 120, thép Ø10 a150 hai lớp", u"Dầm chính 300x600, dầm phụ 220x400", u"Cột 400x400, thép 8Ø20, đai Ø8 a100",
    u"Vách thang máy dày 200", u"Mái bằng bê tông chống thấm hai lớp", u"Lan can thép hộp sơn tĩnh điện",
    u"Hệ thống chống sét kim thu sét", u"Đèn LED âm trần 9W ánh sáng trắng", u"Ổ cắm đôi ba chấu 16A",
    u"Dây điện Cu/PVC 2x2.5 đi trong ống", u"Tủ điện tổng đặt tại tầng 1", u"Bể nước ngầm 20 m3",
    u"Máy bơm nước 1,5 kW", u"Ống cấp nước PPR Ø25", u"Hố ga thu nước 600x600", u"Rãnh thoát nước B300 có nắp đan",
    u"Cây xanh bóng mát trồng dọc đường", u"Bãi đỗ xe 30 chỗ", u"Cổng chính rộng 6 m", u"Hàng rào xây gạch cao 2,2 m",
    u"Đường nội bộ bê tông nhựa", u"Vỉa hè lát gạch tự chèn", u"Ghi chú chung cho toàn bộ bản vẽ",
    u"Mọi thay đổi phải được chủ đầu tư chấp thuận", u"Kích thước kiểm tra tại hiện trường",
    u"Không đo trực tiếp trên bản vẽ", u"Xem cùng bản vẽ kết cấu KC-05", u"Bản vẽ này thay thế bản vẽ KT-03",
    u"Số hiệu bản vẽ KT-12, lần sửa 02", u"Ngày hoàn thành 20 tháng 11 năm 2025", u"Người lập: Phạm Minh Đức",
    u"Giám đốc dự án: Võ Thị Sáu", u"Trung tâm tư vấn kiến trúc và xây dựng", u"Phòng kỹ thuật thi công",
    u"Biên bản nghiệm thu công việc xây dựng", u"Nhật ký thi công công trình", u"Bảng tiên lượng dự toán",
    u"Đơn giá vật liệu tháng 6", u"Khối lượng bê tông 125 m3", u"Khối lượng cốt thép 18,5 tấn",
    u"Ván khuôn gỗ phủ phim", u"Giàn giáo thép ống", u"An toàn lao động là trên hết",
    u"Cấm lửa - Cấm hút thuốc", u"Lối thoát hiểm bên phải", u"Khu vực đang thi công, không phận sự miễn vào",
    u"Đề nghị xuất trình giấy tờ", u"Thành phố Đà Nẵng nằm bên bờ sông Hàn", u"Sông Hồng chảy qua thủ đô Hà Nội",
    u"Vịnh Hạ Long là di sản thiên nhiên thế giới", u"Phở bò tái chín thêm hành", u"Cà phê sữa đá ít đường",
    u"QĐ số 12/NĐ-CP ngày 5 tháng 3", u"Kính gửi quý cơ quan", u"Quý khách vui lòng giữ vé",
};
constexpr size_t kCorpusCount = sizeof(kCorpus) / sizeof(kCorpus[0]);

// Words of a phrase as people count them: what a space separates.
int wordCount(const std::u16string& s) {
    int n = 0;
    bool in = false;
    for (char16_t c : s) {
        const bool space = c == u' ';
        if (!space && !in) ++n;
        in = !space;
    }
    return n;
}
int bucketOf(int words) { return words <= 1 ? 0 : words <= 3 ? 1 : 2; }
const char* const kBucketName[3] = {"1 word", "2-3 words", "4+ words"};

// Text that is NOT legacy Vietnamese: other languages with Latin-1 accents, symbols of
// drawings and units, nothing at all. None of it may be read as TCVN3 or VNI.
const char16_t* const kNegative[] = {
    // nothing to go by
    u"", u" ", u"   \t\r\n", u"Plain text, 123.", u"The quick brown fox jumps over the lazy dog.",
    u"Scale 1:100, see drawing A-05", u"M16 bolt, grade 8.8, L=120", u"ok", u"A", u"12345",
    // symbols of drawings and units
    u"Ø100", u"Ø16 a200", u"45°", u"±0.00", u"2×4", u"Ø16 × Ø20 × 2×4", u"+3.600 ± 5", u"90° ± 0.5°",
    u"5 µm", u"5 µm, 10 µm, 20 µm", u"torque 50 N·m, gap 5 µm", u"an m×n or n×n matrix, 5 µm", u"x·y + a·b",
    u"25 °C, 3 m², 2 m³", u"1½ in, ¼ in, ¾ in", u"© 2024 ®", u"§ 12, ¶ 3", u"£5, ¥100, 10¢", u"µ = 0.3",
    u"R ≤ 5 Ω", u"n° 5, 1ª, 2º", u"to¹ do² so³", u"«quoted»", u"¿Qué? ¡Hola!", u"a · b · c", u"Ø × ° ± µ ·",
    u"W×H = 600×400", u"L×W×H", u"50 N·m", u"m×n",
    // French
    u"où", u"déjà vu", u"façade", u"à la carte", u"J'ai dû boire du thé", u"Il a dû être mû par le thé",
    u"Où est la bibliothèque ?", u"Le café est très chaud", u"Voilà, c'est fini", u"naïve café résumé",
    u"Noël à Paris, l'été à Nice", u"« Bonjour », dit-il", u"garçon, leçon, reçu", u"Ça va très bien, merci",
    u"L'élève a réussi son examen", u"thé dû", u"laïc", u"Élevé à la campagne", u"TRÈS BIEN, ÉTÉ",
    u"Hôtel de la Paix, côte d'Azur", u"crème brûlée", u"coût, goût, août",
    // German
    u"Größe", u"über Köln für Mädchen", u"Straße, Fuß, weiß", u"Schöne Grüße aus München",
    u"Die Tür ist geöffnet", u"Übung macht den Meister", u"MÜNCHEN, KÖLN, DÜSSELDORF", u"Bär, Käse, Hände",
    u"Maßstab 1:100, Höhe 2,50 m", u"Länge × Breite × Höhe", u"für", u"schön",
    // Spanish, Portuguese, Italian
    u"señor", u"El niño está aquí, sí señor", u"Sí, tú sí", u"día", u"mañana por la mañana",
    u"¿Cómo estás? Muy bien", u"España, año 2024", u"ESPAÑA", u"Plano de construcción, sección A",
    u"São Paulo não é", u"Coração, ação, informação", u"você e eu", u"più già può così perché è",
    u"Città, università, caffè", u"perché no?",
    // Nordic sentences (the short words are the hard ones)
    u"Jag går på bio så ofta", u"Det är för sent att gå hem", u"Han är från Göteborg", u"Vi ses på lördag",
    u"lång gång sång", u"Poäng", u"Smörgåsbord", u"Tromsø og Ålesund", u"Lång Ø20 rör",
    // mixed, names
    u"Zoë's coöp", u"Beyoncé, Chloë, Renée", u"Citroën, Škoda", u"Dvořák", u"São Tomé",
};
constexpr size_t kNegativeCount = sizeof(kNegative) / sizeof(kNegative[0]);

}  // namespace

// ---- one syllable ------------------------------------------------------------------------------
TEST(charset_detect_syllable_rules) {
    for (const char16_t* w : {u"việt", u"Việt", u"VIỆT", u"đường", u"Đường", u"ĐƯỜNG", u"nghiêng", u"quyển", u"giữa",
                              u"gì", u"giúp", u"quý", u"quả", u"quốc", u"hòa", u"hoà", u"thủy", u"thuỷ", u"khỏe",
                              u"khoẻ", u"toán", u"huýt", u"ngoại", u"khuỷu", u"của", u"mía", u"rượu", u"cứu", u"thuở",
                              u"yêu", u"ý", u"ở", u"a", u"an", u"xoong"})
        CHECK(syllable(w));
    // Onset, rhyme and tone that do not go together (the engine's table).
    for (const char16_t* w : {u"où", u"déjà", u"Größe", u"señor", u"crème", u"tát́", u"bz", u"ng", u"tôt", u"mỏc",
                              u"être", u"nghiêngs"})
        CHECK(!syllable(w));
    // The tone mark on a letter the spelling never puts it on: what the wrong encoding gives
    // ("má" in VNI is "maù" as Unicode).
    for (const char16_t* w : {u"maù", u"toaí", u"cuả", u"qùa", u"gịa", u"hoaǹ", u"tóan", u"ngọai", u"úyt", u"đừơng",
                              u"rựơu", u"thủơ", u"yếú"})
        CHECK(!syllable(w));
    CHECK(syllable(u"yếu") && !syllable(u"ýêu") && !syllable(u"yêú"));
    CHECK(syllable(u"tuần") && !syllable(u"tùân"));
    // Capitals that make sense.
    CHECK(!syllable(u"viỆt") && !syllable(u"ViỆt") && !syllable(u"vIệt") && !syllable(u"VIệT"));
    // …except read from TCVN3, where a capital with a tone mark comes back lowercase.
    CHECK(syllable(u"VIệT", true) && syllable(u"TRƯờNG", true) && syllable(u"ĐạI", true) && syllable(u"ấN", true));
    CHECK(!syllable(u"vIệt", true) && !syllable(u"TrƯờng", true));
    // Length: nothing over eight letters, nothing empty.
    CHECK(!syllable(u"") && !syllable(u"nghiêngng"));
}

// The letter classes handed to the engine are the engine's own: every Vietnamese letter, in
// a syllable of its own, is judged exactly as the engine judges that string.
TEST(charset_detect_syllable_agrees_with_the_engine) {
    const char16_t kLetters[] =
        u"aàảãáạăằẳẵắặâầẩẫấậeèẻẽéẹêềểễếệiìỉĩíịoòỏõóọôồổỗốộơờởỡớợuùủũúụưừửữứựyỳỷỹýỵ"
        u"AÀẢÃÁẠĂẰẲẴẮẶÂẦẨẪẤẬEÈẺẼÉẸÊỀỂỄẾỆIÌỈĨÍỊOÒỎÕÓỌÔỒỔỖỐỘƠỜỞỠỚỢUÙỦŨÚỤƯỪỬỮỨỰYỲỶỸÝỴ";
    int compared = 0;
    for (const char16_t* frame : {u"", u"b", u"đ", u"th", u"ng", u"tr"})
        for (const char16_t* coda : {u"", u"n", u"t", u"ng", u"c"})
            for (size_t i = 0; kLetters[i]; ++i) {
                const bool upper = i >= 72;
                std::u16string w = frame;
                if (upper)
                    for (char16_t& c : w) c = c == u'đ' ? u'Đ' : static_cast<char16_t>(c - 0x20);
                w.push_back(kLetters[i]);
                for (const char16_t* c = coda; *c; ++c) w.push_back(upper ? static_cast<char16_t>(*c - 0x20) : *c);
                char32_t wide[16];
                for (size_t k = 0; k < w.size(); ++k) wide[k] = w[k];
                const bool engine = SyllableValidator::isValidSyllable(wide, static_cast<int>(w.size()), false);
                CHECK_EQ(syllable(w), engine);  // one vowel: the tone mark has one place to be
                ++compared;
            }
    CHECK_EQ(compared, 6 * 5 * 144);
    // And every word of the corpus that is a syllable here is one for the engine.
    int words = 0;
    for (const char16_t* phrase : kCorpus) {
        std::u16string w;
        const std::u16string s = std::u16string(phrase) + u" ";
        for (char16_t c : s) {
            const bool letter = (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || c >= 0x00C0;
            if (letter) {
                w.push_back(c);
                continue;
            }
            if (!w.empty() && w.size() <= 8 && syllable(w)) {
                char32_t wide[8];
                for (size_t k = 0; k < w.size(); ++k) wide[k] = w[k];
                CHECK(SyllableValidator::isValidSyllable(wide, static_cast<int>(w.size()), false));
                ++words;
            }
            w.clear();
        }
    }
    CHECK(words > 800);
}

// ---- the corpus --------------------------------------------------------------------------------
TEST(charset_detect_corpus_is_never_read_as_the_wrong_encoding) {
    CHECK(kCorpusCount >= 200);
    int phrases[3] = {}, sure[3][3] = {};  // [bucket][Unicode / TCVN3 / VNI input]
    int wrong = 0, same = 0;
    for (size_t i = 0; i < kCorpusCount; ++i) {
        const std::u16string text = kCorpus[i];
        const int b = bucketOf(wordCount(text));
        ++phrases[b];
        const Encoding kInputs[] = {kUni, kTcvn, kVni};
        for (int e = 0; e < 3; ++e) {
            const std::u16string in = e == 0 ? text : to(text, kInputs[e]);
            const Detection d = detect(in);
            // A legacy form that is the very same characters as the Unicode text ("quý" in
            // TCVN3, "kính" in VNI): it IS Unicode — nothing to convert either way.
            const bool identical = e != 0 && in == text;
            const Encoding truth = identical ? kUni : kInputs[e];
            if (identical) ++same;
            if (d.sure && d.encoding != truth) {
                ++wrong;
                std::printf("  WRONG: \"%s\" as %s read as %s\n", test::show(text).c_str(), name(kInputs[e]),
                            name(d.encoding));
            }
            if (d.sure && d.encoding == truth) ++sure[b][e];
            else if (!d.sure && (b == 2 || std::getenv("VTX_DETECT_VERBOSE")))  // the long ones are worth a look
                std::printf("  not sure: \"%s\" as %s\n", test::show(text).c_str(), name(kInputs[e]));
            CHECK(!d.mixed);  // one encoding per phrase
        }
    }
    CHECK_EQ(wrong, 0);
    std::printf("  detect: %zu phrases (%d legacy forms identical to Unicode); sure, by length:\n", kCorpusCount, same);
    for (int b = 0; b < 3; ++b)
        std::printf("    %-9s %3d phrases   as TCVN3 %3d (%3d%%)   as VNI %3d (%3d%%)   as Unicode %3d (%3d%%)\n",
                    kBucketName[b], phrases[b], sure[b][1], sure[b][1] * 100 / phrases[b], sure[b][2],
                    sure[b][2] * 100 / phrases[b], sure[b][0], sure[b][0] * 100 / phrases[b]);
    CHECK(phrases[0] >= 40 && phrases[1] >= 60 && phrases[2] >= 100);
    // Floors (measured 2026-12: see the printed table): a change that makes the detector
    // timid shows here; one that makes it wrong shows above.
    CHECK(sure[2][1] * 100 >= phrases[2] * 97 && sure[2][2] * 100 >= phrases[2] * 97);  // 4+ words
    CHECK(sure[1][1] * 100 >= phrases[1] * 65 && sure[1][2] * 100 >= phrases[1] * 65);  // 2-3 words
    CHECK(sure[0][1] * 100 >= phrases[0] * 15 && sure[0][2] * 100 >= phrases[0] * 15);  // 1 word
    // Unicode with a letter only Unicode has is always sure.
    CHECK(sure[2][0] == phrases[2]);
}

// The examples of the request, by name.
TEST(charset_detect_drawing_labels) {
    for (const char16_t* label : {u"Mặt bằng tầng 2", u"Chi tiết móng M1", u"Thép chủ Ø16 a200", u"Tỷ lệ 1:100",
                                  u"Bê tông mác 250"}) {
        CHECK(sureIs(detect(label), kUni));
        CHECK(sureIs(detect(to(label, kTcvn)), kTcvn));
        CHECK(sureIs(detect(to(label, kVni)), kVni));
    }
    // One word with one accented letter is never enough on its own…
    CHECK(!detect(to(u"Việt", kTcvn)).sure && !detect(to(u"Việt", kVni)).sure);
    CHECK(!detect(to(u"Việt Nam", kTcvn)).sure && !detect(to(u"Việt Nam", kVni)).sure);
    // …a word with two Vietnamese letters is.
    for (const char16_t* w : {u"đường", u"nước", u"đã", u"đây", u"người", u"được"}) {
        CHECK(sureIs(detect(to(w, kTcvn)), kTcvn));
        CHECK(sureIs(detect(to(w, kVni)), kVni));
    }
    // The likelier encoding is still named when it is not sure.
    CHECK(detect(to(u"Việt", kTcvn)).encoding == kTcvn && detect(to(u"Việt", kVni)).encoding == kVni);
}

// Capitals. TCVN3: a capital with a tone mark has the code of its lowercase letter.
TEST(charset_detect_all_capitals) {
    for (const char16_t* title : {u"TRƯỜNG ĐẠI HỌC XÂY DỰNG", u"BẢN VẼ THI CÔNG", u"MẶT BẰNG TỔNG THỂ",
                                  u"CỘNG HÒA XÃ HỘI CHỦ NGHĨA VIỆT NAM", u"KÍNH GỬI", u"ĐƯỜNG"}) {
        const std::u16string tcvn3 = to(title, kTcvn), vni = to(title, kVni);
        CHECK(sureIs(detect(tcvn3), kTcvn));
        CHECK(sureIs(detect(vni), kVni));
        CHECK(sureIs(detect(title), kUni));
    }
    CHECK_EQ(to(u"VIỆT", kTcvn), std::u16string(u"VI\u00D6T"));  // the lowercase code, among capitals
    // Abbreviations with Đ are not held against the encoding that reads them.
    const Detection d = detect(to(u"QĐ của HĐND xã về việc xây dựng", kTcvn));
    CHECK(sureIs(d, kTcvn));
    CHECK_EQ(d.bad[static_cast<int>(kTcvn)], 0u);
    CHECK(sureIs(detect(to(u"QĐ của HĐND xã về việc xây dựng", kVni)), kVni));
}

// ---- Unicode -----------------------------------------------------------------------------------
TEST(charset_detect_unicode) {
    // A letter only Unicode has: sure, whatever else is there.
    for (const char16_t* s : {u"Việt", u"đ", u"ă", u"Kính gửi", u"Größe und Đường", u"Ø100, tỷ lệ 1:100", u"45° — độ dốc",
                              u"a\u0301 b\u0323"})
        CHECK(sureIs(detect(s), kUni));
    // Decomposed text (a combining tone mark) is Unicode.
    CHECK(sureIs(detect(u"Vie\u0323\u0302t Nam"), kUni));
    // Only letters Latin-1 has, valid Vietnamese as they stand, and no legacy reading of the
    // whole text: Unicode.
    for (const char16_t* s : {u"bà", u"là", u"và", u"tôi là", u"bà và tôi", u"Bê tông mác 250", u"hãy làm", u"Kính",
                              u"bình", u"quý", u"là 25 °C"})
        CHECK(sureIs(detect(s), kUni));
    // The same letters, but the text reads as well in a legacy encoding: Unicode is only the
    // likelier one. "có" is TCVN3 "cú" and VNI "cĩ"; "chó ý" is TCVN3 "chú ý"; "hoà bình" is
    // VNI "hồ bình".
    for (const char16_t* s : {u"có", u"tôi", u"cá", u"chó ý", u"hoà bình", u"Thép"}) {
        const Detection d = detect(s);
        CHECK(!d.sure && d.encoding == kUni);
    }
    CHECK_EQ(to(u"chú ý", kTcvn), std::u16string(u"chó ý"));
    CHECK_EQ(to(u"hồ bình", kVni), std::u16string(u"hoà bình"));
    // Counted as evidence: the words with a character of U+00A1…U+00FF, two units or more.
    const Detection d = detect(u"Bê tông mác 250, Ø16 × 2");
    CHECK_EQ(d.words, 3u);
    CHECK_EQ(d.good[static_cast<int>(kUni)], 3u);
    CHECK_EQ(d.unicodeLines, 0u);
}

// ---- what is not legacy Vietnamese -------------------------------------------------------------
TEST(charset_detect_other_text_is_never_legacy) {
    CHECK(kNegativeCount >= 100);
    int falsePositive = 0, unicode = 0, unsure = 0;
    for (const char16_t* s : kNegative) {
        const Detection d = detect(s);
        if (d.sure && d.encoding != kUni) {
            ++falsePositive;
            std::printf("  FALSE POSITIVE: \"%s\" read as %s\n", test::show(std::u16string(s)).c_str(), name(d.encoding));
        } else if (d.sure) {
            ++unicode;
        } else {
            ++unsure;
        }
        CHECK(!d.mixed);
    }
    std::printf("  detect: %zu texts that are not legacy Vietnamese: %d read as legacy, %d not sure, %d Unicode\n",
                kNegativeCount, falsePositive, unsure, unicode);
    CHECK_EQ(falsePositive, 0);
    // No evidence at all: not sure (and Unicode is the name it goes by).
    for (const char16_t* s : {u"", u" ", u"Plain text, 123.", u"Ø100", u"45°", u"±0.00", u"2×4", u"5 µm", u"50 N·m"}) {
        const Detection d = detect(s);
        CHECK(!d.sure && d.encoding == kUni);
    }
    // Notation is no evidence for TCVN3, though µ · × ¹ are its codes of à ã ì ạ…
    CHECK(!detect(u"torque 50 N·m, gap 5 µm, an m×n grid, see note to¹").sure);
    // …and no evidence against it either: real TCVN3 around it is still recognised.
    CHECK(sureIs(detect(to(u"Khe hở 5 µm, mô men xiết 50 N·m", kTcvn)), kTcvn));
    // One accented word of another language that happens to read as Vietnamese.
    for (const char16_t* s : {u"où", u"dû", u"laïc", u"Poäng", u"día", u"sí"}) {
        const Detection d = detect(s);
        CHECK(!(d.sure && d.encoding != kUni));
    }
}

// ---- several encodings in one text -------------------------------------------------------------
TEST(charset_detect_mixed_text) {
    const std::u16string uni = u"Mặt bằng tầng 2\n", tcvn3 = to(u"Chi tiết móng M1\nBê tông mác 250\n", kTcvn),
                         vni = to(u"Chi tiết móng M1\nBê tông mác 250\n", kVni);
    // Unicode lines next to legacy lines: the legacy encoding, flagged — convert() leaves
    // the Unicode lines alone.
    Detection d = detect(uni + tcvn3);
    CHECK(sureIs(d, kTcvn) && d.mixed);
    CHECK_EQ(d.unicodeLines, 1u);
    d = detect(vni + uni + vni);
    CHECK(sureIs(d, kVni) && d.mixed);
    CHECK_EQ(charset::convert(uni + tcvn3, kTcvn, kUni), std::u16string(u"Mặt bằng tầng 2\nChi tiết móng M1\nBê tông mác 250\n"));
    // Unicode lines next to lines that say nothing, or too little: Unicode.
    for (const char16_t* rest : {u"Scale 1:100\n", u"Ø100 × 2\n", u"45°\n", u"5 µm\n", u"có\n", u"déjà vu\n"}) {
        d = detect(uni + rest);
        CHECK(sureIs(d, kUni) && !d.mixed);
    }
    d = detect(uni + to(u"Việt", kTcvn));  // one legacy word is not enough to call the text mixed
    CHECK(sureIs(d, kUni) && !d.mixed);
    // The two legacy encodings together: neither is the encoding of the text.
    d = detect(tcvn3 + vni);
    CHECK(!d.sure);
    d = detect(tcvn3 + tcvn3 + tcvn3 + to(u"Việt Nam", kVni));  // …a stray word does not change the answer
    CHECK(sureIs(d, kTcvn) && !d.mixed);
    // Legacy text with another language in it: by the proportion.
    CHECK(sureIs(detect(tcvn3 + u"Größe"), kTcvn));
    CHECK(!detect(to(u"Bản vẽ", kTcvn) + u" Größe über Köln für Mädchen schön").sure);
}

// ---- size --------------------------------------------------------------------------------------
TEST(charset_detect_is_linear_and_bounded) {
    CHECK_EQ(charset::kDetectMaxUnits, size_t{262144});
    std::u16string unit;
    for (const char16_t* phrase : {u"Trường Đại học Xây dựng Hà Nội, ", u"mặt bằng kết cấu tầng 2 tỷ lệ 1:100. ",
                                   u"Thép chủ Ø16 a200, bê tông mác 250.\r\n"})
        unit += phrase;
    std::u16string big;
    while (big.size() < 1000000) big += unit;
    const std::u16string tcvn3 = to(big, kTcvn), vni = to(big, kVni);
    std::u16string other;  // nothing recognisable: every word is read three ways and fails
    while (other.size() < 1000000) other += u"Größe über Köln für Mädchen, déjà vu à la façade señor ";
    const auto t0 = std::chrono::steady_clock::now();
    const Detection a = detect(big), b = detect(tcvn3), c = detect(vni), d = detect(other);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK(sureIs(a, kUni) && sureIs(b, kTcvn) && sureIs(c, kVni) && !d.sure);
    std::printf("  detect: four texts of %zu units (first %zu looked at) in %lld ms\n", big.size(),
                charset::kDetectMaxUnits, static_cast<long long>(ms));
    CHECK(ms < 1000);  // ~15 ms on a desktop; the bound only catches something quadratic
    // Only the first kDetectMaxUnits are looked at: what follows cannot change the answer…
    std::u16string head = to(u"Mặt bằng kết cấu tầng 2\n", kTcvn);
    while (head.size() < charset::kDetectMaxUnits + 100) head += u"plain ascii line of text\n";
    CHECK(sureIs(detect(head + to(u"Chi tiết móng M1 tỷ lệ 1:25", kVni) + u"\nViệt Nam"), kTcvn));
    // …and the cut never lands inside a word (the last word before it is dropped whole).
    std::u16string edge(charset::kDetectMaxUnits - 3, u' ');
    edge += to(u"đường", kTcvn);  // starts before the limit, ends after it
    CHECK(!detect(edge).sure);
    CHECK_EQ(detect(edge).words, 0u);
    // One endless run without a space or a line break: one word, no syllable; past the limit
    // it is dropped whole like any word the cut lands in.
    const std::u16string run(100000, static_cast<char16_t>(0x00E2));
    CHECK(!detect(run).sure);
    CHECK_EQ(detect(run).words, 1u);
    CHECK_EQ(detect(run).bad[static_cast<int>(kUni)], 1u);
    const std::u16string longer(600000, static_cast<char16_t>(0x00E2));
    CHECK(!detect(longer).sure);
    CHECK_EQ(detect(longer).words, 0u);
    // The same answer however often it is asked: nothing is kept between calls.
    CHECK(sureIs(detect(tcvn3), kTcvn) && sureIs(detect(big), kUni));
}
