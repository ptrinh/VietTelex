import UIKit
@objc(KBVC) final class KBVC: UIInputViewController {
    static let v = (try? String(contentsOfFile: "/private/tmp/hostprobe-variant", encoding: .utf8))?.trimmingCharacters(in: .whitespacesAndNewlines) ?? "plain"
    var hc: NSLayoutConstraint!
    static let H: CGFloat = 266
    func L(_ s: String) { let f = DateFormatter(); f.dateFormat = "HH:mm:ss.SSS"; NSLog("KBPROBE %@ [%@] %@", f.string(from: Date()), Self.v, s) }
    override func loadView() {
        if Self.v.contains("self") { let i = UIInputView(frame: .init(x:0,y:0,width:402,height:Self.H), inputViewStyle: .keyboard); i.allowsSelfSizing = true; view = i; inputView = i }
        else { super.loadView() }
        if Self.v.contains("frame") { view.frame = .init(x:0,y:0,width:402,height:Self.H) }
    }
    override func viewDidLoad() {
        super.viewDidLoad()
        if Self.v.contains("pref") { preferredContentSize = .init(width: 402, height: Self.H) }
        let c = UIView(); c.backgroundColor = .systemTeal; c.translatesAutoresizingMaskIntoConstraints = false; view.addSubview(c)
        let h = c.heightAnchor.constraint(equalToConstant: Self.v.contains("late") ? 251 : Self.H); hc = h; h.priority = Self.v.contains("req") ? .required : .init(999)
        NSLayoutConstraint.activate([h, c.topAnchor.constraint(equalTo: view.topAnchor), c.bottomAnchor.constraint(equalTo: view.bottomAnchor), c.leftAnchor.constraint(equalTo: view.leftAnchor), c.rightAnchor.constraint(equalTo: view.rightAnchor)])
        L("didLoad")
    }
    override func viewWillAppear(_ a: Bool) { super.viewWillAppear(a); L("willAppear \(view.bounds.height)"); hc.constant = Self.H }
    override func viewDidLayoutSubviews() { super.viewDidLayoutSubviews(); L("layout \(view.bounds.size)") }
    override func viewDidAppear(_ a: Bool) { super.viewDidAppear(a); L("didAppear \(view.bounds.height)")
        if Self.v.contains("nudge") { DispatchQueue.main.asyncAfter(deadline: .now() + 0.7) { self.L("nudge"); self.hc.constant = Self.H + 1; DispatchQueue.main.async { self.hc.constant = Self.H } } } }
}
