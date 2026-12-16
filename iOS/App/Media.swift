import Foundation
import AVFoundation
import YouTubeKit
import lame

enum MediaFailure: LocalizedError {
    case noStream, damaged, encode, expired, http(Int), export(String)
    var errorDescription: String? {
        switch self {
        case .noStream: return "Нет подходящей дорожки для iPhone. Попробуйте другое качество или ролик."
        case .damaged: return "Не удалось прочитать дорожку. Попробуйте скачать заново."
        case .encode: return "Не удалось преобразовать звук в MP3."
        case .expired: return "Ссылка на поток истекла. Повторите загрузку."
        case .http(let code): return "Сервер вернул ошибку HTTP \(code). Попробуйте позже."
        case .export(let reason): return "Не удалось сохранить файл. " + reason
        }
    }
}

enum Mode: String, CaseIterable {
    case video = "Видео", silent = "Без звука", audio = "Аудио"
}

struct Request {
    let id: String
    let title: String
    let mode: Mode
    let limit: Int
    let mp3Rate: Int
    var ext: String { mode == .audio ? (mp3Rate == 0 ? "m4a" : "mp3") : "mp4" }
}

struct TrackPlan {
    let first: YouTubeKit.Stream
    let second: YouTubeKit.Stream?

    init(streams: [YouTubeKit.Stream], request: Request) throws {
        let supported = streams.filter { $0.isNativelyPlayable && [.mp4, .m4a].contains($0.fileExtension) }
        let sound = supported.filter { $0.includesAudioTrack && !$0.includesVideoTrack }
            .max { ($0.bitrate ?? 0) < ($1.bitrate ?? 0) }
        if request.mode == .audio {
            guard let stream = sound ?? supported.first(where: { $0.isProgressive }) else {
                throw MediaFailure.noStream
            }
            first = stream
            second = nil
            return
        }
        let choices = supported.filter {
            $0.includesVideoTrack && (request.limit == 0 || ($0.videoResolution ?? Int.max) <= request.limit)
            && (request.mode == .silent || $0.includesAudioTrack || sound != nil)
        }
        guard let picture = choices.max(by: { a,b in
            let x = a.videoResolution ?? 0, y = b.videoResolution ?? 0
            if x != y { return x < y }
            if a.isProgressive != b.isProgressive {
                return request.mode == .silent ? a.isProgressive : b.isProgressive
            }
            return (a.bitrate ?? 0) < (b.bitrate ?? 0)
        }) else { throw MediaFailure.noStream }
        first = picture
        second = request.mode == .video && !picture.includesAudioTrack ? sound : nil
    }
}

typealias ProgressHandler = @Sendable (Double, String) -> Void

enum Media {
    // Keep large downloads on disk. Short HTTP ranges also work with servers that cap responses.
    static func fetch(_ stream: YouTubeKit.Stream, to destination: URL,
                      progress: @escaping @Sendable (Double) -> Void) async throws {
        try await stream.waitUntilAvailable()
        try Task.checkCancellation()
        let manager = FileManager.default
        guard manager.createFile(atPath: destination.path, contents: nil) else { throw MediaFailure.damaged }
        let sink = try FileHandle(forWritingTo: destination)
        defer { try? sink.close() }
        var offset: Int64 = 0
        var total: Int64?
        let step: Int64 = 4 * 1024 * 1024
        while true {
            try Task.checkCancellation()
            var request = URLRequest(url: stream.url, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 45)
            let end = min(offset + step, total ?? Int64.max) - 1
            request.setValue("bytes=\(offset)-\(end)", forHTTPHeaderField: "Range")
            let (tmp, response) = try await URLSession.shared.download(for: request)
            defer { try? manager.removeItem(at: tmp) }
            guard let http = response as? HTTPURLResponse else { throw MediaFailure.damaged }
            if http.statusCode == 403 || http.statusCode == 410 { throw MediaFailure.expired }
            guard http.statusCode == 206 || (offset == 0 && http.statusCode == 200) else {
                throw MediaFailure.http(http.statusCode)
            }
            let file = try FileHandle(forReadingFrom: tmp)
            defer { try? file.close() }
            let before = offset
            if http.statusCode == 206 {
                guard let range = http.value(forHTTPHeaderField: "Content-Range"),
                      range.hasPrefix("bytes \(offset)-"),
                      let size = Int64(range.split(separator: "/").last ?? ""), size > offset,
                      total == nil || total == size else { throw MediaFailure.damaged }
                total = size
            } else if response.expectedContentLength > 0 {
                total = response.expectedContentLength
            }
            while let block = try file.read(upToCount: 512 * 1024), !block.isEmpty {
                try Task.checkCancellation()
                try sink.write(contentsOf: block)
                offset += Int64(block.count)
            }
            guard offset > before, offset <= (total ?? Int64.max) else { throw MediaFailure.damaged }
            progress(Double(offset) / Double(total ?? offset))
            if offset == total || total == nil { return }
            if http.statusCode == 200 { throw MediaFailure.damaged }
        }
    }

    static func export(video: URL?, audio: URL?, to output: URL) async throws {
        let mix = AVMutableComposition()
        func insert(_ url: URL, _ type: AVMediaType) async throws {
            let source = AVURLAsset(url: url)
            guard let track = try await source.loadTracks(withMediaType: type).first,
                  let target = mix.addMutableTrack(withMediaType: type, preferredTrackID: kCMPersistentTrackID_Invalid)
            else { throw MediaFailure.damaged }
            var range = try await track.load(.timeRange)
            if type == .audio && video != nil { range.duration = CMTimeMinimum(range.duration, mix.duration) }
            try target.insertTimeRange(range, of: track, at: .zero)
            if type == .video { target.preferredTransform = try await track.load(.preferredTransform) }
        }
        if let video { try await insert(video, .video) }
        if let audio { try await insert(audio, .audio) }
        try Task.checkCancellation()
        let preset = video == nil ? AVAssetExportPresetAppleM4A : AVAssetExportPresetPassthrough
        guard let session = AVAssetExportSession(asset: mix, presetName: preset) else { throw MediaFailure.damaged }
        session.outputURL = output
        session.outputFileType = video == nil ? .m4a : .mp4
        session.shouldOptimizeForNetworkUse = true
        await withTaskCancellationHandler(operation: {
            await session.export()
        }, onCancel: {
            session.cancelExport()
        })
        try Task.checkCancellation()
        guard session.status == .completed else {
            throw MediaFailure.export(session.error?.localizedDescription ?? "Неподдерживаемый формат.")
        }
    }

    static func encode(_ source: URL, to output: URL, rate: Int, report: ProgressHandler) throws {
        let input = try AVAudioFile(forReading: source, commonFormat: .pcmFormatFloat32, interleaved: false)
        let format = input.processingFormat
        guard (1...2).contains(format.channelCount), let encoder = lame_init() else { throw MediaFailure.encode }
        defer { lame_close(encoder) }
        guard lame_set_in_samplerate(encoder, Int32(format.sampleRate)) == 0,
              lame_set_num_channels(encoder, Int32(format.channelCount)) == 0,
              lame_set_brate(encoder, Int32(rate)) == 0,
              lame_set_bWriteVbrTag(encoder, 0) == 0,
              lame_init_params(encoder) >= 0,
              let pcm = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 16384),
              FileManager.default.createFile(atPath: output.path, contents: nil)
        else { throw MediaFailure.encode }
        let handle = try FileHandle(forWritingTo: output)
        defer { try? handle.close() }
        var bytes = [UInt8](repeating: 0, count: 32768)
        let capacity = Int32(bytes.count)
        var last = -1
        while true {
            try Task.checkCancellation()
            try input.read(into: pcm, frameCount: pcm.frameCapacity)
            guard pcm.frameLength > 0 else { break }
            guard let samples = pcm.floatChannelData else { throw MediaFailure.encode }
            let n = lame_encode_buffer_ieee_float(encoder, samples[0], samples[format.channelCount > 1 ? 1 : 0],
                                                   Int32(pcm.frameLength), &bytes, capacity)
            guard n >= 0 else { throw MediaFailure.encode }
            if n > 0 { try handle.write(contentsOf: Data(bytes.prefix(Int(n)))) }
            let done = min(100, Int(100 * input.framePosition / max(1, input.length)))
            if done != last {
                report(0.82 + Double(done) * 0.0017, "Кодирование MP3")
                last = done
            }
        }
        let n = lame_encode_flush(encoder, &bytes, capacity)
        guard n >= 0, last >= 0 else { throw MediaFailure.encode }
        try handle.write(contentsOf: Data(bytes.prefix(Int(n))))
    }

    static func save(_ request: Request, report: @escaping ProgressHandler) async throws -> URL {
        let fm = FileManager.default
        let tmp = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true)
        try fm.createDirectory(at: tmp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: tmp) }
        let plan: TrackPlan
        do {
            let yt = YouTube(videoID: request.id, methods: [.local])
            plan = try TrackPlan(streams: try await yt.streams, request: request)
        } catch let error as MediaFailure { throw error }
        catch {
            try Task.checkCancellation()
            throw MediaFailure.export("Проверьте подключение и доступность видео без входа в YouTube.")
        }
        let audioOnly = request.mode == .audio
        let first = tmp.appendingPathComponent(plan.first.includesVideoTrack ? "picture.mp4" : "source.m4a")
        let other = tmp.appendingPathComponent("sound.m4a")
        let label = audioOnly ? "Загрузка аудио" : "Загрузка видео" + (plan.first.videoResolution.map { " · \($0)p" } ?? "")
        let scale = plan.second == nil ? 0.80 : 0.66
        report(0.01,label)
        try await fetch(plan.first, to: first) { report(0.01 + $0 * scale,label) }
        if let audio = plan.second {
            report(0.67,"Загрузка аудио")
            try await fetch(audio, to: other) { report(0.67 + $0 * 0.14,"Загрузка аудио") }
        }
        try Task.checkCancellation()
        report(0.82,"Подготовка файла")
        var result = first
        if audioOnly && plan.first.includesVideoTrack {
            result = tmp.appendingPathComponent("audio.m4a")
            try await export(video:nil, audio:first, to:result)
        } else if !audioOnly && (plan.second != nil || (request.mode == .silent && plan.first.includesAudioTrack)) {
            result = tmp.appendingPathComponent("combined.mp4")
            try await export(video:first, audio:plan.second == nil ? nil : other, to:result)
        }
        let mediaType: AVMediaType = audioOnly ? .audio : .video
        guard try await !AVURLAsset(url: result).loadTracks(withMediaType: mediaType).isEmpty else {
            throw MediaFailure.damaged
        }
        if request.ext == "mp3" {
            let mp3 = tmp.appendingPathComponent("result.mp3")
            try encode(result, to:mp3, rate:request.mp3Rate, report:report)
            result = mp3
        }
        try Task.checkCancellation()
        let root = try fm.url(for:.documentDirectory, in:.userDomainMask, appropriateFor:nil, create:true)
        let stem = VideoLink.fileName(request.title, id:request.id)
        var counter = 1
        while true {
            let suffix = counter == 1 ? "" : " (\(counter))"
            let file = root.appendingPathComponent(stem + suffix).appendingPathExtension(request.ext)
            if !fm.fileExists(atPath: file.path) {
                try fm.moveItem(at:result, to:file)
                return file
            }
            counter += 1
        }
    }
}
