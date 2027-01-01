// Kontaktark: ark <katalog med jpg> <ut.jpg> [kolumner]
import AppKit
let a=CommandLine.arguments, n=a.count>3 ? Int(a[3])! : 4
let f=try! FileManager.default.contentsOfDirectory(atPath:a[1]).filter{$0.hasSuffix(".jpg")}.sorted()
let b0=NSBitmapImageRep(data:try! Data(contentsOf:URL(fileURLWithPath:a[1]+"/"+f[0])))!
let w=1920/n,h=w*b0.pixelsHigh/b0.pixelsWide,r=(f.count+n-1)/n
let c=CGContext(data:nil,width:w*n,height:h*r,bitsPerComponent:8,bytesPerRow:0,space:CGColorSpace(name:CGColorSpace.sRGB)!,bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)!
for (i,x) in f.enumerated(){let m=NSBitmapImageRep(data:try! Data(contentsOf:URL(fileURLWithPath:a[1]+"/"+x)))!.cgImage!;c.interpolationQuality = .high;c.draw(m,in:CGRect(x:w*(i%n),y:h*(r-1-i/n),width:w,height:h))}
try! NSBitmapImageRep(cgImage:c.makeImage()!).representation(using:.jpeg,properties:[.compressionFactor:0.9])!.write(to:URL(fileURLWithPath:a[2]))
