import Foundation
let id = "YE7VzlLtp-4"
for input in ["https://youtu.be/\(id)?si=2", "youtube.com/watch?list=1&v=\(id)",
              " https://m.youtube.com/shorts/\(id) ", "https://www.youtube.com/embed/\(id)"] {
    precondition(VideoLink.id(input) == id)
}
for input in ["https://youtube.com.example/watch?v=\(id)", "https://youtu.be/aa",
              "https://example.com/watch?v=\(id)", "youtube.com/playlist?list=1", "file:///tmp/test"] {
    precondition(VideoLink.id(input) == nil)
}
precondition(VideoLink.fileName("../../", id:id) == id)
precondition(VideoLink.fileName("Тест/ролик", id:id) == "Тест ролик [\(id)]")
precondition(VideoLink.fileName(String(repeating: "🎬", count: 100), id:id).utf8.count < 200)
print("URL and filename tests passed")
