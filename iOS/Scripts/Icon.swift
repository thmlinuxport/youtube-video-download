import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

let root = URL(fileURLWithPath:"App/Assets.xcassets", isDirectory:true)
let icons = root.appendingPathComponent("AppIcon.appiconset",isDirectory:true)
try FileManager.default.createDirectory(at:icons,withIntermediateDirectories:true)
let info: [String:Any] = ["version":1,"author":"xcode"]
func json(_ value:[String:Any], at directory:URL) throws {
    let data = try JSONSerialization.data(withJSONObject:value,options:.prettyPrinted)
    try data.write(to:directory.appendingPathComponent("Contents.json"))
}
try json(["info":info],at:root)
try json(["info":info,"images":[["idiom":"universal","platform":"ios","size":"1024x1024","filename":"Icon.png"]]],at:icons)
let rgb = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data:nil,width:1024,height:1024,bitsPerComponent:8,bytesPerRow:4096,
                    space:rgb,bitmapInfo:CGImageAlphaInfo.noneSkipLast.rawValue)!
func gradient(_ stops:[CGFloat]) {
    let g = CGGradient(colorSpace:rgb,colorComponents:stops,locations:nil,count:2)!
    ctx.drawLinearGradient(g,start:CGPoint(x:180,y:950),end:CGPoint(x:840,y:40),
                           options:[.drawsBeforeStartLocation,.drawsAfterEndLocation])
}
gradient([0.29,0.075,0.45,1,0.06,0.01,0.13,1])
ctx.saveGState()
ctx.addPath(CGPath(roundedRect:CGRect(x:155,y:155,width:714,height:714),cornerWidth:218,cornerHeight:218,transform:nil))
ctx.clip()
gradient([0.19,0.78,1,1,0.31,0.18,0.94,1])
ctx.restoreGState()
ctx.setLineCap(.round)
ctx.setLineJoin(.round)
ctx.setStrokeColor(CGColor(gray:1,alpha:1))
ctx.setLineWidth(65)
ctx.move(to:CGPoint(x:512,y:730))
ctx.addLine(to:CGPoint(x:512,y:426))
ctx.move(to:CGPoint(x:373,y:554))
ctx.addLine(to:CGPoint(x:512,y:415))
ctx.addLine(to:CGPoint(x:651,y:554))
ctx.move(to:CGPoint(x:350,y:300))
ctx.addLine(to:CGPoint(x:674,y:300))
ctx.strokePath()
let url = icons.appendingPathComponent("Icon.png")
let dest = CGImageDestinationCreateWithURL(url as CFURL,UTType.png.identifier as CFString,1,nil)!
CGImageDestinationAddImage(dest,ctx.makeImage()!,nil)
precondition(CGImageDestinationFinalize(dest))
