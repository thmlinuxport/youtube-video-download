import SwiftUI
import AVKit
import Photos

@main
struct TubePocketApp: App {
    var body: some Scene {
        WindowGroup {
            DownloaderView().preferredColorScheme(.dark)
        }
    }
}

private struct PreviewInfo: Decodable {
    let title: String
    let author_name: String
}

private let violet = Color(red:0.16, green:0.075, blue:0.22)
private let accent = Color(red:0.19, green:0.64, blue:1)
private let canvas = Color(red:0.075, green:0.012, blue:0.11)

@MainActor
private final class Library: ObservableObject {
    @Published var files: [URL] = []
    @Published var message = ""
    @Published var fraction = 0.0
    @Published var busy = false
    @Published var failed = false
    @Published var alert: String?
    private var task: Task<Void, Never>?
    private var current: UUID?

    func refresh() {
        guard let root = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first else { return }
        let urls = (try? FileManager.default.contentsOfDirectory(at: root,
            includingPropertiesForKeys: [.creationDateKey], options: .skipsHiddenFiles)) ?? []
        func date(_ file: URL) -> Date {
            (try? file.resourceValues(forKeys: [.creationDateKey]).creationDate) ?? .distantPast
        }
        files = urls.filter { ["mp4", "mp3", "m4a"].contains($0.pathExtension.lowercased()) }
            .sorted { date($0) > date($1) }
    }

    func reset() {
        if !busy { fraction = 0; failed = false; message = "" }
    }

    func start(_ request: Request) {
        guard !busy else { return }
        let token = UUID()
        current = token
        reset()
        busy = true
        message = "Поиск дорожек…"
        task = Task {
            defer { busy = false; current = nil; task = nil }
            do {
                let url = try await Media.save(request) { [weak self] amount, label in
                    Task { @MainActor [weak self] in
                        guard let self, self.current == token, self.fraction <= amount else { return }
                        self.fraction = amount
                        self.message = label
                    }
                }
                fraction = 1
                message = "Сохранено в «Файлы» · " + url.pathExtension.uppercased()
                refresh()
            } catch {
                fraction = 0
                failed = !Task.isCancelled
                message = failed ? error.localizedDescription : "Загрузка отменена"
            }
        }
    }

    func cancel() {
        current = nil
        message = "Отмена…"
        task?.cancel()
    }

    func saveToPhotos(_ file: URL) {
        Task {
            let access = await PHPhotoLibrary.requestAuthorization(for: .addOnly)
            guard access == .authorized || access == .limited else {
                alert = "Разрешите добавление видео в «Фото» в настройках iPhone."
                return
            }
            do {
                try await PHPhotoLibrary.shared().performChanges {
                    PHAssetChangeRequest.creationRequestForAssetFromVideo(atFileURL: file)
                }
                alert = "Видео добавлено в «Фото»."
            } catch { alert = "Не удалось добавить видео. Файл доступен в «Файлах»." }
        }
    }
}

private struct PlayerItem: Identifiable {
    let id: URL
}

private struct Playback: View {
    @State private var player: AVPlayer
    init(file: URL) { _player = State(initialValue: AVPlayer(url: file)) }
    var body: some View {
        VideoPlayer(player: player)
            .onAppear { player.play() }
            .onDisappear { player.pause() }
    }
}

private struct DownloaderView: View {
    @StateObject private var library = Library()
    @Environment(\.scenePhase) private var phase
    @State private var link = ""
    @State private var preview: PreviewInfo?
    @State private var previewID = ""
    @State private var player: PlayerItem?
    @State private var about = false
    @FocusState private var editing: Bool
    @AppStorage("mode") private var mode = Mode.video
    @AppStorage("height") private var height = 0
    @AppStorage("rate") private var rate = 0
    private var id: String? { VideoLink.id(link) }
    private var details: PreviewInfo? { previewID == id ? preview : nil }
    private var audio: Bool { mode == .audio }

    var body: some View {
        NavigationStack {
            ZStack {
                LinearGradient(colors: [Color(red:0.16, green:0.025, blue:0.235),canvas,canvas],
                               startPoint: .topLeading, endPoint: .bottomTrailing).ignoresSafeArea()
                ScrollView {
                    VStack(alignment:.leading,spacing:20) {
                        HStack(spacing:12) {
                            Image(systemName:"arrow.down.to.line").font(.title2.bold())
                                .frame(width:45,height:45)
                                .background(LinearGradient(colors:[accent,.indigo],startPoint:.topLeading,
                                                           endPoint:.bottomTrailing),in:RoundedRectangle(cornerRadius:14))
                            VStack(alignment:.leading, spacing:0) {
                                Text("TubePocket").font(.title.bold())
                                Text("YouTube Downloader").font(.subheadline).foregroundStyle(.secondary)
                            }
                            Spacer()
                            Button { about = true } label: {
                                Image(systemName:"info.circle").font(.title3).padding(8)
                            }.accessibilityLabel("О программе")
                        }
                        VStack(alignment:.leading,spacing:14) {
                            Text("Ссылка на видео").font(.subheadline.weight(.semibold))
                            HStack(spacing:10) {
                                TextField("youtube.com/watch?v=…",text:$link)
                                    .textInputAutocapitalization(.never).autocorrectionDisabled()
                                    .keyboardType(.URL).focused($editing).submitLabel(.done)
                                    .onSubmit { editing = false }
                                if !link.isEmpty {
                                    Button { link = "" } label: { Image(systemName:"xmark.circle.fill") }
                                        .foregroundStyle(.secondary).accessibilityLabel("Очистить")
                                }
                                PasteButton(payloadType:String.self) { values in
                                    if let value = values.first { link = value; editing = false }
                                }.labelStyle(.iconOnly).tint(violet)
                            }
                            .padding(.leading,12).padding(.trailing,5).frame(minHeight:48)
                            .background(canvas,in:RoundedRectangle(cornerRadius:12))
                            .overlay(RoundedRectangle(cornerRadius:12).stroke(editing ? accent : Color.white.opacity(0.18)))
                            if let id {
                                HStack(spacing:12) {
                                    AsyncImage(url:URL(string:"https://i.ytimg.com/vi/\(id)/mqdefault.jpg")) { image in
                                        image.resizable().scaledToFill()
                                    } placeholder: {
                                        ZStack { canvas; Image(systemName:"play.rectangle").foregroundColor(accent) }
                                    }.frame(width:112,height:63).clipShape(RoundedRectangle(cornerRadius:9))
                                    VStack(alignment:.leading,spacing:4) {
                                        Text(details?.title ?? "Видео YouTube").font(.subheadline.weight(.semibold)).lineLimit(2)
                                        Text(details?.author_name ?? id).font(.caption).foregroundStyle(.secondary).lineLimit(1)
                                    }
                                }
                            } else {
                                Text(link.isEmpty ? "Вставьте ссылку на ролик или Shorts" : "Проверьте ссылку на YouTube")
                                    .font(.footnote).foregroundColor(link.isEmpty ? .secondary : .orange)
                            }
                        }.panel().disabled(library.busy)
                        VStack(spacing:14) {
                            Picker("Режим",selection:$mode) {
                                ForEach(Mode.allCases,id:\.self) { Text($0.rawValue).tag($0) }
                            }.pickerStyle(.segmented)
                            HStack {
                                Label(audio ? "Формат" : "Качество", systemImage: audio ? "waveform" : "film")
                                    .font(.subheadline)
                                Spacer()
                                if audio {
                                    Picker("Формат",selection:$rate) {
                                        Text("M4A").tag(0)
                                        ForEach([128,192,256,320],id:\.self) { Text("MP3 · \($0) кбит/с").tag($0) }
                                    }.labelsHidden()
                                } else {
                                    Picker("Качество",selection:$height) {
                                        Text("Лучшее").tag(0)
                                        ForEach([2160,1440,1080,720,480,360,240,144],id:\.self) {
                                            Text("до \(String($0))p").tag($0)
                                        }
                                    }.labelsHidden()
                                }
                            }
                        }.panel().disabled(library.busy)
                        VStack(spacing:10) {
                            if !library.message.isEmpty {
                                HStack {
                                    Text(library.message).font(.footnote)
                                        .foregroundColor(library.failed ? .orange : .secondary)
                                    Spacer()
                                    if library.busy && library.fraction > 0 {
                                        Text(library.fraction,format:.percent.precision(.fractionLength(0)))
                                            .font(.footnote.monospacedDigit())
                                    }
                                }
                            }
                            if library.busy {
                                if library.fraction == 0 { ProgressView() }
                                else { ProgressView(value:library.fraction) }
                            }
                            Button {
                                editing = false
                                if library.busy { library.cancel() }
                                else if let id {
                                    library.start(Request(id:id,title:details?.title ?? "",mode:mode,limit:height,mp3Rate:rate))
                                }
                            } label: {
                                Label(library.busy ? "Отменить загрузку" : (audio ? "Скачать аудио" : "Скачать видео"),
                                      systemImage:library.busy ? "xmark" : "arrow.down.to.line")
                                    .font(.headline).frame(maxWidth:.infinity,minHeight:52)
                                    .foregroundStyle(.white)
                                    .background(library.busy ? violet : Color.blue,in:RoundedRectangle(cornerRadius:15))
                            }
                            .disabled(id == nil && !library.busy).opacity(id == nil && !library.busy ? 0.5 : 1)
                            Text("Файлы  ›  На iPhone  ›  TubePocket").font(.caption).foregroundStyle(.secondary)
                        }
                        if !library.files.isEmpty {
                            Text("Загрузки").font(.title3.bold())
                            LazyVStack(spacing:10) {
                                ForEach(library.files,id:\.self) { file in fileRow(file) }
                            }
                        }
                    }.frame(maxWidth:560).padding(20).frame(maxWidth:.infinity)
                }.scrollDismissesKeyboard(.interactively)
            }
            .toolbar(.hidden,for:.navigationBar)
            .tint(accent)
            .task(id:id) { await lookup(id) }
            .onChange(of:link) { _ in library.reset() }
            .onChange(of:phase) { value in if value == .active { library.refresh() } }
            .onAppear { library.refresh() }
            .sheet(item:$player) { item in Playback(file:item.id) }
            .sheet(isPresented:$about) {
                NavigationStack {
                    List {
                        Section("TubePocket 1.0") {
                            Text("Для открытых роликов YouTube. Сохраняйте только материалы, на которые у вас есть разрешение.")
                            Text("Оставляйте приложение открытым до завершения загрузки. Доступное качество зависит от ролика и устройства.")
                            Text("Ссылки обрабатываются на телефоне. При вставке ссылки приложение обращается к YouTube за обложкой и названием.")
                        }
                        Section("Компоненты") {
                            Link("YouTubeKit", destination:URL(string:"https://github.com/alexeichhorn/YouTubeKit")!)
                            Link("LAME",destination:URL(string:"https://github.com/Phisto/swift-lame")!)
                        }
                    }.navigationTitle("О программе").toolbar {
                        Button("Готово") { about = false }
                    }
                }
            }
            .alert("TubePocket",isPresented:Binding(get:{ library.alert != nil },set:{ if !$0 { library.alert = nil } })) {
                Button("ОК") { library.alert = nil }
            } message: { Text(library.alert ?? "") }
        }
    }

    private func fileRow(_ file: URL) -> some View {
        HStack(spacing:14) {
            Button { player = PlayerItem(id:file) } label: {
                HStack(spacing:10) {
                    Image(systemName:"play.circle.fill").font(.title2)
                    VStack(alignment:.leading,spacing:4) {
                        Text(file.deletingPathExtension().lastPathComponent)
                            .lineLimit(2).font(.subheadline).foregroundColor(.white).multilineTextAlignment(.leading)
                        Text(file.pathExtension.uppercased()).font(.caption2.bold()).foregroundStyle(.secondary)
                    }
                }
            }
            Spacer(minLength:0)
            if file.pathExtension == "mp4" {
                Button { library.saveToPhotos(file) } label: { Image(systemName:"photo.badge.plus") }
                    .accessibilityLabel("Добавить в Фото")
            }
            ShareLink(item:file) { Image(systemName:"square.and.arrow.up") }
                .accessibilityLabel("Поделиться")
        }.panel()
    }

    private func lookup(_ id: String?) async {
        preview = nil
        guard let id, let url = URL(string:"https://www.youtube.com/oembed?format=json&url=https%3A%2F%2Fwww.youtube.com%2Fwatch%3Fv%3D\(id)") else { return }
        do {
            try await Task.sleep(nanoseconds:350_000_000)
            let (data,_) = try await URLSession.shared.data(from:url)
            try Task.checkCancellation()
            guard id == self.id else { return }
            previewID = id
            preview = try JSONDecoder().decode(PreviewInfo.self,from:data)
        } catch { /* A missing preview does not block the download. */ }
    }
}

private extension View {
    func panel() -> some View {
        self.padding(15).background(violet,in:RoundedRectangle(cornerRadius:19,style:.continuous))
            .overlay(RoundedRectangle(cornerRadius:19).stroke(Color.white.opacity(0.07)))
    }
}
