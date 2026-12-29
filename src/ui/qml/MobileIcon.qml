pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes

// All glyphs share a 24-unit grid and round stroke ends, including at fractional Android densities.
Shape {
    id: glyph
    required property string name
    property color color: MobileStyle.ink
    property int size: 24
    implicitWidth: size
    implicitHeight: size
    preferredRendererType: Shape.CurveRenderer
    transform: Scale { xScale: glyph.size / 24; yScale: glyph.size / 24 }

    ShapePath {
        strokeColor: glyph.color
        strokeWidth: 1.75
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        PathSvg {
            path: {
                switch (glyph.name) {
                case "forward": return "M5 12H19M12.5 5.5L19 12L12.5 18.5"
                case "back": return "M19 12H5M11.5 5.5L5 12L11.5 18.5"
                case "chart": return "M4 4V20H21M9 15V10M14 15V5M19 15V8"
                case "history": return "M3 4V9H8M3.4 9A9 9 0 1 1 3.5 15M12 7V12L15.5 14.5"
                case "delete": return "M4 6H20M9 6V3H15V6M6 6L7 21H17L18 6M10 10V17M14 10V17"
                case "book": return "M5 19V6Q5 3 8 3H19V21H7.5A2 2 0 0 1 7.5 17H19M10 3V11L12.5 9L15 11V3"
                case "add": return "M5 12H19M12 5V19"
                case "more": return "M5 12V12.2M12 12V12.2M19 12V12.2"
                case "next": return "M10 7L15 12L10 17"
                case "down": return "M7 10L12 15L17 10"
                case "close": return "M6.5 6.5L17.5 17.5M6.5 17.5L17.5 6.5"
                case "check": return "M5 12.5L10 17.5L19.5 7"
                case "help": return "M21 12A9 9 0 1 1 3 12A9 9 0 1 1 21 12M9.4 9.6A2.7 2.7 0 1 1 13.3 12C12.4 12.4 12 12.9 12 13.8M12 16.9V17"
                case "settings": return "M4 8H12M18 8H20M18 8A3 3 0 1 1 12 8A3 3 0 1 1 18 8M4 16H6M12 16H20M12 16A3 3 0 1 1 6 16A3 3 0 1 1 12 16"
                case "paste": return "M8.5 5H7A2 2 0 0 0 5 7V19A2 2 0 0 0 7 21H17A2 2 0 0 0 19 19V7A2 2 0 0 0 17 5H15.5M9.5 3H14.5A1 1 0 0 1 15.5 4V6A1 1 0 0 1 14.5 7H9.5A1 1 0 0 1 8.5 6V4A1 1 0 0 1 9.5 3Z"
                case "copy": return "M10 8H18A2 2 0 0 1 20 10V18A2 2 0 0 1 18 20H10A2 2 0 0 1 8 18V10A2 2 0 0 1 10 8ZM16 8V6A2 2 0 0 0 14 4H6A2 2 0 0 0 4 6V14A2 2 0 0 0 6 16H8"
                case "camera": return "M4 8.5A2 2 0 0 1 6 6.5H7.6L9.2 4.5H14.8L16.4 6.5H18A2 2 0 0 1 20 8.5V17A2 2 0 0 1 18 19H6A2 2 0 0 1 4 17ZM15.5 12.7A3.5 3.5 0 1 1 8.5 12.7A3.5 3.5 0 1 1 15.5 12.7"
                case "photo": return "M6 4H18A2 2 0 0 1 20 6V18A2 2 0 0 1 18 20H6A2 2 0 0 1 4 18V6A2 2 0 0 1 6 4ZM4.5 17L9 12.5L12 15.5L15 12.5L19.5 17M9.8 8.8A1.1 1.1 0 1 1 7.6 8.8A1.1 1.1 0 1 1 9.8 8.8"
                case "retry": return "M19.5 12A7.5 7.5 0 1 1 17.3 6.7L19.5 9M19.5 4.5V9H15"
                case "edit": return "M4 20L5 16L16 5A1.9 1.9 0 0 1 19 8L8 19ZM14 7L17 10"
                case "crop": return "M7 3V15A2 2 0 0 0 9 17H21M3 7H15A2 2 0 0 1 17 9V21"
                case "expand": return "M4 9V5.5A1.5 1.5 0 0 1 5.5 4H9M15 4H18.5A1.5 1.5 0 0 1 20 5.5V9M20 15V18.5A1.5 1.5 0 0 1 18.5 20H15M9 20H5.5A1.5 1.5 0 0 1 4 18.5V15"
                case "translate": return "M2 5H14M8 2V5M12 5C11 11 7 15 3 17M5 9Q7 13 11 15M12 21L17 9L22 21M14 17H20"
                case "scan": return "M3 8V5Q3 3 5 3H8M16 3H19Q21 3 21 5V8M21 16V19Q21 21 19 21H16M8 21H5Q3 21 3 19V16M8 10V8H16V10M12 8V16M10 16H14"
                default: return ""
                }
            }
        }
    }
}
