import UIKit
let t0 = CACurrentMediaTime()
var out: [String] = []
let df: DateFormatter = { let f = DateFormatter(); f.dateFormat = "HH:mm:ss.SSS"; return f }()
func L(_ s: String) {
    let l = df.string(from: Date()) + " " + s
    out.append(l); print(l)
    let u = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("log.txt")
    try? out.joined(separator: "\n").write(to: u, atomically: true, encoding: .utf8)
}
var wantMode = ProcessInfo.processInfo.arguments.contains("apple") ? "vi_VN" : "viettelex"
final class TF: UITextField {
    override var textInputContextIdentifier: String? { "probe-" + wantMode }
    override var textInputMode: UITextInputMode? {
        for m in UITextInputMode.activeInputModes {
            let id = (m.value(forKey: "identifier") as? String) ?? ""
            if id.contains(wantMode) { return m }
        }
        return super.textInputMode
    }
}
final class VC: UIViewController {
    let tf = TF(); let bar = UIView(); var lastGuide: CGRect = .null
    override func viewDidLoad() {
        super.viewDidLoad(); view.backgroundColor = .white
        bar.backgroundColor = .systemYellow; view.addSubview(bar); bar.addSubview(tf)
        tf.borderStyle = .roundedRect; tf.placeholder = "Message"; tf.autocorrectionType = .default
        bar.frame = CGRect(x: 0, y: UIScreen.main.bounds.height-84, width: UIScreen.main.bounds.width, height: 50)
        tf.frame = CGRect(x: 10, y: 5, width: bar.bounds.width-20, height: 40)
        _ = view.keyboardLayoutGuide.layoutFrame
        let v = UIView(); v.isHidden = true; v.translatesAutoresizingMaskIntoConstraints = false; view.addSubview(v)
        NSLayoutConstraint.activate([v.topAnchor.constraint(equalTo: view.keyboardLayoutGuide.topAnchor), v.leftAnchor.constraint(equalTo: view.leftAnchor), v.widthAnchor.constraint(equalToConstant: 1), v.heightAnchor.constraint(equalToConstant: 1)])
        for n in [UIResponder.keyboardWillShowNotification, UIResponder.keyboardDidShowNotification, UIResponder.keyboardWillChangeFrameNotification, UIResponder.keyboardDidChangeFrameNotification, UIResponder.keyboardWillHideNotification, UIResponder.keyboardDidHideNotification] {
            NotificationCenter.default.addObserver(forName: n, object: nil, queue: nil) { [weak self] x in
                let b = x.userInfo?[UIResponder.keyboardFrameBeginUserInfoKey] as? CGRect ?? .null
                let e = x.userInfo?[UIResponder.keyboardFrameEndUserInfoKey] as? CGRect ?? .null
                let d = x.userInfo?[UIResponder.keyboardAnimationDurationUserInfoKey] as? Double ?? -1
                let name = n.rawValue.replacingOccurrences(of: "UIKeyboard", with: "").replacingOccurrences(of: "Notification", with: "")
                L("\(name) begin=\(b.minY)/\(b.height) end=\(e.minY)/\(e.height) dur=\(d)")
                if name == "WillShow", let s = self { s.bar.frame.origin.y = e.minY - 50 }
                if name == "WillHide", let s = self { s.bar.frame.origin.y = s.view.bounds.height - 84 }
            }
        }
        let dl = CADisplayLink(target: self, selector: #selector(tick)); dl.add(to: .main, forMode: .common)
    }
    @objc func tick() {
        let g = view.keyboardLayoutGuide.layoutFrame
        if g != lastGuide { lastGuide = g; L("  guide y=\(g.minY) h=\(g.height)") }
    }
    override func viewDidAppear(_ a: Bool) {
        super.viewDidAppear(a)
        L("modes " + UITextInputMode.activeInputModes.map { ($0.value(forKey: "identifier") as? String) ?? "?" }.joined(separator: ","))
        let d = ProcessInfo.processInfo.environment["FIRST_DELAY"].flatMap(Double.init) ?? 1.0
        for i in 0..<3 {
            DispatchQueue.main.asyncAfter(deadline: .now() + d + Double(i)*10) { L("=== FOCUS \(i+1)"); self.tf.becomeFirstResponder() }
            DispatchQueue.main.asyncAfter(deadline: .now() + d + Double(i)*10 + 7.8) { L("bar maxY=\(self.bar.frame.maxY) requested=\((self.tf.textInputMode?.value(forKey: "identifier") as? String) ?? "nil") lang=\(self.tf.textInputMode?.primaryLanguage ?? "nil") windows=\(UIApplication.shared.connectedScenes.compactMap{$0 as? UIWindowScene}.flatMap{$0.windows}.map{String(describing: type(of: $0))})") }
            if i < 2 { DispatchQueue.main.asyncAfter(deadline: .now() + d + Double(i)*10 + 8) { L("=== BLUR"); self.tf.resignFirstResponder() } }
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + d + 29) { L("DONE") }
    }
}
final class AD: UIResponder, UIApplicationDelegate {
    var window: UIWindow?
    func application(_ a: UIApplication, didFinishLaunchingWithOptions o: [UIApplication.LaunchOptionsKey: Any]?) -> Bool { true }
    func application(_ a: UIApplication, configurationForConnecting s: UISceneSession, options: UIScene.ConnectionOptions) -> UISceneConfiguration {
        let c = UISceneConfiguration(name: nil, sessionRole: s.role); c.delegateClass = SD.self; return c }
}
final class SD: UIResponder, UIWindowSceneDelegate {
    var window: UIWindow?
    func scene(_ s: UIScene, willConnectTo: UISceneSession, options: UIScene.ConnectionOptions) {
        let w = UIWindow(windowScene: s as! UIWindowScene); w.rootViewController = VC(); w.makeKeyAndVisible(); window = w }
}
UIApplicationMain(CommandLine.argc, CommandLine.unsafeArgv, nil, NSStringFromClass(AD.self))
