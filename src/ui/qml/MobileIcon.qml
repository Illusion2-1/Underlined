pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes

// All glyphs share a 24-unit grid and round stroke ends, including at fractional Android densities.
Shape {
    id: glyph
    required property string name
    property color color: "#42506a"
    property int size: 22
    implicitWidth: size
    implicitHeight: size
    preferredRendererType: Shape.CurveRenderer
    transform: Scale { xScale: glyph.size / 24; yScale: glyph.size / 24 }

    ShapePath {
        strokeColor: glyph.color
        strokeWidth: 1.85
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        PathSvg {
            path: {
                switch (glyph.name) {
                case "back": return "M20 12H4M11 5L4 12L11 19"
                case "forward": return "M4 12H20M13 5L20 12L13 19"
                case "return": return "M20 5V12Q20 15 17 15H4M10 9L4 15L10 21"
                case "next": return "M9 6L15 12L9 18"
                case "down": return "M6 9L12 15L18 9"
                case "close": return "M6 6L18 18M6 18L18 6"
                case "check": return "M4 12L9.5 17.5L20 6.5"
                case "help": return "M22 12A10 10 0 1 1 2 12A10 10 0 1 1 22 12M9 9C9 5 15 5 15 9C15 11.5 12 11.5 12 13.6M12 17V17.2"
                case "settings": return "M10 2H14L14.8 4.6L17 5.5L19.4 4.4L22 8L20 10V14L22 16L19.4 19.6L17 18.5L14.8 19.4L14 22H10L9.2 19.4L7 18.5L4.6 19.6L2 16L4 14V10L2 8L4.6 4.4L7 5.5L9.2 4.6ZM15.5 12A3.5 3.5 0 1 1 8.5 12A3.5 3.5 0 1 1 15.5 12"
                case "service": return "M2 7L12 2L22 7L12 12ZM2 12L12 17L22 12M2 17L12 22L22 17"
                case "translate": return "M2 5H14M8 2V5M12 5C11 11 7 15 3 17M5 9Q7 13 11 15M12 21L17 9L22 21M14 17H20"
                case "paste": return "M8 5H6Q4 5 4 7V20Q4 22 6 22H18Q20 22 20 20V7Q20 5 18 5H16M9 2H15Q16 2 16 3V7H8V3Q8 2 9 2ZM8 12H16M8 16H13"
                case "copy": return "M10 8H19Q21 8 21 10V19Q21 21 19 21H10Q8 21 8 19V10Q8 8 10 8ZM15 5V4Q15 2 13 2H4Q2 2 2 4V13Q2 15 4 15H5"
                case "camera": return "M5 6H7L9 3H15L17 6H19Q22 6 22 9V17Q22 20 19 20H5Q2 20 2 17V9Q2 6 5 6ZM16 13A4 4 0 1 1 8 13A4 4 0 1 1 16 13"
                case "photo": return "M6 3H18Q21 3 21 6V18Q21 21 18 21H6Q3 21 3 18V6Q3 3 6 3ZM3 17L8 12L12 16L16 11L21 16M10 8A1.25 1.25 0 1 1 7.5 8A1.25 1.25 0 1 1 10 8"
                case "scan": return "M3 8V5Q3 3 5 3H8M16 3H19Q21 3 21 5V8M21 16V19Q21 21 19 21H16M8 21H5Q3 21 3 19V16M8 10V8H16V10M12 8V16M10 16H14"
                case "crop": return "M6 2V16Q6 18 8 18H22M2 6H16Q18 6 18 8V22"
                case "book": return "M12 6Q7 3 2 5V19Q7 17 12 20Q17 17 22 19V5Q17 3 12 6V20"
                case "retry": return "M4 10A8.5 8.5 0 1 1 5 17M4 4V10H10"
                case "edit": return "M3 21L4 16L17 3Q18 2 19 3L21 5Q22 6 21 7L8 20ZM14 6L18 10"
                case "key": return "M9 13A6 6 0 1 1 11 15L8 18H5V21H2V20ZM17 7H17.2"
                default: return ""
                }
            }
        }
    }
}
