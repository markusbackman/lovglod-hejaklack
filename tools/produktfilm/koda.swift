// Rutor (jpg) + musik → mp4, med macOS egen kodare. Används tills ffmpeg finns på datorn.
import AVFoundation
import AppKit
let a = CommandLine.arguments, fps = Int32(a[4])!, start = Double(a[5])!, langd = Double(a[6])!, inn = Double(a[7])!, ute = Double(a[8])!
let filer = try! FileManager.default.contentsOfDirectory(atPath: a[1]).filter { $0.hasSuffix(".jpg") }.sorted()
func bild(_ f: String) -> CGImage { NSBitmapImageRep(data: try! Data(contentsOf: URL(fileURLWithPath: a[1] + "/" + f)))!.cgImage! }
let b0 = bild(filer[0]), W = b0.width, H = b0.height, ut = URL(fileURLWithPath: a[3]); try? FileManager.default.removeItem(at: ut)
let wr = try! AVAssetWriter(outputURL: ut, fileType: .mp4); wr.shouldOptimizeForNetworkUse = true
let vi = AVAssetWriterInput(mediaType: .video, outputSettings: [AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: W, AVVideoHeightKey: H,
    AVVideoColorPropertiesKey: [AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2, AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2, AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2],
    AVVideoCompressionPropertiesKey: [AVVideoAverageBitRateKey: W * H * 3, AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel]])
let ad = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: vi, sourcePixelBufferAttributes: [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA, kCVPixelBufferWidthKey as String: W, kCVPixelBufferHeightKey as String: H])
let ai = AVAssetWriterInput(mediaType: .audio, outputSettings: [AVFormatIDKey: kAudioFormatMPEG4AAC, AVSampleRateKey: 44100, AVNumberOfChannelsKey: 2, AVEncoderBitRateKey: 256000])
wr.add(vi); wr.add(ai)
func s(_ x: Double) -> CMTime { CMTime(seconds: x, preferredTimescale: 44100) }
let las = AVURLAsset(url: URL(fileURLWithPath: a[2]), options: [AVURLAssetPreferPreciseDurationAndTimingKey: true]), komp = AVMutableComposition()
let sp = komp.addMutableTrack(withMediaType: .audio, preferredTrackID: kCMPersistentTrackID_Invalid)!
try! sp.insertTimeRange(CMTimeRange(start: s(start), duration: s(langd)), of: las.tracks(withMediaType: .audio)[0], at: .zero)
let p = AVMutableAudioMixInputParameters(track: sp); p.setVolumeRamp(fromStartVolume: 0, toEndVolume: 1, timeRange: CMTimeRange(start: .zero, duration: s(inn)))
p.setVolumeRamp(fromStartVolume: 1, toEndVolume: 0, timeRange: CMTimeRange(start: s(langd - ute), duration: s(ute)))
let mix = AVMutableAudioMix(); mix.inputParameters = [p]
let rd = try! AVAssetReader(asset: komp), ro = AVAssetReaderAudioMixOutput(audioTracks: [sp], audioSettings: [AVFormatIDKey: kAudioFormatLinearPCM, AVLinearPCMBitDepthKey: 16, AVLinearPCMIsFloatKey: false, AVLinearPCMIsBigEndianKey: false, AVLinearPCMIsNonInterleaved: false])
ro.audioMix = mix; rd.add(ro); rd.startReading(); wr.startWriting(); wr.startSession(atSourceTime: .zero)
let g = DispatchGroup(); g.enter(); g.enter(); var i = 0
vi.requestMediaDataWhenReady(on: DispatchQueue(label: "v")) {
    while vi.isReadyForMoreMediaData { if i >= filer.count { vi.markAsFinished(); g.leave(); return }
        autoreleasepool { var pb: CVPixelBuffer?; CVPixelBufferPoolCreatePixelBuffer(nil, ad.pixelBufferPool!, &pb); CVPixelBufferLockBaseAddress(pb!, [])
            let c = CGContext(data: CVPixelBufferGetBaseAddress(pb!), width: W, height: H, bitsPerComponent: 8, bytesPerRow: CVPixelBufferGetBytesPerRow(pb!), space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
            c.draw(bild(filer[i]), in: CGRect(x: 0, y: 0, width: W, height: H)); CVPixelBufferUnlockBaseAddress(pb!, []); ad.append(pb!, withPresentationTime: CMTime(value: Int64(i), timescale: fps)) }
        i += 1 } }
ai.requestMediaDataWhenReady(on: DispatchQueue(label: "a")) { while ai.isReadyForMoreMediaData { if let b = ro.copyNextSampleBuffer() { ai.append(b) } else { ai.markAsFinished(); g.leave(); return } } }
g.wait(); let sem = DispatchSemaphore(value: 0); wr.finishWriting { sem.signal() }; sem.wait()
print(wr.status == .completed ? "[koda] \(a[3])" : "[koda] FEL \(String(describing: wr.error))"); exit(wr.status == .completed ? 0 : 1)
