# Qt and the app call into Java by class and method name from native code.
-keep class org.qtproject.qt.** { *; }
-keep class io.underlined.app.MainActivity { *; }
# ML Kit instantiates the registrars named in the merged manifest via reflection.
-keep class com.google.mlkit.** implements com.google.firebase.components.ComponentRegistrar {
    public <init>();
}
-dontobfuscate
