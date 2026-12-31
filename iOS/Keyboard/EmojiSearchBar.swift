// EmojiSearchBar — hàng trên cùng của chế độ tìm emoji: ô tìm TỰ VẼ (extension không
// dùng được bàn phím hệ thống cho ô tìm) + dải kết quả cuộn ngang. Phím chữ bên dưới
// là phím VietTelex thật; KeyboardView chặn phím và đẩy vào EmojiSearchSession.
//
// Mượt khi gõ (#229, 26/12/2026). Trước: MỖI phím xoá rồi tạo lại tới 60 nút, mỗi nút lấy ảnh
// bằng `EmojiAtlasStore.tile` trên main — kết quả tìm nằm rải khắp các trang atlas nên một phím
// giải mã nhiều trang PNG (~1,3 MB/trang, LRU chỉ 4 trang) ngay trong lúc gõ. Giờ:
//   • chữ trong ô tìm đổi ngay (`setQuery`), kết quả đổi riêng (`setResults`);
//   • chỉ dựng các ô ĐANG THẤY (+ vài ô đệm), cuộn tới đâu dựng tới đó, ô được dùng lại;
//   • ảnh lấy qua SuggestionEmojiTiles: giải mã ở luồng nền, mỗi trang một lần, ô trống một nhịp
//     rồi có ảnh — main không bao giờ giải mã trang.
import UIKit

/// Một ô kết quả: nút dùng lại, nhớ emoji đang mang.
private final class EmojiResultCell: UIButton {
    var emoji = ""
    let tile = UIImageView()
}

final class EmojiSearchBar: UIView {
    var onPick: ((String) -> Void)?
    var onClear: (() -> Void)?

    private let field = UIView()
    private let icon = UIImageView()
    private let label = UILabel()
    private let caret = UIView()
    private let clear = UIButton(type: .custom)
    private let results = UIScrollView()
    private let emptyLabel = UILabel()
    /// Ô đã tạo (dùng lại qua các lần tìm); `built` ô đầu đang mang kết quả hiện tại.
    private var cells: [EmojiResultCell] = []
    private var built = 0
    private(set) var shownResults: [String] = []
    private var shownQuery: String?
    private let dark: Bool
    /// Ảnh emoji từ atlas, giải mã ở nền (xem đầu file). Không atlas ⇒ ô vẽ chữ.
    private let tiles: SuggestionEmojiTiles
    static let cellSize: CGFloat = 38
    static let cellGap: CGFloat = 2
    static let emojiFont: CGFloat = 28
    /// Ô đệm dựng sẵn ngoài mép phải vùng thấy.
    static let lookahead = 4
    /// Test: thay cách mở atlas (như KeyboardView.barEmojiOpener).
    nonisolated(unsafe) static var tileOpener: (() -> EmojiAtlasStore?)?
    private var fieldWidth: NSLayoutConstraint!

    init(dark: Bool) {
        self.dark = dark
        let scale = UIScreen.main.scale, pad = UIDevice.current.userInterfaceIdiom == .pad
        // Giữ `EmojiAtlasStore.current` (chỉ manifest + index mmap, không giải mã trang): bộ lọc
        // "emoji vẽ được" của EmojiSearch hỏi nó thay vì nạp font Apple Color Emoji.
        _ = EmojiAtlas.loadForKeyboard(scale: scale, pad: pad)
        tiles = SuggestionEmojiTiles(fontSize: Self.emojiFont, scale: scale, capacity: 48,
                                     open: Self.tileOpener ?? SuggestionEmojiTiles.keyboardOpener(scale: scale, pad: pad))
        super.init(frame: .zero)
        tiles.onReady = { [weak self] e in self?.tileReady(e) }
        results.delegate = self
        let ink: UIColor = dark ? .white : .black
        backgroundColor = KeyboardView.touchableClear(dark: dark)
        // Cùng nền ô tìm ở lưới emoji (≈ tertiarySystemFill) — chuyển qua lại không đổi màu.
        field.backgroundColor = UIColor(red: 118 / 255, green: 118 / 255, blue: 128 / 255, alpha: dark ? 0.24 : 0.12)
        field.layer.cornerRadius = 9
        field.translatesAutoresizingMaskIntoConstraints = false
        addSubview(field)

        icon.image = UIImage(systemName: "magnifyingglass",
            withConfiguration: UIImage.SymbolConfiguration(pointSize: 13, weight: .medium))
        icon.tintColor = ink.withAlphaComponent(0.5)
        icon.translatesAutoresizingMaskIntoConstraints = false
        field.addSubview(icon)

        label.font = .systemFont(ofSize: 16)
        label.lineBreakMode = .byTruncatingHead
        label.translatesAutoresizingMaskIntoConstraints = false
        field.addSubview(label)

        caret.backgroundColor = .systemBlue
        caret.translatesAutoresizingMaskIntoConstraints = false
        field.addSubview(caret)

        clear.setImage(UIImage(systemName: "xmark.circle.fill",
            withConfiguration: UIImage.SymbolConfiguration(pointSize: 14)), for: .normal)
        clear.tintColor = ink.withAlphaComponent(0.35)
        clear.accessibilityLabel = L("Xoá ô tìm")
        clear.addAction(UIAction { [weak self] _ in self?.onClear?() }, for: .touchUpInside)
        clear.translatesAutoresizingMaskIntoConstraints = false
        field.addSubview(clear)

        results.showsHorizontalScrollIndicator = false
        results.disableKeyboardEdgeEffects()   // iOS 26 làm mờ dải kết quả tìm (Phil 27/09)
        results.alwaysBounceHorizontal = true
        results.translatesAutoresizingMaskIntoConstraints = false
        addSubview(results)

        emptyLabel.font = .systemFont(ofSize: 13)
        emptyLabel.textColor = ink.withAlphaComponent(0.4)
        emptyLabel.translatesAutoresizingMaskIntoConstraints = false
        addSubview(emptyLabel)

        fieldWidth = field.widthAnchor.constraint(equalToConstant: 120)
        NSLayoutConstraint.activate([
            field.leftAnchor.constraint(equalTo: leftAnchor, constant: 6),
            field.topAnchor.constraint(equalTo: topAnchor, constant: 5),
            field.bottomAnchor.constraint(equalTo: bottomAnchor, constant: -3),
            fieldWidth,
            icon.leftAnchor.constraint(equalTo: field.leftAnchor, constant: 8),
            icon.centerYAnchor.constraint(equalTo: field.centerYAnchor),
            label.leftAnchor.constraint(equalTo: icon.rightAnchor, constant: 5),
            label.centerYAnchor.constraint(equalTo: field.centerYAnchor),
            label.rightAnchor.constraint(lessThanOrEqualTo: clear.leftAnchor, constant: -3),
            caret.leftAnchor.constraint(equalTo: label.rightAnchor, constant: 1),
            caret.centerYAnchor.constraint(equalTo: field.centerYAnchor),
            caret.widthAnchor.constraint(equalToConstant: 2),
            caret.heightAnchor.constraint(equalToConstant: 20),
            clear.rightAnchor.constraint(equalTo: field.rightAnchor, constant: -2),
            clear.centerYAnchor.constraint(equalTo: field.centerYAnchor),
            clear.widthAnchor.constraint(equalToConstant: 28),
            clear.heightAnchor.constraint(equalTo: field.heightAnchor),
            results.leftAnchor.constraint(equalTo: field.rightAnchor, constant: 6),
            results.rightAnchor.constraint(equalTo: rightAnchor),
            results.topAnchor.constraint(equalTo: topAnchor),
            results.bottomAnchor.constraint(equalTo: bottomAnchor),
            emptyLabel.leftAnchor.constraint(equalTo: results.leftAnchor, constant: 4),
            emptyLabel.centerYAnchor.constraint(equalTo: field.centerYAnchor),
        ])
        update(query: "", results: [])
    }

    required init?(coder: NSCoder) { fatalError() }

    /// Vẽ lại ô tìm + kết quả. Query rỗng → placeholder + gợi ý Recents.
    func update(query: String, results list: [String]) {
        setQuery(query)
        setResults(list, query: query)
    }

    /// Chữ trong ô tìm — rẻ, gọi ngay ở mỗi phím.
    func setQuery(_ query: String) {
        guard query != shownQuery else { return }
        shownQuery = query
        let ink: UIColor = dark ? .white : .black
        if query.isEmpty {
            label.text = L("Tìm emoji")
            label.textColor = ink.withAlphaComponent(0.4)
        } else {
            label.text = query
            label.textColor = ink
        }
        clear.isHidden = query.isEmpty
        let textW = (label.text! as NSString).size(withAttributes: [.font: label.font!]).width
        let maxW = max((bounds.width > 0 ? bounds.width : 320) * 0.45, 120)
        fieldWidth.constant = min(max(textW + 84, 120), maxW)   // chừa icon + nút xoá: placeholder khỏi bị cắt "…m emoji"
    }

    /// Kết quả của `query`. Cùng danh sách đang hiện ⇒ không đụng ô nào.
    func setResults(_ list: [String], query: String) {
        emptyLabel.isHidden = !list.isEmpty
        emptyLabel.text = query.isEmpty ? L("Gõ để tìm: tim, chó, cười…") : L("Không thấy emoji")
        guard list != shownResults else { return }
        shownResults = list
        for c in cells.prefix(built) { c.isHidden = true }
        built = 0
        let step = Self.cellSize + Self.cellGap
        results.contentSize = CGSize(width: CGFloat(list.count) * step, height: Self.cellSize)
        results.contentOffset = .zero
        buildVisible()
    }

    /// Dựng các ô tới mép phải vùng đang thấy (+ `lookahead`); ô đã dựng không dựng lại.
    private func buildVisible() {
        let step = Self.cellSize + Self.cellGap
        let width = results.bounds.width > 0 ? results.bounds.width : 320
        let want = min(shownResults.count, Int(((results.contentOffset.x + width) / step).rounded(.up)) + Self.lookahead)
        guard built < want else { return }
        let y = max((bounds.height - Self.cellSize) / 2, 0)
        while built < want {
            let cell: EmojiResultCell
            if built < cells.count {
                cell = cells[built]
            } else {
                cell = EmojiResultCell(type: .custom)
                cell.tile.contentMode = .scaleAspectFit
                cell.tile.isUserInteractionEnabled = false
                cell.addSubview(cell.tile)
                cell.titleLabel?.font = .systemFont(ofSize: Self.emojiFont)
                cell.addAction(UIAction { [weak self, weak cell] _ in
                    if let e = cell?.emoji, !e.isEmpty { self?.onPick?(e) }
                }, for: .touchUpInside)
                results.addSubview(cell)
                cells.append(cell)
                debugCellsCreated += 1
            }
            cell.frame = CGRect(x: CGFloat(built) * step, y: y, width: Self.cellSize, height: Self.cellSize)
            cell.isHidden = false
            let e = shownResults[built]
            if cell.emoji != e || (cell.tile.image == nil && cell.currentTitle == nil) {
                cell.emoji = e
                cell.accessibilityLabel = e
                apply(tiles.lookup(e), to: cell)
            }
            built += 1
        }
        tiles.flush()
    }

    private func apply(_ found: SuggestionEmojiTiles.Lookup, to cell: EmojiResultCell) {
        switch found {
        case .image(let img):
            let side = tiles.side
            cell.setTitle(nil, for: .normal)
            cell.tile.image = img
            cell.tile.frame = CGRect(x: (Self.cellSize - side) / 2, y: (Self.cellSize - side) / 2, width: side, height: side)
            cell.tile.isHidden = false
        case .text:                       // không atlas / emoji không có ảnh ⇒ chữ như trước
            cell.tile.image = nil
            cell.tile.isHidden = true
            cell.setTitle(cell.emoji, for: .normal)
        case .pending:                    // trống một nhịp, không bao giờ hiện emoji khác
            cell.tile.image = nil
            cell.tile.isHidden = true
            cell.setTitle(nil, for: .normal)
        }
    }

    /// Ảnh của `e` vừa giải mã xong (main): chỉ ô còn mang đúng emoji đó nhận.
    private func tileReady(_ e: String) {
        for c in cells.prefix(built) where c.emoji == e {
            let found = tiles.lookup(e)
            if found != .pending { apply(found, to: c) }
        }
    }

    /// Số ô đã TẠO từ đầu (test: ô được dùng lại, không tạo theo số kết quả).
    private(set) var debugCellsCreated = 0
    /// Số ô đang mang kết quả hiện tại (test: chỉ dựng phần đang thấy).
    var debugBuiltCells: Int { built }
    #if DEBUG
    func debugDrainTiles() { tiles.debugDrain() }
    var debugQueryText: String? { label.text }
    /// Cuộn dải kết quả (như tay vuốt): ô mới vào tầm thấy được dựng.
    func debugScrollResults(x: CGFloat) { results.contentOffset = CGPoint(x: x, y: 0); buildVisible() }
    /// Emoji của các ô đang hiện đã có ảnh / chữ.
    var debugShownCells: [(emoji: String, hasImage: Bool, text: String?)] {
        cells.prefix(built).map { ($0.emoji, $0.tile.image != nil, $0.currentTitle) }
    }
    #endif

    override func layoutSubviews() {
        super.layoutSubviews()
        let y = max((bounds.height - Self.cellSize) / 2, 0)
        for c in cells.prefix(built) { c.frame.origin.y = y }
        buildVisible()                    // lần đầu chưa có bề ngang thật; xoay máy rộng thêm
    }
}

extension EmojiSearchBar: UIScrollViewDelegate {
    func scrollViewDidScroll(_ scrollView: UIScrollView) { buildVisible() }
}

/// Tên cố định của các nút trong log Debug mode — kết quả tìm (emoji) và chữ đang tìm không bao giờ vào log.
extension EmojiSearchBar: TouchLogNaming {
    func touchLogName(for view: UIView) -> TouchLogName? {
        if view === clear { return "emoji-search-clear" }
        return view is EmojiResultCell ? "emoji-result" : nil
    }
}
