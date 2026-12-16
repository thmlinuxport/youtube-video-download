import Foundation

enum VideoLink {
    static func id(_ input: String) -> String? {
        let text = input.trimmingCharacters(in: .whitespacesAndNewlines)
        guard let parts = URLComponents(string: text.contains("://") ? text : "https://" + text),
              ["http", "https"].contains(parts.scheme?.lowercased() ?? ""),
              parts.user == nil, parts.password == nil,
              let host = parts.host?.lowercased() else { return nil }
        let components = parts.path.split(separator: "/").map(String.init)
        var candidate: String?
        switch host {
        case "youtu.be", "www.youtu.be":
            candidate = components.first
        case "youtube.com", "www.youtube.com", "m.youtube.com", "music.youtube.com",
             "youtube-nocookie.com", "www.youtube-nocookie.com":
            if components == ["watch"] {
                candidate = parts.queryItems?.first { $0.name == "v" }?.value
            } else if components.count >= 2 && ["embed","live","shorts","v"].contains(components[0]) {
                candidate = components[1]
            }
        default: return nil
        }
        guard let id = candidate, id.utf8.count == 11,
              id.range(of: "^[a-zA-Z0-9_-]{11}$", options: .regularExpression) != nil else { return nil }
        return id
    }

    static func fileName(_ title: String, id: String) -> String {
        let forbidden = CharacterSet(charactersIn: "/:\\?*\"<>|").union(.controlCharacters)
        let name = title.components(separatedBy: forbidden).joined(separator: " ")
            .trimmingCharacters(in: .whitespacesAndNewlines.union(CharacterSet(charactersIn: ".")))
        var stem = ""
        for c in name {
            guard stem.utf8.count + String(c).utf8.count <= 160 else { break }
            stem.append(c)
        }
        return stem.isEmpty ? id : "\(stem) [\(id)]"
    }
}
